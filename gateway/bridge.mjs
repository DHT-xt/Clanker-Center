// A private stdio adapter, not a server. Authentication and the WebSocket stay in OpenClaw's SDK.
import {createHash, randomUUID} from 'node:crypto';
import {mkdtempSync, rmSync} from 'node:fs';
import {readFile, realpath, stat, writeFile} from 'node:fs/promises';
import {createRequire} from 'node:module';
import {homedir, tmpdir} from 'node:os';
import {basename, dirname, extname, join, normalize} from 'node:path';
import {createInterface} from 'node:readline';
import {fileURLToPath, pathToFileURL} from 'node:url';
import {execFile, execFileSync} from 'node:child_process';
import {promisify} from 'node:util';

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
    scopes: ['operator.read', 'operator.write', 'operator.approvals', 'operator.talk'],
    caps: ['session-scoped-events', 'approvals', 'tool-events'],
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
  glb: 'model/gltf-binary', gltf: 'model/gltf+json', webm: 'video/webm', mov: 'video/quicktime', mkv: 'video/x-matroska', m4v: 'video/x-m4v', avi: 'video/x-msvideo', mp3: 'audio/mpeg', wav: 'audio/wav', ogg: 'audio/ogg'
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
const run = promisify(execFile);
const shapes = new Set(['glb', 'gltf', 'blend', 'fbx', 'obj', 'stl', 'ply']);
export const isModel = name => shapes.has(extension(name));
// OpenClaw does not deliver 3D files, so agents mention where they saved them. Find those paths.
export function modelPaths(text) {
  const kinds = `\\.(?:${[...shapes].join('|')})`, found = new Set();
  const add = (path, link) => {
    path = path.replace(/^file:\/\//, '');
    if (link) {
      try {
        path = decodeURIComponent(path);
      } catch {
      }
    }
    if (path.startsWith('/') && !path.includes('\0')) found.add(normalize(path));
  };
  const all = (pattern, link) => {
    for (const m of text.matchAll(new RegExp(pattern, 'gim'))) add(m[1], link);
  };
  all(`\\]\\(<?((?:file://)?/[^)>\\n]+${kinds})>?\\)`, true);
  all(`\`(/[^\`\\n]+${kinds})\``);
  all(`^\\s*(?:MEDIA:\\s*)?(/[^\\n\`*<>|]+${kinds})\\s*$`);
  all(`(?:^|[\\s"'(*])(/[^\\s"'\`()<>|*]+${kinds})(?![\\w/.-]*\\w)`);
  return [...found].slice(0, 6);
}
// What a person would want to hear: no code, link targets, table rules or emoji.
export function speakable(text) {
  return text.replace(/```[\s\S]*?(```|$)/g, '\n')
      .replace(/!?\[([^\]]*)\]\([^)]*\)/g, '$1')
      .replace(/https?:\/\/\S+/g, 'link')
      .replace(/^[ \t]*\|?[ \t:|-]+\|[ \t:|-]*$/gm, '')
      .replace(/^[ \t]*\|(.*)\|[ \t]*$/gm, (_, row) => row.split('|').map(c => c.trim()).filter(Boolean).join(', ') + '.')
      .replace(/^\s*(MEDIA:.*|<\/?\w[^>]*>)\s*$/gm, '')
      .replace(/^\s*(#{1,6}|>|[-*+])\s+/gm, '')
      .replace(/`([^`]*)`/g, '$1')
      .replace(/[*_~]{2,}/g, '')
      .replace(/(\p{Extended_Pictographic}|[\u200d\ufe0f])+/gu, '')
      .replace(/[ \t]+/g, ' ')
      .replace(/ *\n\s*/g, '\n')
      .trim();
}
// Short first piece so playback starts early; later pieces render while it plays.
export function speechPieces(text, first = 180, rest = 420) {
  const pieces = [];
  let now = '';
  const limit = () => pieces.length ? rest : first;
  const flush = () => {
    if (now.trim()) pieces.push(now.trim());
    now = '';
  };
  for (let part of text.match(/[^.!?\n]+[.!?]*[\n\s]*/g) ?? []) {
    if (now && now.length + part.length > limit()) flush();
    while (part.length > limit()) {
      const cut = part.lastIndexOf(' ', limit()), at = cut > 0 ? cut : limit();
      now = part.slice(0, at);
      part = part.slice(at);
      flush();
    }
    now += part;
  }
  flush();
  return pieces;
}
// G.711 mu-law, the telephone format the Gateway's transcription relay asks for.
export function mulaw(pcm) {
  const out = Buffer.alloc(pcm.length >> 1);
  for (let i = 0; i < out.length; ++i) {
    let s = pcm.readInt16LE(i * 2);
    const sign = s < 0 ? 0x80 : 0;
    s = Math.min(Math.abs(s), 32635) + 132;
    const e = 31 - Math.clz32(s) - 7;
    out[i] = ~(sign | e << 4 | s >> e + 3 & 15);
  }
  return out;
}
function media(p) {
  const a = p.attachment ?? p, mime = string(a.mimeType);
  return {
    id: string(a.artifactId),
    name: (string(a.alt) || string(a.fileName) || string(a.label) || 'Attachment').replace(/\s+/g, ' ').slice(0, 160),
    mime,
    model: isModel(string(a.fileName) || string(a.label) || string(a.alt)),
    image: a.kind === 'image' || mime.startsWith('image/') || /image/.test(p.type),
    w: Math.round(a.width) || 0,
    h: Math.round(a.height) || 0,
    size: a.sizeBytes ?? 0
  };
}
const actions = {
  exec: 'Run command', bash: 'Run command', process: 'Check command', read: 'Read file', write: 'Write file',
  edit: 'Edit file', apply_patch: 'Edit files', ls: 'List folder', grep: 'Search files', glob: 'Find files',
  web_search: 'Search the web', websearch: 'Search the web', web_fetch: 'Open page', webfetch: 'Open page',
  image_generate: 'Create image', view_image: 'Look at image', memory_search: 'Search memory', toolsearch: 'Find tool'
};
// One line describing a tool call: what it is for and what it runs. Its output is never included.
export function step(id, name, args, state) {
  const short = string(name).replace(/^mcp__[^_]+(?:_[^_]+)*__/, ''), a = args && typeof args === 'object' ? args : {};
  const flat = x => string(x).replace(/\s+/g, ' ').trim();
  const detail = [a.command, a.cmd, a.path, a.file_path, a.query, a.url, a.pattern, a.prompt, a.action].map(flat).find(Boolean);
  const label = flat(a.title) || flat(a.description) || actions[short.toLowerCase()] || short.replace(/_+/g, ' ') || 'Tool';
  return {tool: {id: string(id), label: label.slice(0, 160), detail: (detail ?? '').slice(0, 400), state}};
}
// Saved outcomes by call id. Runtimes store results as content blocks or as separate rows.
function outcomes(messages) {
  const found = new Map();
  for (const m of messages) {
    if (m.toolCallId) found.set(m.toolCallId, !!m.isError);
    if (Array.isArray(m.content))
      for (const p of m.content)
        if (p?.type === 'tool_result' || p?.type === 'toolResult') found.set(p.tool_use_id ?? p.toolCallId, !!(p.is_error ?? p.isError));
  }
  return found;
}
// Two views of one growing reply: a snapshot and the pieces heard live before it arrived.
export function join2(snapshot, heard) {
  if (!heard || snapshot.includes(heard)) return snapshot;
  for (let n = Math.min(snapshot.length, heard.length); n > 0; --n)
    if (snapshot.endsWith(heard.slice(0, n))) return snapshot + heard.slice(n);
  return heard.startsWith(snapshot) ? heard : snapshot + heard;
}
// Text and media in message order. Hidden reasoning and tool output never leave this function.
export function parts(m, results = new Map(), running = false) {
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
      else if (/^(toolcall|tool_use)$/i.test(p?.type)) {
        const known = results.has(p.id);
        list.push(step(p.id, p.name, p.arguments ?? p.input, known ? results.get(p.id) ? 'failed' : 'done' : running ? 'running' : 'done'));
      }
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
  let approver = false, talker = false;
  let dictation = null, speech = 0, converting = Promise.resolve();
  const modelFacts = new Map();
  // The reply being written: text pieces and tool calls, placed by their offset in the text.
  let live = null, finished = '', saved = {texts: [], ids: new Set()};
  function liveRun(run) {
    if (!live || live.run !== run) live = {run, text: '', tools: [], whole: false};
    return live;
  }
  function noteTool(target, d) {
    if (!d?.toolCallId) return;
    let t = target.tools.find(x => x.id === d.toolCallId);
    if (!t) {
      t = {id: d.toolCallId, name: d.name, args: d.args, at: d.bufferEnd ?? d.textLengthBeforeTool ?? target.text.length, state: 'running'};
      target.tools.push(t);
    }
    if (d.args) t.args = d.args;
    if (d.phase === 'result' || d.phase === 'end') t.state = d.isError ? 'failed' : 'done';
  }
  function showLive() {
    if (!live || !selected) return;
    let from = 0;
    for (const text of saved.texts) {
      const at = live.text.indexOf(text, from);
      if (at >= 0) from = at + text.length;
    }
    const list = [], add = text => {
      if (text.trim()) list.push({text: text.trim()});
    };
    let at = from;
    for (const t of live.tools.filter(t => !saved.ids.has(t.id)).sort((a, b) => a.at - b.at)) {
      const cut = Math.max(at, Math.min(t.at, live.text.length));
      add(live.text.slice(at, cut));
      at = cut;
      list.push(step(t.id, t.name, t.args, t.state));
    }
    add(live.text.slice(at));
    if (list.length) out({type: 'stream', key: selected, text: live.text.slice(from).trim(), parts: list});
  }
  let selected = '', generation = 0, online = false, writable = false, version = 0;
  let groups = {}, catalog = new Map(), current = null, timer, listTimer, issued = 0;
  const ownRuns = new Map();
  const error = (op, key, code) => out({type: 'error', op, key, code});
  const call = (method, params, timeoutMs) => client.request(method, params, timeoutMs ? {timeoutMs} : undefined);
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
    for (const s of (data.list ?? data).sessions)
      if (catalog.has(s.key)) Object.defineProperty(catalog.get(s.key), 'id', {value: s.sessionId});
    out({type: 'list', rows, sections: sections(rows, groups), writable, talker, limits});
  }
  async function history(older = false) {
    const key = selected, rev = generation, seq = ++issued;
    if (!key || !online) return;
    const cursor = older ? current?.cursor : undefined;
    if (older && !cursor) return;
    const data = await call('chat.history', {sessionKey: key, limit: 160, maxBytes: 786432, cursor});
    if (key !== selected || rev !== generation || !online || (!older && seq < current?.last)) return;
    const info = data.sessionInfo ?? {}, id = data.sessionId;
    if (!id || data.sessionKey !== key) throw Error('session');
    const messages = [];
    const typed = new Set(data.messages.filter(m => m.role === 'user' && !m.__openclaw?.importedFrom).map(content));
    const working = !!(info.hasActiveRun || data.inFlightRun), results = outcomes(data.messages);
    const turn = data.messages.findLastIndex(m => m.role === 'user' && content(m));
    for (const [index, m] of data.messages.entries()) {
      // CLI runtimes import their own copy of a prompt that had files; the original is already here.
      if (m.role === 'user' && m.__openclaw?.importedFrom) {
        const echo = content(m);
        if (echo.startsWith('[media attached') && typed.has(echo.replace(/^(\[media attached[^\n]*\n?)+/, '').trim()))
          continue;
      }
      const list = parts(m, results, working && index > turn), text = content(m);
      list.push(...await localModels(text, list));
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
    if (key !== selected || rev !== generation || !online) return; // Looking up model files takes a moment.
    const reset = !!data.windowReset || current?.id !== id;
    if (reset) current = {id, expanded: false};
    if (older && !reset) current.expanded = true;
    if (!current.expanded || older) current.cursor = data.olderCursor || '';
    if (!older) {
      current.last = seq;
      const recent = data.messages.slice(turn + 1).filter(m => m.role === 'assistant');
      saved = {
        texts: recent.map(content).filter(Boolean),
        ids: new Set(recent.flatMap(m => Array.isArray(m.content) ? m.content : []).filter(p => /^(toolcall|tool_use)$/i.test(p?.type)).map(p => p.id))
      };
      const run = data.inFlightRun;
      if (run) {
        const target = liveRun(run.runId), text = string(run.text);
        target.text = target.whole ? text.length > target.text.length ? text : target.text : join2(text, target.text);
        target.whole = true;
        for (const e of run.events ?? [])
          if (e.stream === 'tool') noteTool(target, e.data);
      } else if (!working)
        live = null;
    }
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
    if (!older && live) showLive();
  }
  async function localModels(text, list) {
    const out = [];
    for (const path of modelPaths(text)) {
      if (!modelFacts.has(path) || !modelFacts.get(path))
        modelFacts.set(path, await stat(path).then(s => s.isFile() && s.size ? s.size : 0, () => 0));
      const size = modelFacts.get(path), name = basename(path);
      if (size && !list.some(p => p.media?.name === name))
        out.push({media: {id: 'local:' + path, name, mime: mimeOf(name), model: true, image: false, w: 0, h: 0, size}});
    }
    return out;
  }
  async function model3d(id, convert) {
    const item = known.get(id);
    let path = id.slice(6);
    if (id.startsWith('inbound:')) path = await inbound(id);
    else if (!id.startsWith('local:')) {
      path = join(files.dir, createHash('sha256').update(id).digest('hex').slice(0, 32) + extname(item.name).toLowerCase());
      await writeFile(path, await bytes(id, 256 * MiB), {mode: 0o600});
    }
    const info = await stat(path);
    if (!info.isFile() || info.size > 512 * MiB) throw Error('size');
    if (['glb', 'gltf'].includes(extension(path)) && !convert) return path;
    const target = join(files.dir, createHash('sha256').update(`${path}:${info.mtimeMs}`).digest('hex').slice(0, 32) + '.glb');
    // One Blender at a time; each run reads the original and writes only our private copy.
    const job = converting.then(async () => {
      if (await stat(target).then(() => true, () => false)) return;
      await files.convert(path, target);
      await stat(target);
    });
    converting = job.catch(() => {});
    await job;
    return target;
  }
  async function speak(id, text) {
    const turn = ++speech, pieces = speechPieces(speakable(text).slice(0, 12000));
    try {
      if (!pieces.length) throw Error('empty');
      for (let i = 0; i < pieces.length; ++i) {
        const clip = await call('tts.speak', {text: pieces[i]}, 130000);
        if (turn !== speech) return;
        const path = join(files.dir, `speech-${turn}-${i}.wav`), data = Buffer.from(clip.audioBase64, 'base64');
        await files.wav(data, path);
        if (turn !== speech) return;
        out({type: 'speech', id, path, last: i + 1 === pieces.length});
      }
    } catch {
      if (turn === speech) out({type: 'speech-error', id});
    }
  }
  async function dictate(key) {
    if (dictation) throw Error('busy');
    const mine = dictation = {key, id: '', chain: Promise.resolve(), silent: false};
    try {
      const s = await call('talk.session.create', {
        mode: 'transcription', transport: 'gateway-relay', brain: 'none', sessionKey: key
      });
      mine.id = s.sessionId ?? s.transcriptionSessionId;
      mine.ulaw = /ulaw/.test(s.audio?.inputEncoding ?? '');
      if (!mine.ulaw && !/pcm/.test(s.audio?.inputEncoding ?? '')) throw Error('format');
      if (mine.silent) return finish(mine);
      out({type: 'dictation', state: 'ready', key, rate: s.audio.inputSampleRateHz});
    } catch (e) {
      if (mine.id) call('talk.session.close', {sessionId: mine.id}).catch(() => {});
      if (dictation === mine) dictation = null;
      throw e;
    }
  }
  async function finish(mine) {
    if (!mine.id || mine.closing) return;
    mine.closing = true;
    await mine.chain;
    await call('talk.session.close', {sessionId: mine.id}, 180000).catch(() => {
      mine.failed = true;
    });
    if (dictation !== mine) return;
    dictation = null;
    if (!mine.silent) out({type: 'dictation', state: mine.failed ? 'error' : 'done', key: mine.key});
  }
  // Archive first, then delete only what is archived: this needs no administrator access.
  async function remove(key) {
    const row = catalog.get(key), guard = {key, expectedSessionId: row.id};
    if (row.active || /:main$/.test(key)) throw Error('active');
    await call('sessions.patch', {...guard, archived: true});
    try {
      const result = await call('sessions.delete', {...guard, deleteTranscript: true, archivedOnly: true}, 60000);
      if (!result.deleted) throw Error('kept');
    } catch (e) {
      await call('sessions.patch', {...guard, archived: false}).catch(() => {});
      throw e;
    }
    if (selected === key) {
      selected = '';
      current = null;
      ++generation;
    }
    out({type: 'deleted', key});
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
  async function load(id, max = 12 * MiB) {
    const item = known.get(id);
    if (id.startsWith('inbound:')) return inbound(id);
    const ext = Object.keys(types).find(k => types[k] === item.mime) ?? 'bin';
    const path = join(files.dir, createHash('sha256').update(id).digest('hex').slice(0, 32) + '.' + ext);
    await writeFile(path, await bytes(id, /^video\//.test(item.mime) ? 256 * MiB : max), {mode: 0o600});
    return path;
  }
  // A still frame for videos and GIFs, sent or received.
  async function poster(id, path) {
    path ||= await load(id, 256 * MiB);
    const target = join(files.dir, createHash('sha256').update('poster:' + id + path).digest('hex').slice(0, 32) + '.png');
    await files.poster(path, target);
    return target;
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
    live = null;
    saved = {texts: [], ids: new Set()};
    clearTimeout(timer);
    timer = null;
    if (old && old !== key) call('sessions.messages.unsubscribe', {key: old}).catch(() => {});
    await call('sessions.messages.subscribe', {key});
    if (rev === generation) await history();
  }
  async function command(m) {
    const key = string(m.key), op = m.op;
    if (op === 'model') {
      const id = string(m.id);
      try {
        if (!known.get(id)?.model) throw Error('unknown');
        out({type: 'model', id, path: await model3d(id, !!m.convert)});
      } catch (e) {
        out({type: 'model-error', id, missing: e.code === 'ENOENT' && e.path === 'blender'});
      }
      return;
    }
    if (op === 'speak-stop') {
      ++speech;
      return;
    }
    if (op === 'audio') {
      const mine = dictation;
      if (!mine?.id || mine.closing || typeof m.data !== 'string') return;
      const pcm = Buffer.from(m.data, 'base64'), data = (mine.ulaw ? mulaw(pcm) : pcm).toString('base64');
      mine.chain = mine.chain.then(() => call('talk.session.appendAudio', {sessionId: mine.id, audioBase64: data}))
                       .catch(() => {
                         mine.failed = true;
                       });
      return;
    }
    if (op === 'dictate-stop' || op === 'dictate-cancel') {
      if (!dictation) return;
      dictation.silent ||= op === 'dictate-cancel';
      await finish(dictation);
      return;
    }
    if (op === 'poster') {
      const id = string(m.id), path = string(m.path);
      try {
        if (!path && !known.has(id)) throw Error('unknown');
        out({type: 'media', id: 'poster:' + id, path: await poster(id, path)});
      } catch {
        out({type: 'media-error', id: 'poster:' + id, op});
      }
      return;
    }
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
      if (op === 'speak' && typeof m.text === 'string') {
        await speak(string(m.id), m.text);
        return;
      }
      if (op === 'dictate' && catalog.has(key)) {
        if (!talker) throw Error('talk');
        await dictate(key);
        return;
      }
      if (op === 'delete' && catalog.has(key)) {
        await remove(key);
        await list();
        return;
      }
      if (op === 'delete-group' && groups.groups?.some(g => g.name === m.name)) {
        await call('sessions.groups.delete', {name: m.name});
        await list();
        return;
      }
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
      talker = h.auth?.scopes?.includes('operator.talk') ?? false;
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
      dictation = null;
      ++speech;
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
      if (event === 'talk.event') {
        const mine = dictation;
        if (!mine?.id || mine.silent || p.transcriptionSessionId !== mine.id) return;
        if (p.type === 'transcript' && p.final && string(p.text).trim())
          out({type: 'dictation', state: 'text', key: mine.key, text: p.text.trim()});
        if (p.type === 'error') mine.failed = true;
        if (p.type === 'close' && !mine.closing) { // Ended by the Gateway: time limit or provider failure.
          dictation = null;
          out({type: 'dictation', state: p.reason === 'completed' ? 'done' : 'error', key: mine.key});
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
        if (key === selected) finished = string(p.runId);
        if (key === selected) {
          out({type: 'end', key, failed: p.state === 'error'});
          refresh(180);
        }
        roster();
        return;
      }
      if (key !== selected || !selected) return;
      if (finished && p.runId === finished && event !== 'session.message') return; // Late events must not reopen a reply.
      if (event === 'session.message' || event === 'session.lifecycle') refresh();
      if (event === 'chat' && p.state === 'delta') {
        // Only the first delta (and replacements) carry the message. The rest just append.
        const target = liveRun(p.runId), full = p.message?.content;
        if (full !== undefined) {
          target.text = typeof full === 'string' ? full : full.filter(v => v?.type === 'text' && !v.isReasoning).map(v => string(v.text)).join('\n');
          target.whole = true;
        } else if (p.replace) {
          target.text = string(p.deltaText);
          target.whole = true;
        } else
          target.text += string(p.deltaText);
        if (target.whole) showLive();
        else refresh(60); // Joined halfway: fetch the beginning first.
      }
      if ((event === 'agent' && p.stream === 'tool') || event === 'session.tool') {
        const target = liveRun(p.runId);
        noteTool(target, p.data);
        if (target.whole || !target.text) showLive();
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
    async convert(from, to) {
      const script = join(dirname(fileURLToPath(import.meta.url)), 'to_glb.py');
      await run('blender', ['-b', '--factory-startup', '--disable-autoexec', '--python-exit-code', '3', '--python', script, '--', from, to],
          {timeout: 180000, maxBuffer: 32 * MiB, cwd: dir});
    },
    async poster(from, to) {
      const shot = at => run('ffmpeg', ['-v', 'error', '-y', '-protocol_whitelist', 'file', '-ss', at, '-i', 'file:' + from, '-frames:v', '1', '-vf', "scale='min(960,iw)':-2", to], {timeout: 30000});
      await shot('0.5').then(() => stat(to)).catch(() => shot('0'));
      await stat(to);
    },
    async wav(data, path) {
      if (data.subarray(0, 4).toString('latin1') === 'RIFF') return writeFile(path, data, {mode: 0o600});
      await writeFile(path + '.in', data, {mode: 0o600});
      await run('ffmpeg', ['-v', 'error', '-y', '-i', path + '.in', '-ac', '1', path], {timeout: 30000});
    },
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
