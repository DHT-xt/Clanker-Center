// The person's own name and picture, and everything this computer is connected to.
// What has to be kept lives in `private/`, a folder of this project that Git never sees.
import {execFile} from 'node:child_process';
import {createHash} from 'node:crypto';
import {existsSync, mkdirSync, readFileSync, renameSync, writeFileSync} from 'node:fs';
import {readFile, rename, rm, stat, writeFile} from 'node:fs/promises';
import {dirname, join, resolve} from 'node:path';
import {fileURLToPath} from 'node:url';

import {findCollection} from './anki.mjs';

const text = v => typeof v === 'string' ? v : '';
export const privateFolder = () => process.env.CLANKER_PRIVATE || resolve(dirname(fileURLToPath(import.meta.url)), '../private');
// Everything that is saved goes through here. The folder also ignores itself, should the project's own rule ever be lost.
export function keep(folder, name, data) {
  mkdirSync(folder, {recursive: true, mode: 0o700});
  const guard = join(folder, '.gitignore');
  if (!existsSync(guard)) writeFileSync(guard, '# Never commit anything from this folder.\n*\n', {mode: 0o600});
  const path = join(folder, name);
  writeFileSync(path + '.new', data, {mode: 0o600});
  renameSync(path + '.new', path);
  return path;
}
const git = (folder, ...args) => new Promise(ok => execFile('git', ['-C', dirname(folder), ...args], {timeout: 5000}, (e, stdout) => ok({code: e ? e.code ?? 1 : 0, stdout})));
// 'safe' only when Git ignores the folder and holds nothing from it.
export async function gitState(folder) {
  const [ignored, held] = await Promise.all([git(folder, 'check-ignore', '-q', join(folder, 'profile.json')), git(folder, 'ls-files', '--', folder)]);
  if (ignored.code === 'ENOENT' || ignored.code === 128) return 'no-git';
  return ignored.code === 0 && held.code === 0 && !held.stdout.trim() ? 'safe' : 'exposed';
}
const kindOf = b => b.subarray(0, 4).toString('latin1') === '\x89PNG' ? ['png', 'image/png'] : b[0] === 0xff && b[1] === 0xd8 ? ['jpg', 'image/jpeg'] : b.subarray(8, 12).toString('latin1') === 'WEBP' ? ['webp', 'image/webp'] : null;
const square = (from, to, size, ...more) => new Promise((ok, no) => execFile('ffmpeg', ['-v', 'error', '-y', '-protocol_whitelist', 'file', '-i', 'file:' + from, '-frames:v', '1', '-vf', `crop='min(iw,ih)':'min(iw,ih)',scale=${size}:${size}:flags=lanczos`, ...more, to], {timeout: 20000}, e => e ? no(Error('That file is not a picture.')) : ok()));

export function profileHost({call, out, picture, online, link = () => ({}), changed = async () => {}, folder = privateFolder()}) {
  let state = {name: '', photo: '', syncName: false, syncPhoto: false, unsent: []};
  try {
    const saved = JSON.parse(readFileSync(join(folder, 'profile.json'), 'utf8'));
    for (const k of Object.keys(state)) if (typeof saved[k] === typeof state[k]) state[k] = saved[k];
  } catch {
  }
  const save = () => keep(folder, 'profile.json', JSON.stringify(state, null, 2) + '\n');
  const photo = () => state.photo && existsSync(join(folder, state.photo)) ? join(folder, state.photo) : '';
  const local = () => ({name: state.name, photo: photo()});
  async function show(note = '') {
    out({type: 'profile', ...local(), syncName: state.syncName, syncPhoto: state.syncPhoto, unsent: state.unsent, folder, git: await gitState(folder), note});
  }
  const me = async () => {
    const p = (await call('users.self', {}))?.profile;
    if (!p?.id) throw Error('OpenClaw has no profile for this sign-in.');
    return p;
  };
  // Sends the name or the picture to OpenClaw. What cannot be sent now goes out at the next connection.
  async function push(what) {
    const wait = why => {
      if (!state.unsent.includes(what)) state.unsent.push(what);
      save();
      return why;
    };
    if (!online()) return wait('Saved here. OpenClaw gets it when it is back.');
    try {
      const p = await me();
      if (what === 'name') await call('users.setDisplayName', {profileId: p.id, displayName: state.name});
      else {
        const old = p.hasAvatar ? await picture(`/api/users/${encodeURIComponent(p.id)}/avatar?v=${p.updatedAt ?? 0}`).catch(() => null) : null;
        let data = await readFile(photo());
        if (data.length > 5e5) { // OpenClaw's limit is about half a megabyte.
          const small = join(folder, 'send.jpg');
          await square(photo(), small, 512, '-q:v', '3');
          data = await readFile(small);
          await rm(small, {force: true});
        }
        // The picture it replaces stays here, so nothing is lost.
        if (old && kindOf(old) && !old.equals(data)) keep(folder, `openclaw-photo-${createHash('sha256').update(old).digest('hex').slice(0, 10)}.${kindOf(old)[0]}`, old);
        await call('users.setAvatar', {profileId: p.id, mime: kindOf(data)[1], avatarBase64: data.toString('base64')}, 30000);
      }
      state.unsent = state.unsent.filter(x => x !== what);
      save();
      return what === 'name' ? 'Name changed here and in OpenClaw' : 'Photo changed here and in OpenClaw';
    } catch (e) {
      return wait('Saved here, but not in OpenClaw: ' + text(e.message).slice(0, 120));
    }
  }
  async function done(note) {
    await changed();
    await show(note);
  }
  const ops = {
    profile: () => show(),
    async 'profile-name'(m) {
      state.name = text(m.value).replace(/\s+/g, ' ').trim().slice(0, 80);
      state.unsent = state.unsent.filter(x => x !== 'name');
      save();
      await done(!state.name ? 'Using the name from OpenClaw' : state.syncName ? await push('name') : 'Name changed here');
    },
    async 'profile-photo'(m) {
      state.unsent = state.unsent.filter(x => x !== 'photo');
      const old = state.photo;
      if (!text(m.path)) state.photo = '';
      else {
        const info = await stat(m.path);
        if (!info.isFile() || info.size > 32 << 20) throw Error('That picture is too large.');
        mkdirSync(folder, {recursive: true, mode: 0o700});
        const draft = join(folder, 'draft.png');
        await square(m.path, draft, 512);
        const data = await readFile(draft);
        await rm(draft, {force: true});
        state.photo = `photo-${createHash('sha256').update(data).digest('hex').slice(0, 12)}.png`;
        keep(folder, state.photo, data);
      }
      save();
      if (old && old !== state.photo) await rm(join(folder, old), {force: true});
      await done(!state.photo ? 'Using the photo from OpenClaw' : state.syncPhoto ? await push('photo') : 'Photo changed here');
    },
    async 'profile-sync'(m) {
      const what = m.what === 'photo' ? 'photo' : 'name', key = what === 'photo' ? 'syncPhoto' : 'syncName';
      state[key] = !!m.on;
      if (!m.on) state.unsent = state.unsent.filter(x => x !== what);
      save();
      await done(m.on && (what === 'photo' ? photo() : state.name) ? await push(what) : '');
    },
    connections
  };
  async function flush() {
    for (const what of [...state.unsent]) await push(what);
    await done('');
  }
  // Connections -------------------------------------------------------------
  async function connections() {
    const {address = '', signin = '', hello = {}} = link(), began = performance.now();
    const ping = online() ? await call('users.self', {}).then(() => Math.max(1, Math.round(performance.now() - began)), () => 0) : 0;
    const ask = (method, params = {}) => online() ? call(method, params, 15000).catch(() => null) : null;
    const [auth, models, people, nodes, channels, health, voice, mcp, github, agents, talk] = await Promise.all([
      ask('models.authStatus'), ask('models.list'), ask('system-presence'), ask('node.list'), ask('channels.status'), ask('health'), ask('tts.status'), ask('mcp.authStatus'), ask('users.github.status'), ask('agents.list'), ask('talk.catalog')
    ]);
    out({type: 'connections', at: Date.now(), groups: describe({address, signin, hello, ping, online: online(), auth, models, people, nodes, channels, health, voice, mcp, github, agents, talk, anki: findCollection()})});
  }
  return {local, flush, show, command: async m => {
    try {
      await ops[m.op]?.(m);
    } catch (e) {
      await show(text(e.message).slice(0, 160) || 'That did not work.');
    }
  }};
}
const vendor = p => p === 'claude-cli' ? 'anthropic' : p === 'codex-cli' ? 'openai' : p;
const names = {anthropic: 'Anthropic', openai: 'OpenAI', 'llama-cpp': 'llama.cpp', ollama: 'Ollama', google: 'Google', xai: 'xAI'};
const count = (n, one) => `${n} ${one}${n === 1 ? '' : 's'}`;
const modes = {'openclaw-control-ui': 'OpenClaw in the browser', 'gateway-client': 'Clanker Center'};
// Turns the Gateway's answers into plain rows. Keys and tokens are never among them.
export function describe(d) {
  const row = (name, how, state, detail = '', icon = 'link') => ({name, how, state, detail, icon}), groups = [];
  const scopes = (d.hello.auth?.scopes ?? []).map(x => x.replace(/^operator\./, ''));
  groups.push({title: 'Clanker Center', note: 'What this app talks to by itself', rows: [
    row('OpenClaw Gateway', d.online ? `Connected to ${d.address}, on this computer, with your Gateway ${d.signin || 'sign-in'}` : 'Not connected', d.online ? 'on' : 'off',
        d.online ? [`Version ${text(d.hello.server?.version)}`, d.ping && `answers in ${d.ping} ms`, `may: ${scopes.join(', ')}`].filter(Boolean).join('  ·  ') : 'Start OpenClaw, then choose Refresh', 'home'),
    row('Anki', d.anki ? 'Opens your collection directly while you study' : 'No collection found', d.anki ? 'on' : 'off', d.anki, 'cards')
  ]});
  if (!d.online) return groups;
  const byVendor = new Map(), locals = new Set();
  for (const m of d.models?.models ?? []) {
    const v = vendor(m.provider);
    byVendor.set(v, (byVendor.get(v) ?? 0) + 1);
    if (m.local) locals.add(v);
  }
  const accounts = [], keys = [], seen = new Set();
  for (const p of d.auth?.providers ?? []) {
    const v = vendor(p.provider), name = names[v] ?? (text(p.displayName) || v), able = byVendor.get(v) ? count(byVendor.get(v), 'model') : '', fine = p.status === 'ok' || p.status === 'static';
    seen.add(v);
    const plan = text(p.nativeAuth?.plan) || text(p.usage?.plan);
    if (p.nativeAuth) accounts.push(row(name, p.nativeAuth.kind === 'subscription' ? `Your ${plan || 'paid'} plan, through the Claude app on this computer` : 'Signed in through the Claude app on this computer', fine ? 'on' : 'warn', able, 'users'));
    for (const a of p.profiles ?? []) {
      const good = a.status === 'ok' || a.status === 'static', cut = text(a.profileId).indexOf(':'), who = cut < 0 ? '' : a.profileId.slice(cut + 1), key = ['api_key', 'api-key', 'apiKey'].includes(a.type);
      const how = key ? 'Direct API key' : a.type === 'oauth' ? 'Signed in with your account' + (plan ? `, ${plan[0].toUpperCase() + plan.slice(1)} plan` : '') : a.type === 'token' ? 'Access token' : text(a.type);
      (key || a.type === 'token' ? keys : accounts).push(row(name, how + (good ? '' : `: ${a.status}`), good ? 'on' : 'warn', [who !== 'default' && who, able].filter(Boolean).join('  ·  '), key ? 'link' : 'users'));
    }
    if (!p.nativeAuth && !p.profiles?.length) keys.push(row(name, fine ? 'Connected by a key in your OpenClaw settings' : `Not ready: ${p.status}`, fine ? 'on' : 'warn', able));
  }
  for (const v of byVendor.keys()) if (!seen.has(v)) accounts.push(row(names[v] ?? v, locals.has(v) ? 'Runs on this computer, no account needed' : 'Set up in OpenClaw', 'on', count(byVendor.get(v), 'model'), locals.has(v) ? 'cube' : 'link'));
  groups.push({title: 'AI accounts', note: 'Through OpenClaw', rows: accounts.length ? accounts : [row('None', 'No AI account is signed in', 'off')]});
  groups.push({title: 'Direct AI connections', note: 'By API key or token', rows: keys.length ? keys : [row('None', 'No AI is connected by API key', 'off', 'Your AIs use the accounts above')]});
  const rows = [], hub = d.github?.personal?.account ?? d.github?.system?.account;
  rows.push(row('GitHub', hub ? d.github.personal?.account ? 'Connected to your OpenClaw profile' : 'Uses the sign-in of this computer' : 'Not connected', hub ? 'on' : 'off', text(hub?.login), 'fork'));
  const persona = d.voice?.personas?.find(p => p.id === d.voice.persona), speaker = d.voice?.providerStates?.find(p => p.id === d.voice.provider);
  if (d.voice) rows.push(row('Voice', speaker?.configured ? `${text(speaker.label)}${persona ? ', as ' + persona.label : ''}` : 'Not set up', speaker?.configured ? 'on' : 'off', text(persona?.description), 'speaker'));
  if (d.talk?.transcription) {
    const heard = d.talk.transcription.streamingProviders?.find(p => p.configured), own = d.talk.transcription.source === 'media-understanding';
    rows.push(row('Dictation', heard ? text(heard.label) : own ? 'The audio model set in OpenClaw' : 'Not set up', heard || own ? 'on' : 'off', '', 'mic'));
  }
  for (const [id, label] of Object.entries(d.channels?.channelLabels ?? {})) {
    const list = d.channels.channelAccounts?.[id] ?? [], live = list.some(a => a.connected || a.running);
    rows.push(row(label, live ? 'Connected' : 'Set up, not running', live ? 'on' : 'off', list.map(a => text(a.name) || a.accountId).filter(x => x !== 'default').join(', '), 'chat'));
  }
  if (!Object.keys(d.channels?.channelLabels ?? {}).length) rows.push(row('Messaging apps', 'None connected', 'off', 'WhatsApp, Telegram, Discord and others are added in OpenClaw', 'chat'));
  for (const s of d.mcp?.servers ?? []) rows.push(row(text(s.name) || text(s.id), 'MCP server', s.status === 'error' ? 'warn' : 'on', text(s.status), 'link'));
  const loaded = d.health?.plugins?.loaded ?? [], broken = d.health?.plugins?.errors?.length ?? 0;
  if (loaded.length) rows.push(row('Plugins', count(loaded.length, 'plugin') + ' on' + (broken ? `, ${broken} with errors` : ''), broken ? 'warn' : 'on', loaded.join(', '), 'settings'));
  groups.push({title: 'Services in OpenClaw', note: '', rows});
  const devices = (d.nodes?.nodes ?? []).map(n => row(text(n.displayName) || 'Device', n.connected ? 'Connected device' : 'Paired, not connected now', n.connected ? 'on' : 'off', [text(n.deviceFamily) || text(n.platform), (n.caps ?? []).join(', ')].filter(Boolean).join('  ·  '), 'window')), open = new Map();
  for (const p of d.people ?? []) if (p.connectionId) {
    const name = modes[p.clientId] ?? (text(p.host) || text(p.clientId));
    const old = open.get(name) ?? {n: 0, since: Infinity};
    open.set(name, {n: old.n + 1, since: Math.min(old.since, p.onlineSince || Infinity)});
  }
  for (const [name, v] of open) devices.push({...row(name, v.n > 1 ? `Open ${v.n} times` : 'Open now', 'on', '', 'window'), since: Number.isFinite(v.since) ? v.since : 0});
  groups.push({title: 'Windows and devices', note: 'Signed in to your OpenClaw', rows: devices});
  return groups;
}
