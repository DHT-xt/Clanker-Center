// A private stdio adapter, not a server. Authentication and the WebSocket stay in OpenClaw's SDK.
import {createHash, randomUUID} from 'node:crypto';
import {mkdtempSync, rmSync} from 'node:fs';
import {readFile, realpath, stat, writeFile} from 'node:fs/promises';
import {createRequire} from 'node:module';
import {homedir, tmpdir} from 'node:os';
import {basename, extname, join} from 'node:path';
import {createInterface} from 'node:readline';
import {pathToFileURL} from 'node:url';
import {execFileSync} from 'node:child_process';

export async function localClient(callbacks) {
  const home = homedir();
  const roots = [
    process.env.CLANKER_OPENCLAW_ROOT, join(home, '.openclaw/git-install/openclaw'),
    join(home, '.npm-global/lib/node_modules/openclaw'), '/usr/lib/node_modules/openclaw',
    '/usr/local/lib/node_modules/openclaw'
  ];
  let sdk;
  for (const root of roots.filter(Boolean)) {
    const req = createRequire(join(root, 'package.json'));
    try {
      req.resolve('openclaw/plugin-sdk/gateway-runtime');
    } catch {
      continue;
    }
    sdk = k => import(pathToFileURL(req.resolve('openclaw/plugin-sdk/' + k)));
    break;
  }
  if (!sdk) throw Error('sdk');
  const [{GatewayClient, resolveGatewayAuth}, {readConfigFileSnapshot}, {resolveGatewayPort}] =
      await Promise.all(['gateway-runtime', 'health', 'gateway-config-runtime'].map(sdk));
  const snapshot = await readConfigFileSnapshot();
  if (!snapshot.valid) throw Error('configuration');
  const cfg = snapshot.config;
  if (cfg.gateway?.tls?.enabled || cfg.gateway?.mode === 'remote') throw Error('local');
  const auth = resolveGatewayAuth({authConfig: cfg.gateway?.auth, env: process.env});
  const host = `127.0.0.1:${resolveGatewayPort(cfg)}`;
  const client = new GatewayClient({
    url: `ws://${host}`,
    origin: `http://${host}`,
    token: auth.token,
    password: auth.password,
    clientName: 'gateway-client',
    clientDisplayName: 'Clanker Center',
    mode: 'webchat',
    role: 'operator',
    sharedStateMode: 'read-only',
    scopes: ['operator.read', 'operator.write', 'operator.approvals'],
    caps: ['session-scoped-events', 'approvals'],
    requestTimeoutMs: 25000,
    ...callbacks
  });
  client.origin = `http://${host}`;
  return client;
}
const MiB = 1048576;
const types = {
  png: 'image/png', jpg: 'image/jpeg', jpeg: 'image/jpeg', webp: 'image/webp', gif: 'image/gif',
  pdf: 'application/pdf', zip: 'application/zip', json: 'application/json', txt: 'text/plain',
  log: 'text/plain', md: 'text/markdown', csv: 'text/csv', html: 'text/html', mp4: 'video/mp4',
  webm: 'video/webm', mp3: 'audio/mpeg', wav: 'audio/wav', ogg: 'audio/ogg'
};
const extension = name => extname(name).slice(1).toLowerCase();
const mimeOf = name => types[extension(name)] ?? 'application/octet-stream';
export async function readAttachments(paths, limits) {
  const list = [];
  let total = 0;
  for (const path of paths) {
    const info = await stat(path), mimeType = mimeOf(path), image = mimeType.startsWith('image/');
    if (!info.isFile() || !info.size || info.size > (image ? limits.image : limits.file)) throw Error('size');
    if ((total += info.size) > limits.total) throw Error('size');
    const data = await readFile(path);
    list.push({
      type: image ? 'image' : 'file',
      mimeType,
      fileName: basename(path),
      origin: 'file',
      sizeBytes: data.length,
      content: data.toString('base64')
    });
  }
  return list;
}
const string = x => typeof x === 'string' ? x : '';
function content(m) {
  if (!m || !['user', 'assistant'].includes(m.role) || m.isReasoning || m.display === false) return '';
  if (typeof m.content === 'string') return m.content.trim();
  if (!Array.isArray(m.content)) return '';
  return m.content.filter(v => v?.type === 'text' && !v.isReasoning)
      .map(v => string(v.text))
      .join('\n')
      .trim();
}
function media(p) {
  const a = p.attachment ?? p, mime = string(a.mimeType);
  return {
    id: string(a.artifactId),
    name: (string(a.alt) || string(a.fileName) || string(a.label) || 'Attachment').replace(/\s+/g, ' ').slice(0, 160),
    mime,
    image: a.kind === 'image' || mime.startsWith('image/') || /image/.test(p.type),
    w: Math.round(a.width) || 0,
    h: Math.round(a.height) || 0,
    size: a.sizeBytes ?? 0
  };
}
// Text and media in message order. Hidden reasoning and tool output never leave this function.
export function parts(m) {
  const body = content(m);
  if (!m || !['user', 'assistant'].includes(m.role) || m.isReasoning || m.display === false) return [];
  const facts = m.role === 'user' && Array.isArray(m.__openclaw?.media) ? m.__openclaw.media : [];
  const list = [];
  if (m.role === 'user' || !Array.isArray(m.content)) {
    if (body) list.push({text: body});
  } else
    for (const p of m.content) {
      const last = list.at(-1);
      if (p?.type === 'text' && !p.isReasoning && string(p.text).trim())
        last?.text ? last.text += '\n' + p.text : list.push({text: p.text});
      else if (/^(image|image_url|input_image|attachment|video|audio|file|document)$/.test(p?.type))
        list.push({media: media(p)});
    }
  if (!facts.length && m.role === 'user' && Array.isArray(m.content))
    for (const p of m.content)
      if (/^(image|attachment|video|audio|file)$/.test(p?.type)) list.push({media: media(p)});
  for (const f of facts) {
    const name = string(f.url).startsWith('media://inbound/') ? f.url.slice(16) : '';
    list.push({
      media: {...media({...f, mimeType: f.contentType, type: ''}), id: name && basename(name) === name ? 'inbound:' + name : ''}
    });
  }
  for (const p of list)
    if (p.text) p.text = p.text.trim();
  return list;
}
function model(s) {
  return string(s?.modelDisplayName) || string(s?.activeModel) || string(s?.model);
}
function webSession(s) {
  return s.kind === 'direct' && !s.isBackground && !s.isDock && !s.archived &&
      /^agent:[^:]+:(dashboard:|webchat:|clanker:|main$)/.test(s.key);
}
const labels = {pinned: 'Pinned', ungrouped: 'Other', groups: 'Group chats', work: 'Work'};
function sectionOf(s) {
  if (s.pinned) return 'pinned';
  const group = string(s.category).trim();
  return group ? `category:${group}` : s.workSession || s.acpSession ? 'work' : 'ungrouped';
}
// Mirrors the Control UI sidebar: pins, then the saved section order. Groups missing from
// that order go before its first built-in section. Empty groups remain visible.
export function sections(rows, catalog = {}) {
  const used = new Set(rows.map(r => r.section));
  const names = (catalog.groups ?? []).toSorted((a, b) => a.position - b.position).map(g => `category:${g.name}`);
  const extra = [...used].filter(id => id.startsWith('category:') && !names.includes(id)).sort();
  const left = new Set([...names, ...extra]), builtin = ['ungrouped', 'groups', 'work'];
  const order = [];
  let at = -1;
  for (const id of new Set(catalog.sectionOrder ?? [])) {
    if (builtin.includes(id)) {
      if (at < 0) at = order.length;
      order.push(id);
    } else if (left.delete(id))
      order.push(id);
  }
  order.splice(at < 0 ? order.length : at, 0, ...left);
  builtin.forEach((id, i) => {
    if (!order.includes(id)) order.splice(i ? order.indexOf(builtin[i - 1]) + 1 : order.length, 0, id);
  });
  return ['pinned', ...order].filter(id => id.startsWith('category:') || used.has(id))
      .map(id => ({id, title: labels[id] ?? id.slice(9)}));
}
export function bridge(client, out, files = {}) {
  // Conservative defaults until the Gateway reports its own policy.
  let limits = {image: 6 * MiB, file: 18 * MiB, total: 18 * MiB};
  const known = new Map(), closed = new Set();
  let approver = false;
  let selected = '', generation = 0, online = false, writable = false, version = 0;
  let groups = {}, catalog = new Map(), current = null, timer, listTimer, issued = 0;
  const ownRuns = new Map();
  const error = (op, key, code) => out({type: 'error', op, key, code});
  const call = (method, params) => client.request(method, params);
  async function list(subscribe = false) {
    const rev = ++version;
    const [data, saved] = await Promise.all([
      call(subscribe ? 'sessions.subscribe' : 'sessions.list', {limit: 200, includeDerivedTitles: true}),
      call('sessions.groups.list', {}).catch(() => null)
    ]);
    if (rev !== version || !online) return;
    if (saved) groups = saved;
    const rows =
        (data.list ?? data).sessions.filter(webSession).map(s => ({
                                                              key: s.key,
                                                              title: (string(s.displayName) ||
                                                                      string(s.derivedTitle) ||
                                                                      string(s.label) || 'New conversation')
                                                                         .replace(/\s+/g, ' ')
                                                                         .slice(0, 200),
                                                              model: model(s),
                                                              agent: string(s.agentId),
                                                              active: !!s.hasActiveRun,
                                                              disabled: !!s.sendDisabledReason,
                                                              updated: s.updatedAt ?? 0,
                                                              started: s.hasActiveRun ? s.startedAt ?? 0 : 0,
                                                              section: sectionOf(s)
                                                            }));
    catalog = new Map(rows.map(x => [x.key, x]));
    out({type: 'list', rows, sections: sections(rows, groups), writable, limits});
  }
  async function history(older = false) {
    const key = selected, rev = generation, seq = ++issued;
    if (!key || !online) return;
    const cursor = older ? current?.cursor : undefined;
    if (older && !cursor) return;
    const data = await call('chat.history', {sessionKey: key, limit: 80, maxBytes: 393216, cursor});
    if (key !== selected || rev !== generation || !online || (!older && seq < current?.last)) return;
    const info = data.sessionInfo ?? {}, id = data.sessionId;
    if (!id || data.sessionKey !== key) throw Error('session');
    const messages = [];
    const typed = new Set(data.messages.filter(m => m.role === 'user' && !m.__openclaw?.importedFrom).map(content));
    for (const m of data.messages) {
      // CLI runtimes import their own copy of a prompt that had files; the original is already here.
      if (m.role === 'user' && m.__openclaw?.importedFrom) {
        const echo = content(m);
        if (echo.startsWith('[media attached') && typed.has(echo.replace(/^(\[media attached[^\n]*\n?)+/, '').trim()))
          continue;
      }
      const list = parts(m), text = content(m);
      if (!list.length) continue;
      for (const p of list)
        if (p.media?.id) known.set(p.media.id, {...p.media, key});
      messages.push({
        user: m.role === 'user',
        text,
        parts: list,
        id: string(m.__openclaw?.id) || string(m.id) || `${m.role}:${m.timestamp}:${text.length}`
      });
    }
    const reset = !!data.windowReset || current?.id !== id;
    if (reset) current = {id, expanded: false};
    if (older && !reset) current.expanded = true;
    if (!current.expanded || older) current.cursor = data.olderCursor || '';
    if (!older) current.last = seq;
    current.disabled = !!info.sendDisabledReason;
    const active = !!(info.hasActiveRun || data.inFlightRun);
    if (!active && !older && ownRuns.get(key)?.seen) ownRuns.delete(key);
    if (!older && active) refresh(6000);
    if (active && ownRuns.has(key)) ownRuns.get(key).seen = true;
    out({
      type: 'history',
      key,
      id,
      older: older && !reset,
      reset,
      more: !!current.cursor,
      messages,
      active,
      started: active ? data.inFlightRun?.startedAt ?? info.startedAt ?? 0 : 0,
      disabled: current.disabled,
      model: model(info),
      canStop: !!ownRuns.get(key)
    });
  }
  // Resolve through approval.get: its presentation is the reviewer-safe text the official UI shows.
  async function approval(id, session = '') {
    if (!id || closed.has(id)) return;
    const data = await call('approval.get', {id}), a = data?.approval ?? data, p = a?.presentation;
    if (closed.has(id) || !online) return;
    if (!p || a.status !== 'pending' || a.canDecide === false) return;
    out({
      type: 'approval',
      id,
      kind: p.kind,
      title: p.kind === 'exec' ? 'Run this command?' : string(p.title),
      body: p.kind === 'exec' ? string(p.commandText) : [p.description, p.detail].filter(Boolean).join('\n\n'),
      warning: string(p.warningText),
      where: [p.agentId, p.toolName, p.host ?? p.nodeId].filter(Boolean).join('  /  '),
      session: string(a.sourceSessionKey) || session,
      decisions: p.allowedDecisions.filter(d => ['deny', 'allow-once', 'allow-always'].includes(d)),
      expires: a.expiresAtMs
    });
  }
  async function approvals() {
    if (!approver) return;
    const lists = await Promise.all(
        ['exec', 'plugin', 'openclaw'].map(k => call(`${k}.approval.list`, {}).catch(() => [])));
    for (const item of lists.flatMap(l => Array.isArray(l) ? l : l?.approvals ?? []))
      approval(string(item.id), string(item.request?.sessionKey)).catch(() => {});
  }
  async function bytes(id, max) {
    const {key} = known.get(id), data = await call('artifacts.download', {sessionKey: key, artifactId: id});
    if (data.encoding === 'base64') {
      if (data.data.length > max * 4 / 3 + 4) throw Error('size');
      return Buffer.from(data.data, 'base64');
    }
    return files.fetch(data.url, max);
  }
  // Uploads already live in this machine's OpenClaw media folder, so they are only referenced.
  async function inbound(id) {
    const root = await realpath(join(process.env.OPENCLAW_STATE_DIR || join(homedir(), '.openclaw'), 'media/inbound'));
    const path = await realpath(join(root, id.slice(8)));
    if (join(root, basename(path)) !== path) throw Error('path');
    return path;
  }
  async function load(id) {
    const item = known.get(id);
    if (id.startsWith('inbound:')) return inbound(id);
    const ext = Object.keys(types).find(k => types[k] === item.mime) ?? 'bin';
    const path = join(files.dir, createHash('sha256').update(id).digest('hex').slice(0, 32) + '.' + ext);
    await writeFile(path, await bytes(id, 12 * MiB), {mode: 0o600});
    return path;
  }
  async function save(id) {
    const item = known.get(id);
    const data = id.startsWith('inbound:') ? await readFile(await inbound(id)) : await bytes(id, 128 * MiB);
    const clean = basename(item.name.replace(/[\x00-\x1f\\/]/g, '_')).replace(/^\.+/, '') || 'attachment';
    const ext = extname(clean), stem = clean.slice(0, clean.length - ext.length);
    for (let i = 0; i < 100; ++i) {
      const path = join(files.downloads(), i ? `${stem} (${i})${ext}` : clean);
      try {
        await writeFile(path, data, {flag: 'wx'});
        return path;
      } catch (e) {
        if (e.code !== 'EEXIST') throw e;
      }
    }
    throw Error('name');
  }
  let due = 0;
  function refresh(delay = 450) {
    if (!selected || (timer && due <= Date.now() + delay)) return;
    clearTimeout(timer);
    due = Date.now() + delay;
    timer = setTimeout(() => {
      timer = null;
      history().catch(() => error('sync', selected, 'history'));
    }, delay);
  }
  function roster() {
    if (!listTimer)
      listTimer = setTimeout(() => {
        listTimer = null;
        if (online) list().catch(() => {});
      }, 2100);
  }
  async function select(key) {
    const old = selected, rev = ++generation;
    selected = key;
    current = null;
    clearTimeout(timer);
    timer = null;
    if (old && old !== key) call('sessions.messages.unsubscribe', {key: old}).catch(() => {});
    await call('sessions.messages.subscribe', {key});
    if (rev === generation) await history();
  }
  async function command(m) {
    const key = string(m.key), op = m.op;
    if (op === 'media' || op === 'save') {
      const id = string(m.id);
      try {
        if (!known.has(id)) throw Error('unknown');
        out({type: op === 'media' ? 'media' : 'saved', id, path: await (op === 'media' ? load : save)(id)});
      } catch {
        out({type: 'media-error', id, op});
      }
      return;
    }
    try {
      if (!online) throw Error('offline');
      if (op === 'decide') {
        if (!approver) throw Error('readonly');
        const result = await call('approval.resolve', {id: m.id, kind: m.kind, decision: m.decision});
        closed.add(m.id);
        out({type: 'approval-end', id: m.id, applied: result?.applied !== false});
        return;
      }
      if (op === 'refresh') {
        await list();
        if (selected) await history();
        return;
      }
      if (op === 'select' && catalog.has(key)) {
        await select(key);
        return;
      }
      if (op === 'older' && key === selected) {
        await history(true);
        return;
      }
      if (!writable) throw Error('readonly');
      if (op === 'new') {
        const key = `agent:main:dashboard:${randomUUID()}`;
        const created = await call('sessions.create', {
          key,
          agentId: 'main',
          idempotencyKey: randomUUID(),
          ...string(m.category) ? {category: m.category} : {}
        });
        const actual = created.key ?? created.sessionKey ?? key;
        await list();
        if (!catalog.has(actual)) throw Error('new');
        out({type: 'created', key: actual});
        return;
      }
      if (op === 'move' && catalog.has(key)) {
        const row = catalog.get(key);
        // Matches the Control UI: choosing a group takes the chat out of Pinned.
        await call('sessions.patch', {
          key,
          category: string(m.category) || null,
          ...row.section === 'pinned' ? {pinned: false} : {}
        });
        await list();
        return;
      }
      if (!current || selected !== key || m.id !== current.id || !catalog.has(key) ||
          catalog.get(key).disabled || current.disabled)
        throw Error('changed');
      const paths = Array.isArray(m.files) ? m.files : [];
      if (op === 'send' && typeof m.text === 'string' && (m.text.trim() || paths.length) &&
          Buffer.byteLength(m.text) <= 32768) {
        let attachments;
        try {
          attachments = await readAttachments(paths, limits);
        } catch {
          error('attach', key, 'attachment');
          return;
        }
        if (selected !== key || !online) {
          error('attach', key, 'changed');
          return;
        }
        const request = randomUUID();
        const result = await call('chat.send', {
          sessionKey: key,
          sessionId: current.id,
          expectedSessionId: current.id,
          message: m.text,
          deliver: false,
          ...attachments.length ? {attachments} : {},
          idempotencyKey: request
        });
        const run = string(result.runId);
        if (run) ownRuns.set(key, {run, seen: false});
        out({type: 'accepted', key, canStop: !!run});
        refresh();
        roster();
        return;
      }
      if (op === 'stop' && ownRuns.has(key)) {
        await call('chat.abort', {sessionKey: key, runId: ownRuns.get(key).run});
        refresh();
        return;
      }
      throw Error('invalid');
    } catch (e) {
      error(op, key, typeof e.code === 'string' ? e.code : 'unavailable');
    }
  }
  const callbacks = {
    onHelloOk: async h => {
      online = true;
      writable = h.auth?.scopes?.includes('operator.write') ?? false;
      approver = h.auth?.scopes?.includes('operator.approvals') ?? false;
      const cap = h.policy?.attachments;
      const total = Math.floor(((h.policy?.maxPayload ?? 25 * MiB) - 256 * 1024) * 3 / 4);
      limits = {image: cap?.maxImageBytes ?? limits.image, file: cap?.maxBytes ?? limits.file, total};
      approvals().catch(() => {});
      try {
        await list(true);
        if (selected && catalog.has(selected)) await select(selected);
      } catch {
        error('connect', '', 'list');
      }
    },
    onClose: () => {
      online = false;
      generation++;
      version++;
      current = null;
      out({type: 'offline'});
    },
    onConnectError: () => out({type: 'offline'}),
    onReconnectPaused: () => out({type: 'offline'}),
    onGap: () => {
      roster();
      refresh();
    },
    onEvent: ({event, payload: p}) => {
      if (!online || !p) return;
      const gate = /^(exec|plugin|openclaw)\.approval\.(requested|resolved)$/.exec(event);
      if (gate) {
        if (gate[2] === 'requested') approval(string(p.id), string(p.request?.sessionKey)).catch(() => {});
        else if (p.id) {
          closed.add(p.id);
          out({type: 'approval-end', id: p.id, applied: true});
        }
        return;
      }
      if (event === 'sessions.changed') {
        roster();
        if ((p.key ?? p.sessionKey) === selected) refresh(900);
        return;
      }
      const key = p.sessionKey ?? p.key;
      if (event === 'chat' && ['final', 'aborted', 'error'].includes(p.state)) {
        if (ownRuns.get(key)?.run === p.runId) ownRuns.delete(key);
        if (key === selected) {
          out({type: 'end', key, failed: p.state === 'error'});
          refresh(180);
        }
        roster();
        return;
      }
      if (key !== selected || !selected) return;
      if (event === 'session.message' || event === 'session.lifecycle') refresh();
      if (event === 'chat' && p.state === 'delta') {
        const text = content({role: 'assistant', ...p.message});
        if (text) out({type: 'stream', key, text});
      }
    }
  };
  return {command, callbacks};
}
async function main() {
  const out = x => process.stdout.write(JSON.stringify(x) + '\n');
  const lines = createInterface({input: process.stdin, crlfDelay: Infinity});
  let client;
  const dir = mkdtempSync(join(process.env.XDG_RUNTIME_DIR || tmpdir(), 'clanker-center-'));
  process.on('exit', () => rmSync(dir, {recursive: true, force: true}));
  for (const signal of ['SIGTERM', 'SIGINT', 'SIGHUP']) process.on(signal, () => process.exit(0));
  const files = {
    dir,
    downloads() {
      try {
        return execFileSync('xdg-user-dir', ['DOWNLOAD'], {encoding: 'utf8'}).trim() || homedir();
      } catch {
        return join(homedir(), 'Downloads');
      }
    },
    async fetch(url, max) {
      const target = new URL(url, client.origin);
      if (target.origin !== client.origin) throw Error('origin');
      const r = await fetch(target, {redirect: 'error', signal: AbortSignal.timeout(30000)});
      if (!r.ok || Number(r.headers.get('content-length')) > max) throw Error('download');
      const data = Buffer.from(await r.arrayBuffer());
      if (data.length > max) throw Error('size');
      return data;
    }
  };
  lines.once('close', () => {
    client?.stop();
    process.exit(0);
  });
  process.stdout.on('error', () => process.exit(0));
  const api = bridge({request: (...args) => client.request(...args)}, out, files);
  client = await localClient(api.callbacks);
  lines.on('line', line => {
    try {
      void api.command(JSON.parse(line));
    } catch {
    }
  });
  client.start();
}
if (process.argv[1] && import.meta.url === pathToFileURL(process.argv[1]).href)
  main().catch(() => {
    process.stdout.write('{"type":"offline"}\n');
    process.exitCode = 1;
    process.stdin.destroy();
  });
