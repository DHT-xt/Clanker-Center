// A private stdio adapter, not a server. Authentication and the WebSocket stay in OpenClaw's SDK.
import {createHash, randomUUID} from 'node:crypto';
import {constants, mkdtempSync, rmSync} from 'node:fs';
import {copyFile, mkdir, open, readFile, realpath, stat, writeFile} from 'node:fs/promises';
import {createRequire} from 'node:module';
import {homedir, tmpdir} from 'node:os';
import {basename, dirname, extname, isAbsolute, join, normalize, resolve, sep} from 'node:path';
import {createInterface} from 'node:readline';
import {fileURLToPath, pathToFileURL} from 'node:url';
import {execFile, execFileSync} from 'node:child_process';
import {promisify} from 'node:util';
import {appHost, previewBackend, programKind} from './app.mjs';
import {activityHost} from './activity.mjs';
import {courseHost} from './course.mjs';
import {ankiHost} from './anki.mjs';
import {pageHost} from './page.mjs';
import {privateFolder, profileHost} from './profile.mjs';
import {rosterHost, sectionOrder} from './roster.mjs';
import {usageHost} from './usage.mjs';
import {makeModelPatch, modelControls} from './chat-models.mjs';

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
  const options = {
    url: `ws://${host}`,
    origin: `http://${host}`,
    token: auth.token,
    password: auth.password,
    clientName: 'gateway-client',
    clientDisplayName: 'Clanker Center',
    mode: 'webchat',
    role: 'operator',
    sharedStateMode: 'read-only',
    scopes: ['operator.read', 'operator.write', 'operator.approvals', 'operator.questions', 'operator.talk'],
    caps: ['session-scoped-events', 'approvals', 'tool-events', 'model-selection-policy', 'question-form-message'],
    requestTimeoutMs: 25000
  };
  const client = new GatewayClient({...options, ...callbacks});
  client.origin = `http://${host}`;
  client.link = () => ({address: host, signin: auth.token ? 'token' : auth.password ? 'password' : ''}); // How, never the secret itself
  // Portraits of people sit behind the Gateway's own sign-in. Only this computer's Gateway ever receives it.
  client.picture = async path => {
    const target = new URL(path, client.origin), secret = auth.token ?? auth.password;
    if (target.origin !== client.origin) throw Error('origin');
    const r = await fetch(target, {redirect: 'error', headers: secret ? {authorization: 'Bearer ' + secret} : {}, signal: AbortSignal.timeout(15000)});
    if (!r.ok) throw Error('picture');
    return Buffer.from(await r.arrayBuffer());
  };
  // One administrator call on a connection of its own, which ends with it.
  client.admin = (method, params) => new Promise((ok, no) => {
    const end = (f, v) => (clearTimeout(timer), once.stop(), f(v));
    const timer = setTimeout(() => end(no, Error('OpenClaw did not answer.')), 60000);
    const once = new GatewayClient({
      ...options, scopes: ['operator.admin', 'operator.read', 'operator.write'], onEvent() {}, onClose() {},
      onConnectError: e => end(no, e), onReconnectPaused: () => end(no, Error('OpenClaw refused administrator access.')),
      onHelloOk: () => once.request(method, params, {timeoutMs: 45000}).then(v => end(ok, v), e => end(no, e))
    });
    once.start();
  });
  return client;
}
const MiB = 1048576;
const types = {
  png: 'image/png', jpg: 'image/jpeg', jpeg: 'image/jpeg', webp: 'image/webp', gif: 'image/gif',
  pdf: 'application/pdf', zip: 'application/zip', json: 'application/json', htm: 'text/html', markdown: 'text/markdown', txt: 'text/plain',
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
// Documents the side panel can show, and how.
export function documentKind(name) {
  const ext = extension(name);
  if (['md', 'markdown'].includes(ext)) return 'md';
  if (['html', 'htm'].includes(ext)) return 'html';
  if (['png', 'jpg', 'jpeg', 'webp', 'gif'].includes(ext)) return 'image';
  if (shapes.has(ext)) return 'model';
  return /^(pdf|zip|gz|xz|7z|tar|rar|docx?|xlsx?|pptx?|mp[34]|webm|mov|mkv|avi|wav|ogg|exe|so|o|bin|wasm|ttf|otf|woff2?|sqlite|db)$/.test(ext) ? 'none' : 'text';
}
// Markdown and HTML files a reply mentions. Relative names only count when marked as code or a link.
export function documentPaths(text, root = '') {
  const found = new Set(), kinds = '\\.(?:md|markdown|html?)';
  const add = (path, link) => {
    if (/^(?!file:)[a-z][\w+.-]*:/i.test(path)) return;
    path = path.replace(/^file:\/\//, '').replace(/^~(?=\/)/, homedir());
    if (link) {
      try {
        path = decodeURIComponent(path);
      } catch {
      }
    }
    if (path.includes('\0') || (!isAbsolute(path) && !root)) return;
    found.add(normalize(isAbsolute(path) ? path : join(root, path)));
  };
  const all = (pattern, link) => {
    for (const m of text.matchAll(new RegExp(pattern, 'gim'))) add(m[1], link);
  };
  all(`\\]\\(<?([^)>\\n]+${kinds})(?:#[^)>\\n]*)?>?\\)`, true);
  all(`\`([^\`\\n]+${kinds})\``);
  all(`^\\s*(?:MEDIA:\\s*)?(~?/[^\\n\`*<>|]+${kinds})\\s*$`);
  all(`(?:^|[\\s"'(*])(~?/[^\\s"'\`()<>|*]+${kinds})(?![\\w/.-]*\\w)`);
  return [...found].slice(0, 12);
}
// Paths written as code that may be desktop programs, such as `src/main.py` or `/data/app/build/viewer`.
export function programPaths(text, root = '') {
  const found = new Set();
  for (const [, code] of text.matchAll(/`([^`\n]{2,400})`/g)) {
    const path = code.trim().replace(/^(?:\S*\/)?python3?\s+/, '').replace(/^~(?=\/)/, homedir());
    if (/^[a-z][\w+.-]*:|[*?$<>|;&]|^-/i.test(path) || path.includes('\0')) continue;
    if (!/\.(pyw?|qml|ui|AppImage|exe|x86_64|x86|bin)$/i.test(path) && !(path.includes('/') && !/\.\w{1,8}$/.test(path) && !path.endsWith('/'))) continue;
    if (isAbsolute(path) || root) found.add(normalize(isAbsolute(path) ? path : join(root, path)));
  }
  return [...found].slice(0, 12);
}
// Files moved by a shell command. Only plain `mv` with literal names is understood; anything else is skipped.
export function movesIn(command, cwd) {
  const moves = [];
  if (typeof command !== 'string' || command.includes('<<') || command.length > 20000) return moves;
  const words = [[]];
  let word = '', open = false, literal = true;
  const push = () => {
    if (open) words.at(-1).push({text: word, literal});
    word = '';
    open = false;
    literal = true;
  };
  for (let i = 0; i < command.length; ++i) {
    const c = command[i];
    if (c === "'") {
      const end = command.indexOf("'", i + 1);
      if (end < 0) return [];
      word += command.slice(i + 1, end);
      open = true;
      i = end;
    } else if (c === '"') {
      open = true;
      for (++i; command[i] !== '"'; ++i) {
        if (i >= command.length) return [];
        if (command[i] === '\\') ++i;
        else if (/[$`]/.test(command[i])) literal = false;
        word += command[i];
      }
    } else if (c === '\\') {
      if (command[++i] !== '\n') word += command[i] ?? '', open = true;
    } else if (/[;&|\n(){}]/.test(c)) {
      push();
      words.push([]);
    } else if (/\s/.test(c)) push();
    else {
      if (/[$`*?[~]/.test(c)) literal = false;
      word += c;
      open = true;
    }
  }
  push();
  for (const list of words) {
    const [name, ...args] = list;
    if (name?.text === 'cd') {
      const to = args.length === 1 && args[0].literal ? args[0].text : '';
      cwd = to && (cwd || isAbsolute(to)) ? resolve(cwd ?? '/', to) : null;
    }
    if (name?.text !== 'mv') continue;
    const paths = args.filter(a => !a.text.startsWith('-'));
    if (args.some(a => /^(-t|--target)/.test(a.text) || /[<>]/.test(a.text)) || paths.length < 2 || paths.some(a => !a.literal)) continue;
    if (!cwd && paths.some(a => !isAbsolute(a.text))) continue;
    const to = resolve(cwd ?? '/', paths.at(-1).text);
    for (const a of paths.slice(0, -1)) moves.push({from: resolve(cwd ?? '/', a.text), to, into: paths.length > 2 || paths.at(-1).text.endsWith('/')});
  }
  return moves;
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
    doc: ['md', 'html'].includes(documentKind(string(a.fileName) || string(a.label) || string(a.alt))),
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
  image_generate: 'Create image', view_image: 'Look at image', memory_search: 'Search memory', progress_card: 'Update progress', toolsearch: 'Find tool'
};
// One line describing a tool call: what it is for and what it runs. Its output is never included.
export function step(id, name, args, state) {
  const short = string(name).replace(/^mcp__[^_]+(?:_[^_]+)*__/, ''), a = args && typeof args === 'object' ? args : {};
  const flat = x => string(x).replace(/\s+/g, ' ').trim();
  const detail = [a.command, a.cmd, a.path, a.file_path, a.query, a.url, a.pattern, a.prompt, a.action].map(flat).find(Boolean);
  const label = flat(a.title) || flat(a.description) || actions[short.toLowerCase()] || short.replace(/_+/g, ' ') || 'Tool';
  if (short === 'ask_user') {
    const asked = Array.isArray(a.questions) ? a.questions.map(q => flat(q?.question)).filter(Boolean).join('   ') : flat(a.requiredAction?.instructions);
    return {tool: {id: string(id), label: a.requiredAction ? 'Your help' : 'Question', detail: asked.replace(/[*`]/g, '').slice(0, 400), state}};
  }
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
  return s.kind === 'direct' && !s.isBackground && !s.isDock &&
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
  const used = new Set(rows.map(r => r.section)), extra = [...used].filter(id => id.startsWith('category:')).sort();
  // "Other" is always there, so a chat can be dropped back into it.
  return ['pinned', ...sectionOrder(catalog, extra)].filter(id => id.startsWith('category:') || id === 'ungrouped' || used.has(id))
      .map(id => ({id, title: labels[id] ?? id.slice(9)}));
}
export function bridge(client, emit, files = {}) {
  // Every message is one complete state: the view may draw after any of them. Repeats are dropped.
  const lastOut = new Map(), repeats = new Set(['history', 'stream', 'details', 'list']);
  function out(m) {
    if (repeats.has(m.type)) {
      const text = JSON.stringify(m);
      if (lastOut.get(m.type) === text) return;
      lastOut.set(m.type, text);
    } else if (!/^(page-|anki-|course|activity|pins|attach|absorb|usage|profile|connections|media|model|doc|saved|speech)/.test(m.type))
      lastOut.clear();
    emit(m);
  }
  // Conservative defaults until the Gateway reports its own policy.
  let limits = {image: 6 * MiB, file: 18 * MiB, total: 18 * MiB};
  const known = new Map(), closed = new Set();
  let approver = false, talker = false;
  let dictation = null, speech = 0, converting = Promise.resolve();
  const modelFacts = new Map();
  let modelRead = 0;
  const modelSaves = new Map();
  async function fetchModelControls(key) {
    const [session, catalog] = await Promise.all([
      call('sessions.describe', {key}), call('models.list', {view: 'configured', sessionKey: key})
    ]);
    return modelControls(session, catalog);
  }
  async function sendModelControls(key) {
    const read = ++modelRead, rev = generation;
    const attached = () => online && selected === key && generation === rev && read === modelRead;
    try {
      const controls = await fetchModelControls(key);
      if (attached() && current?.id === controls.sessionId)
        out({type: 'chat-model-options', key, ...controls});
      else if (attached()) out({type: 'chat-model-error', key, message: 'The conversation changed. Reopen model settings.'});
    } catch {
      if (attached()) out({type: 'chat-model-error', key, message: 'Could not load the model catalog. Try again.'});
    }
  }
  async function updateModelControls(m, key) {
    const rev = generation;
    const attached = () => online && selected === key && generation === rev && current?.id === m.id;
    const job = (async () => {
      const controls = await fetchModelControls(key);
      if (!attached() || controls.sessionId !== m.id) throw Error('changed');
      if (m.revision && controls.revision && m.revision !== controls.revision) throw Error('changed');
      const patch = makeModelPatch(controls, m.field, m.value);
      await call('sessions.patch', {key, expectedSessionId: m.id, ...patch});
    })();
    modelSaves.set(key, job);
    try {
      await job;
      if (attached()) {
        out({type: 'chat-model-saved', key});
        await sendModelControls(key);
        refresh();
        roster();
      }
    } catch (e) {
      if (attached()) {
        out({type: 'chat-model-save-error', key, refreshing: true, message: e.message === 'changed' ? 'The model changed elsewhere. Select again.' :
          e.message === 'unsupported' ? 'This choice is not available for the current model.' : 'OpenClaw did not save this choice.'});
        await sendModelControls(key);
      }
    } finally {
      if (modelSaves.get(key) === job) modelSaves.delete(key);
    }
  }
  // Side panel: the plan, files this conversation touched, and one open document.
  const page = files.page?.(m => page && out(m)), app = files.app?.(m => app && out(m)), roots = new Map(), listed = new Map();
  let details = false, detailsTimer, mentioned = new Map(), moved = new Map(), doc = null, docTurn = 0;
  function rootOf(key) {
    if (!roots.has(key))
      roots.set(key, call('sessions.files.list', {sessionKey: key}).then(r => string(r.root), () => (roots.delete(key), '')));
    return roots.get(key);
  }
  const viewOf = async (path, name) => {
    const kind = documentKind(name);
    return ['text', 'none'].includes(kind) && await programKind(path) ? 'app' : kind;
  };
  const entry = async (path, more) => {
    const info = await stat(path).catch(() => null);
    if (!info?.isFile()) return null;
    const id = 'local:' + path, name = basename(path);
    listed.set(id, path);
    return {id, name, path, size: info.size, view: await viewOf(path, name), at: info.mtimeMs, ...more};
  };
  const plans = new Map(), touched = new Map();
  let detailRequest = 0;
  async function sendDetails() {
    const key = selected, rev = generation;
    if (!key || !online || !details) return;
    const request = ++detailRequest;
    const [card, list] = await Promise.all([
      call('progressCard.get', {sessionKey: key}).catch(() => plans.get(key)), call('sessions.files.list', {sessionKey: key}).catch(() => touched.get(key))
    ]); // A failed request repeats the last answer instead of emptying the panel.
    if (key !== selected || rev !== generation || !details || request !== detailRequest) return;
    // Route/file discovery below is asynchronous too. Commit neither cache until this snapshot wins.
    const root = string(list?.root), items = new Map();
    const put = async (path, more) => {
      const item = !items.has(path) && await entry(path, more);
      if (item) items.set(path, item);
    };
    for (const [from, to] of moved) await put(to, {kind: 'moved', from});
    const session = (list?.files ?? []).filter(f => !f.missing)
                        .map(f => ({kind: f.kind, path: isAbsolute(f.path) ? f.path : root && join(root, f.path)}))
                        .filter(f => f.path);
    for (const f of session.filter(f => f.kind === 'modified').slice(0, 80)) await put(f.path, {kind: 'modified'});
    for (const path of [...mentioned.keys()].slice(-60)) await put(path, {kind: 'mentioned'});
    for (const f of session.filter(f => f.kind === 'read').slice(0, 40)) await put(f.path, {kind: 'read'});
    if (key !== selected || rev !== generation || !details || request !== detailRequest) return;
    plans.set(key, card);
    touched.set(key, list);
    const c = card?.card;
    out({
      type: 'details',
      key,
      note: string(c?.markdown).slice(0, 8000),
      steps: (c?.steps ?? []).map(s => ({text: string(s.step).slice(0, 400), state: string(s.status)})),
      files: [...items.values()].map(f => ({...f, from: f.from ?? ''}))
    });
  }
  function detailsSoon(delay = 700) {
    if (!details || detailsTimer) return;
    detailsTimer = setTimeout(() => {
      detailsTimer = null;
      sendDetails().catch(() => {});
    }, delay);
  }
  async function noteMoves(messages, results, root) {
    for (const m of messages)
      for (const p of Array.isArray(m.content) ? m.content : []) {
        if (!/^(toolcall|tool_use)$/i.test(p?.type) || !results.has(p.id) || results.get(p.id)) continue;
        const a = p.arguments ?? p.input ?? {};
        for (const v of movesIn(a.command ?? a.cmd, string(a.workdir) || root || null)) {
          const info = await stat(v.to).catch(() => null);
          const to = info?.isDirectory() ? join(v.to, basename(v.from)) : v.to;
          const here = await stat(to).catch(() => null), still = await stat(v.from).catch(() => null);
          if (here?.isFile() && !still) moved.set(v.from, to);
        }
      }
  }
  async function readText(path, max = 1 * MiB) {
    const info = await stat(path);
    if (!info.isFile()) throw Error('file');
    const handle = await open(path);
    try {
      const {buffer, bytesRead} = await handle.read(Buffer.alloc(Math.min(info.size, max)), 0, Math.min(info.size, max), 0);
      const data = buffer.subarray(0, bytesRead);
      if (data.subarray(0, 8192).includes(0)) throw Error('binary');
      return {text: data.toString('utf8').replace(/\r\n?/g, '\n'), cut: info.size > max, mtime: info.mtimeMs};
    } finally {
      await handle.close();
    }
  }
  // Markdown pictures from the document's own folder show inline; everything else stays text.
  async function markdownParts(text, path, local) {
    const list = [''], folder = dirname(path);
    let code = false;
    for (const line of text.split('\n')) {
      if (/^\s*(```|~~~)/.test(line)) code = !code;
      const m = !code && local && /^\s*!\[([^\]]*)\]\(<?([^)>\s]+)>?(?:\s+"[^"]*")?\)\s*$/.exec(line);
      if (m && !/^[a-z][\w+.-]*:|^\//i.test(m[2]) && documentKind(m[2]) === 'image') {
        const real = await realpath(join(folder, decodeURI(m[2]))).catch(() => '');
        const info = real.startsWith(await realpath(folder) + sep) && await stat(real).catch(() => null);
        if (info && info.isFile()) {
          list.push({media: {id: 'file:' + real, name: m[1] || basename(real), mime: mimeOf(real), image: true, model: false, w: 0, h: 0, size: info.size}}, '');
          continue;
        }
      }
      list[list.length - 1] += line + '\n';
    }
    return list.filter(p => typeof p !== 'string' || p.trim()).map(p => typeof p === 'string' ? {text: p.trimEnd()} : p);
  }
  function closeDoc() {
    ++docTurn;
    clearInterval(doc?.timer);
    doc = null;
    page?.close();
    app?.close();
  }
  async function openDoc(m) {
    const id = string(m.id), item = known.get(id);
    if (!listed.has(id) && !item) throw Error('unknown');
    closeDoc();
    const turn = docTurn, local = id.startsWith('local:');
    const path = local ? id.slice(6) : await load(id, 24 * MiB);
    if (turn !== docTurn) return;
    const name = item?.name || basename(path), kind = await viewOf(path, name), source = !!m.source || kind === 'text';
    if (turn !== docTurn) return;
    const live = {html: page, app}[kind], mine = doc = {id, path, kind, mtime: 0, live};
    const backend = kind === 'app' ? previewBackend(m.mode, m.backend, !local) : '';
    const send = async () => {
      const head = {type: 'doc', id, name, path: local ? path : '', turn};
      if (live && !source) {
        mine.mtime = (await stat(path)).mtimeMs;
        if (doc !== mine) return;
        out({...head, view: kind, net: !!m.net, backend, acceleratedIssue: kind === 'app' && local ? app.status?.() ?? '' : ''});
        await live.open({path, folder: local ? dirname(path) : null, alone: !local, net: m.net, mode: backend && backend !== 'xvfb' ? 'accelerated' : 'safe', backend, natural: !!m.natural, reads: !!m.reads, id: turn, w: m.w, h: m.h, scale: m.scale});
        return;
      }
      if (kind === 'image' || kind === 'model' || kind === 'none') {
        const size = (await stat(path)).size;
        mine.mtime = (await stat(path)).mtimeMs;
        if (kind === 'model') known.set(id, item ?? {id, name, mime: mimeOf(name), model: true, key: selected});
        out({...head, view: kind, size});
        return;
      }
      const {text, cut, mtime} = await readText(path);
      mine.mtime = mtime;
      const list = kind === 'md' && !source ? await markdownParts(text, path, local) : [];
      if (doc === mine) out({...head, view: source ? 'text' : kind, text, cut, parts: list, html: kind === 'html', app: kind === 'app', md: kind === 'md'});
    };
    await send();
    if (doc !== mine || !local) return;
    let busy = false;
    mine.timer = setInterval(async () => { // Follow edits while the document is open.
      if (busy) return;
      busy = true;
      try {
        const info = await stat(path);
        if (doc === mine && info.mtimeMs !== mine.mtime && Date.now() - info.mtimeMs > 250) {
          mine.mtime = info.mtimeMs;
          if (kind === 'html' && !source) await page.reload();
          else if (kind === 'app' && !source) {
            if (backend === 'xvfb' && app.running()) await send(); // Never re-execute a changed binary with GPU permission automatically.
          }
          else await send();
        }
      } catch {
      } finally {
        busy = false;
      }
    }, 1000);
    mine.timer.unref();
  }
  // The reply being written: text pieces and tool calls, placed by their offset in the text.
  let live = null, finished = '', endedAt = 0, saved = {texts: [], ids: new Set()};
  const settled = new Map(); // A step that has finished never goes back to running.
  function settle(id, state) {
    if (state !== 'running') settled.set(id, state);
    return settled.get(id) ?? state;
  }
  // Replacements can be empty or repeat only the closing part; neither may erase what is on screen.
  function retell(target, text) {
    if (!text.trim() ? target.text.trim() : target.text.length > text.length && target.text.includes(text.trim())) return;
    target.text = text;
  }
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
    t.state = settle(t.id, t.state);
  }
  function liveParts() {
    if (!live) return null;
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
    return {text: live.text.slice(from).trim(), parts: list};
  }
  function showLive() {
    const now = selected && liveParts();
    if (now?.parts.length) out({type: 'stream', key: selected, ...now});
  }
  let selected = '', generation = 0, online = false, writable = false, version = 0;
  let groups = {}, catalog = new Map(), current = null, timer, listTimer, issued = 0;
  const ownRuns = new Map();
  const steers = new Map(); // Run id to chat. Messages sent into a reply being written. Each gets a run id that ends at once, without a reply of its own.
  const error = (op, key, code) => out({type: 'error', op, key, code});
  const call = (method, params, timeoutMs) => client.request(method, params, timeoutMs ? {timeoutMs} : undefined);
  let archive = false; // Whether the list also carries archived conversations
  let hello = {};
  const own = profileHost({call, out, picture: p => client.picture(p), online: () => online, link: () => ({...client.link?.(), hello}), changed: () => online ? cast.people(true).catch(() => {}) : undefined, ...files.private ? {folder: files.private} : {}});
  const cast = rosterHost({mine: own.local, call, out, dir: files.dir ?? join(files.private ?? privateFolder(), 'faces'), picture: p => client.picture(p), admin: (m, p) => client.admin(m, p), origin: () => client.origin?.() ?? ''});
  const usage = usageHost(call, out, () => files.downloads(), cast.names);
  async function list(subscribe = false) {
    const rev = ++version;
    const [data, saved, old] = await Promise.all([
      call(subscribe ? 'sessions.subscribe' : 'sessions.list', {limit: 200, includeDerivedTitles: true}),
      call('sessions.groups.list', {}).catch(() => null),
      archive ? call('sessions.list', {limit: 200, includeDerivedTitles: true, archived: true}).catch(() => null) : null,
      cast.people().catch(() => {})
    ]);
    if (rev !== version || !online) return;
    if (saved) groups = saved;
    const known = new Set(), all = [...(data.list ?? data).sessions, ...old?.sessions ?? []].filter(s => webSession(s) && !known.has(s.key) && known.add(s.key));
    const rows =
        all.map(s => ({
                                                              key: s.key,
                                                              id: string(s.sessionId),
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
                                                              section: sectionOf(s),
                                                              state: s.archived ? 'archived' : s.snoozedUntil > Date.now() ? 'snoozed' : 'active',
                                                              wake: s.snoozedUntil ?? 0,
                                                              icon: string(s.icon).startsWith('<') || string(s.icon).startsWith('data:') ? '' : string(s.icon),
                                                              color: string(s.color),
                                                              child: !!s.parentSessionKey,
                                                              parent: string(s.parentSessionKey),
                                                              category: string(s.category).trim(),
                                                              owner: s.owner?.actor ? `${s.owner.actor.type}:${s.owner.actor.identity?.id ?? s.owner.actor.id}` : '',
                                                              send: string(s.effectiveCommunication?.send) || 'always',
                                                              receive: string(s.effectiveCommunication?.receive) || 'always',
                                                              unread: s.unread === true,
                                                              mark: `${s.lastActivityAt ?? 0}:${s.markedUnreadAt ?? 0}`
                                                            }));
    catalog = new Map(rows.map(x => [x.key, x]));
    for (const s of all)
      if (catalog.has(s.key)) Object.defineProperties(catalog.get(s.key), {marked: {value: s.markedUnreadAt ?? null}});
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
    const root = await rootOf(key);
    // The session row can lag behind both ends of a run: a finished one is over, a fresh one has begun.
    const own = ownRuns.get(key), run = data.inFlightRun;
    const over = finished && (run ? run.runId === finished : (info.activeRunIds ?? [finished]).every(id => id === finished));
    const working = !over && !!(info.hasActiveRun || run) || !!(own && !own.seen && own.run !== finished && Date.now() - own.at < 8000);
    const results = outcomes(data.messages);
    const turn = data.messages.findLastIndex(m => m.role === 'user' && content(m));
    for (const [index, m] of data.messages.entries()) {
      // CLI runtimes import their own copy of a prompt that had files; the original is already here.
      if (m.role === 'user' && m.__openclaw?.importedFrom) {
        const echo = content(m);
        if (echo.startsWith('[media attached') && typed.has(echo.replace(/^(\[media attached[^\n]*\n?)+/, '').trim()))
          continue;
      }
      const list = parts(m, results, working && index > turn), text = content(m);
      if (m.role === 'assistant') list.push(...await localFiles(text, list, root));
      if (!list.length) continue;
      for (const p of list)
        if (p.tool) p.tool.state = settle(p.tool.id, p.tool.state);
      for (const p of list)
        if (p.media?.id) known.set(p.media.id, {...p.media, key});
      messages.push({
        user: m.role === 'user',
        text,
        parts: list,
        id: string(m.__openclaw?.id) || string(m.id) || `${m.role}:${m.timestamp}:${text.length}`
      });
    }
    await noteMoves(data.messages, results, root);
    if (key !== selected || rev !== generation || !online || (!older && seq < current?.last)) return; // Looking up files takes a moment.
    const reset = !!data.windowReset || current?.id !== id;
    detailsSoon(older ? 100 : reset ? 30 : 700);
    if (reset) current = {id, expanded: false};
    if (older && !reset) current.expanded = true;
    if (!current.expanded || older) current.cursor = data.olderCursor || '';
    if (!older) {
      current.last = seq;
      // A message sent during the reply does not start another one: what came before it is saved too.
      const began = run?.startedAt ?? live?.began, first = began ? data.messages.findIndex(m => m.timestamp >= began) : -1;
      const recent = data.messages.slice(first < 0 ? turn + 1 : Math.min(first, turn + 1)).filter(m => m.role === 'assistant');
      saved = {
        texts: recent.map(content).filter(Boolean),
        ids: new Set(recent.flatMap(m => Array.isArray(m.content) ? m.content : []).filter(p => /^(toolcall|tool_use)$/i.test(p?.type)).map(p => p.id))
      };
      if (run && !over) {
        const target = liveRun(run.runId), text = string(run.text);
        target.began = run.startedAt;
        target.text = target.whole ? text.length > target.text.length ? text : target.text : join2(text, target.text);
        target.whole = true;
        for (const e of run.events ?? [])
          if (e.stream === 'tool') noteTool(target, e.data);
      } else if (!working && live) {
        // Right after a run its last words may not be saved yet. Keep showing them until they are.
        const spoken = liveParts().parts.filter(p => p.text).length;
        if (spoken && !saved.texts.length && Date.now() - endedAt < 6000) refresh(600);
        else live = null;
      }
    }
    current.disabled = !!info.sendDisabledReason;
    const active = current.active = working;
    // Accepted, but the agent has not read them yet.
    if (!older || reset)
      for (const p of data.pendingInputs?.items ?? []) {
        const id = string(p.id), text = content(p.message);
        if (text && p.state === 'queued' && active && !messages.some(m => m.id === id)) messages.push({user: true, queued: true, text, parts: [{text}], id});
      }
    if (!active && !older && ownRuns.get(key)?.seen) ownRuns.delete(key);
    if (!older && active) refresh(6000);
    if (own && (info.hasActiveRun || run)) own.seen = true;
    out({
      type: 'history',
      key,
      id,
      older: older && !reset,
      reset,
      more: !!current.cursor,
      messages,
      live: older && !reset ? undefined : liveParts(),
      active,
      started: active ? data.inFlightRun?.startedAt ?? info.startedAt ?? 0 : 0,
      disabled: current.disabled,
      model: model(info),
      canStop: !!ownRuns.get(key)
    });
  }
  async function localFiles(text, list, root) {
    const out = [];
    for (const path of [...documentPaths(text, root), ...programPaths(text, root)]) {
      const item = mentioned.get(path) ?? await entry(path);
      if (!item || !['md', 'html', 'app'].includes(item.view)) continue;
      mentioned.set(path, item);
      if (!list.some(p => p.media?.name === item.name))
        out.push({media: {id: item.id, name: item.name, mime: mimeOf(path), doc: true, app: item.view === 'app', model: false, image: false, w: 0, h: 0, size: item.size}});
    }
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
  const asked = new Map(); // Pending question id -> the conversations that may answer it
  // What the agent asks with ask_user. Every question arrives whole, and an answer names the option chosen.
  function question(q) {
    if (!q?.id || closed.has(q.id) || q.status !== 'pending' || !Array.isArray(q.questions)) return;
    asked.set(q.id, [q.sessionKey, q.requesterSessionKey].filter(Boolean));
    out({
      type: 'question',
      id: q.id,
      session: string(q.sessionKey),
      parent: string(q.requesterSessionKey),
      message: string(q.message),
      expires: q.expiresAtMs ?? 0,
      items: q.questions.map(x => ({
        id: x.questionId,
        header: string(x.header),
        text: string(x.question),
        url: /^https?:\/\//i.test(x.url ?? '') ? x.url : '',
        multi: !!x.multiSelect,
        other: !!x.isOther || !x.options?.length,
        empty: !!x.allowEmpty,
        // Credentials and forms with their own controls belong in the official interface, never in a chat field.
        elsewhere: !!(x.isSecret || x.secretStore || x.resource || (x.options ?? []).some(o => o.preview)),
        options: (x.options ?? []).map(o => ({label: string(o.label), detail: string(o.description), value: string(o.value) || string(o.label)}))
      }))
    });
  }
  async function questions() {
    const pending = (await call('question.list', {})).questions ?? [];
    out({type: 'questions', ids: pending.map(q => q.id)}); // Any other card is out of date.
    pending.forEach(question);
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
    const item = known.get(id) ?? {name: basename(listed.get(id) ?? '')};
    if (id.startsWith('local:')) {
      const path = listed.get(id) ?? id.slice(6);
      if (!(await stat(path)).isFile()) throw Error('file');
      return place(basename(path), target => copyFile(path, target, constants.COPYFILE_EXCL | constants.COPYFILE_FICLONE));
    }
    const data = id.startsWith('inbound:') ? await readFile(await inbound(id)) : await bytes(id, 128 * MiB);
    return place(item.name, target => writeFile(target, data, {flag: 'wx'}));
  }
  // Never replaces a file that is already in Downloads.
  async function place(name, write, folder = files.downloads()) {
    const clean = basename(name.replace(/[\x00-\x1f\\/]/g, '_')).replace(/^\.+/, '') || 'attachment';
    const ext = extname(clean), stem = clean.slice(0, clean.length - ext.length);
    for (let i = 0; i < 100; ++i) {
      const path = join(folder, i ? `${stem} (${i})${ext}` : clean);
      try {
        await write(path);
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
    finished = '';
    for (const type of ['history', 'stream', 'details']) lastOut.delete(type);
    if (settled.size > 5000) settled.clear();
    mentioned = new Map();
    moved = new Map();
    clearTimeout(detailsTimer);
    detailsTimer = null;
    clearTimeout(timer);
    timer = null;
    if (old && old !== key) call('sessions.messages.unsubscribe', {key: old}).catch(() => {});
    await call('sessions.messages.subscribe', {key});
    if (rev === generation) await history();
  }
  const ensureGroup = async name => { // Study and Anki file their chats in groups of OpenClaw that may not exist yet.
    if (!groups.groups?.some(g => g.name === name)) await call('sessions.groups.create', {name}).catch(() => {});
  };
  async function command(m) {
    const key = string(m.key), op = m.op;
    if (op.startsWith('anki-')) {
      await files.anki?.(out).command(m).catch(() => {});
      return;
    }
    if (op.startsWith('course-')) { // Subjects being studied: folders on this computer, so this works offline too.
      await files.course?.(out).command(m);
      return;
    }
    if (op === 'activity') {
      await files.activity?.(out).command(m).catch(() => {});
      return;
    }
    if (op === 'pins') { // What is attached to the open project. The ids are valid at once; the answer says what is still there.
      const paths = (Array.isArray(m.paths) ? m.paths : []).filter(p => typeof p === 'string' && isAbsolute(p)).slice(0, 200);
      for (const path of paths) listed.set('local:' + path, path);
      out({type: 'pins', items: await Promise.all(paths.map(async path => {
        const item = await entry(path).catch(() => null);
        return {path, lost: !item, view: item?.view ?? 'none'};
      }))});
      return;
    }
    if (op === 'attach') { // A file already on this computer is only referenced; anything else gets a copy of its own.
      const id = string(m.id);
      try {
        const local = id.startsWith('local:'), name = basename(local ? listed.get(id) ?? '' : string(known.get(id)?.name));
        if (!local && !known.has(id) || !name) throw Error('unknown');
        let path = listed.get(id);
        if (!local) {
          if (!isAbsolute(string(m.folder))) throw Error('folder');
          const from = await load(id, 256 * MiB);
          await mkdir(string(m.folder), {recursive: true, mode: 0o700});
          path = await place(name, target => copyFile(from, target, constants.COPYFILE_EXCL), string(m.folder));
        }
        const item = await entry(path);
        if (!item) throw Error('missing');
        out({type: 'attached', id, to: string(m.to), path, name, view: item.view});
      } catch {
        out({type: 'attach-failed', id});
      }
      return;
    }
    if (op.startsWith('profile') || op === 'connections') { // The person's own data works without OpenClaw too.
      await own.command(m);
      return;
    }
    if (op.startsWith('usage')) {
      if (online) await usage(m);
      return;
    }
    if (op.startsWith('page-')) {
      const live = doc?.live;
      if (!live) return;
      const work = {'page-ack': live.ack, 'page-input': live.input, 'page-size': live.resize, 'page-pause': m => live.pause(!!m.on), 'page-blur': live.blur}[op];
      await Promise.resolve(work?.(m)).catch(() => {});
      return;
    }
    if (op === 'details') {
      details = !!m.on;
      if (!details) ++detailRequest;
      if (details) await sendDetails().catch(() => {});
      return;
    }
    if (op === 'chat-model-options') {
      if (key === selected && online && current?.id === m.id) await sendModelControls(key);
      else out({type: 'chat-model-error', key, message: 'The conversation is not ready. Try again.'});
      return;
    }
    if (op === 'chat-model-update') {
      if (!writable || !online || key !== selected || !current || current.id !== m.id || current.disabled || modelSaves.has(key)) {
        out({type: 'chat-model-save-error', key, message: 'Model settings are not writable for this conversation right now.'});
        return;
      }
      await updateModelControls(m, key);
      return;
    }
    if (op === 'doc') {
      const id = string(m.id);
      try {
        await openDoc(m);
      } catch (e) {
        out({type: 'doc-error', id, reason: ['binary', 'unknown'].includes(e.message) ? e.message : e.code === 'ENOENT' ? 'missing' : 'failed'});
      }
      return;
    }
    if (op === 'doc-close') {
      closeDoc();
      return;
    }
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
        if (!known.has(id) && !(op === 'save' && listed.has(id))) throw Error('unknown');
        out({type: op === 'media' ? 'media' : 'saved', id, path: await (op === 'media' ? load : save)(id)});
      } catch {
        out({type: 'media-error', id, op});
      }
      return;
    }
    try {
      if (!online) throw Error('offline');
      if (op === 'reply') { // Only from the conversation that shows the question: another one may be waiting too.
        if (!asked.get(m.id)?.includes(key)) throw Error('question');
        const answers = Object.fromEntries(Object.entries(m.answers ?? {}).map(([k, v]) => [k, v.map(String)]));
        try {
          await call('question.resolve', m.cancel ? {id: m.id, cancel: true} : {id: m.id, answers: {answers}});
        } catch (e) {
          out({type: 'question-failed', id: m.id});
          await questions().catch(() => {});
          return;
        }
        closed.add(m.id);
        out({type: 'question-end', id: m.id});
        return;
      }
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
      if (op === 'view') {
        archive = !!m.archived;
        await list();
        return;
      }
      if (op === 'older' && key === selected) {
        await history(true);
        return;
      }
      if (op === 'seen') { // Same acknowledgement as the Control UI. A newer reminder set elsewhere wins.
        const row = writable && catalog.get(key);
        if (row?.unread) await call('sessions.patch', {key, expectedSessionId: row.id, unread: false, expectedMarkedUnreadAt: row.marked}).catch(() => {});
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
      if (op === 'models') { // What a new conversation can start with
        const inventory = await call('models.list', {view: 'configured'}), {models: list} = modelControls({}, inventory);
        const first = inventory.models?.find(r => r.tags?.includes('default'));
        out({type: 'models', first: string(first?.name), items: list.filter(r => r.manual && r.available).map(({id, name, provider}) => ({id, name, provider}))});
        return;
      }
      if (op === 'new') {
        const agent = /^[\w-]+$/.test(string(m.agent)) ? m.agent : cast.main(), key = `agent:${agent}:dashboard:${randomUUID()}`;
        if (string(m.category)) await ensureGroup(m.category);
        // A group may have a folder of its own for new conversations.
        const wanted = string(m.category) ? (await call('sessions.groups.defaults', {}).catch(() => null))?.defaults?.find(d => d.name === m.category) : null;
        const params = {
          key,
          agentId: agent,
          idempotencyKey: randomUUID(),
          ...string(m.category) ? {category: m.category} : {},
          ...string(m.title) ? {displayName: m.title} : {},
          ...string(m.model) ? {model: m.model} : {},
          ...wanted?.cwd ? {cwd: wanted.cwd} : {},
          ...wanted?.worktree ? {worktree: true} : {}
        };
        // Folders outside the agent's own workspace need administrator access; the person chose this one for the group.
        const created = await call('sessions.create', params).catch(e => wanted?.cwd && /operator\.admin/.test(e.message) ? client.admin('sessions.create', params) : Promise.reject(e));
        const actual = created.key ?? created.sessionKey ?? key;
        await list();
        if (!catalog.has(actual)) throw Error('new');
        out({type: 'created', key: actual});
        return;
      }
      if (op === 'session' && catalog.has(key)) {
        try {
          const done = await cast.session(catalog.get(key), m);
          await list();
          if (done?.clip) out({type: 'clip', text: done.clip});
          if (done?.open && catalog.has(done.open)) out({type: 'created', key: done.open});
          out({type: 'menu-done', action: m.action, key, value: m.value ?? null});
        } catch (e) {
          out({type: 'menu-failed', action: m.action, text: string(e.message).slice(0, 180)});
          await list();
        }
        return;
      }
      if (op === 'group') {
        try {
          const done = await cast.group(m, [...catalog.values()]);
          await list();
          out({type: 'menu-done', action: 'group-' + m.action, key: string(m.move), value: m.value ?? null, keys: done?.archived ?? [], failed: done?.failed ?? 0});
        } catch (e) {
          out({type: 'menu-failed', action: 'group-' + m.action, text: string(e.message).slice(0, 180)});
        }
        return;
      }
      if (op === 'group-defaults') {
        const d = (await call('sessions.groups.defaults', {})).defaults?.find(d => d.name === m.name) ?? {};
        out({type: 'group-defaults', name: m.name, cwd: string(d.cwd), worktree: !!d.worktree});
        return;
      }
      if (op === 'agent-create') {
        try {
          const id = await cast.create(m);
          await list();
          out({type: 'agent-created', id});
        } catch (e) {
          out({type: 'menu-failed', action: 'agent-create', text: string(e.message).slice(0, 180)});
        }
        return;
      }
      if (op === 'place' || op === 'absorb') { // Groups inside a project exist only in the app: in OpenClaw their chats share one group.
        const into = string(m.category).trim(), from = op === 'absorb' ? string(m.name).trim() : '';
        const held = async () => [...new Set((await Promise.all([false, true].map(archived => call('sessions.list', {limit: 1000, archived})))).flatMap(l => {
          if (l.hasMore) throw Error('more');
          return l.sessions.filter(s => s.category === from);
        }).map(s => s.key))];
        try {
          if (from === into || op === 'absorb' && !from) throw Error('same');
          if (into) await ensureGroup(into);
          const keys = op === 'absorb' ? await held() : (Array.isArray(m.keys) ? m.keys : []).filter(k => typeof k === 'string').slice(0, 1000);
          let failed = 0;
          for (const key of keys) await call('sessions.patch', {key, category: into || null}).catch(() => ++failed);
          // The emptied group goes only when nothing at all is left in it.
          if (op === 'absorb') {
            if (failed || (await held()).length) throw Error('left');
            if (groups.groups?.some(g => g.name === from)) await call('sessions.groups.delete', {name: from});
            await list();
            out({type: 'absorbed', name: from, keys});
          } else await list();
        } catch {
          if (op === 'absorb') out({type: 'absorb-failed', name: from});
          await list();
        }
        return;
      }
      if (op === 'move' && catalog.has(key)) {
        const row = catalog.get(key);
        if (string(m.category)) await ensureGroup(m.category);
        // Matches the Control UI: choosing a group takes the chat out of Pinned.
        await call('sessions.patch', {
          key,
          category: string(m.category) || null,
          ...row.section === 'pinned' ? {pinned: false} : {}
        });
        await list();
        return;
      }
      if (op === 'send' && modelSaves.has(key)) {
        try { await modelSaves.get(key); } catch { throw Error('model-settings'); }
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
        const request = randomUUID(), during = current.active || ownRuns.has(key);
        const result = await call('chat.send', {
          sessionKey: key,
          sessionId: current.id,
          expectedSessionId: current.id,
          message: m.text,
          deliver: false,
          queueMode: 'steer', // Joins the reply being written, as in the Control UI. Starts one when there is none.
          ...attachments.length ? {attachments} : {},
          idempotencyKey: request
        });
        const run = string(result.runId);
        // The first reply may have ended while this was on its way. Then it is a normal message.
        const steered = during && (current?.active || ownRuns.has(key));
        if (run && steered) steers.set(run, key);
        else if (run) ownRuns.set(key, {run, seen: false, at: Date.now()});
        out({type: 'accepted', key, canStop: ownRuns.has(key), steered});
        refresh();
        roster();
        return;
      }
      if (op === 'stop' && ownRuns.has(key)) {
        // Without a run id, OpenClaw drops the messages still waiting first, so none of them starts a new reply.
        const waiting = [...steers.values()].includes(key);
        await call('chat.abort', {sessionKey: key, ...waiting ? {} : {runId: ownRuns.get(key).run}});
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
      hello = {server: h.server, auth: {scopes: h.auth?.scopes}}; // Nothing secret from the greeting is kept.
      writable = h.auth?.scopes?.includes('operator.write') ?? false;
      approver = h.auth?.scopes?.includes('operator.approvals') ?? false;
      talker = h.auth?.scopes?.includes('operator.talk') ?? false;
      const cap = h.policy?.attachments;
      const total = Math.floor(((h.policy?.maxPayload ?? 25 * MiB) - 256 * 1024) * 3 / 4);
      limits = {image: cap?.maxImageBytes ?? limits.image, file: cap?.maxBytes ?? limits.file, total};
      approvals().catch(() => {});
      questions().catch(() => {});
      try {
        await list(true);
        own.flush().catch(() => {});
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
      if (event === 'question.requested') return question(p);
      if (event === 'question.resolved') {
        if (p.id) {
          closed.add(p.id);
          out({type: 'question-end', id: p.id});
        }
        return;
      }
      if (event === 'progressCard.changed') {
        if ((p.sessionKey ?? p.key ?? p.card?.sessionKey ?? selected) === selected) detailsSoon(120);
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
      if (steers.has(p.runId)) {
        if (event === 'chat' && ['final', 'aborted', 'error'].includes(p.state) && !p.message) {
          steers.delete(p.runId);
          if (key === selected) refresh();
          return;
        }
        if (event === 'chat' || event === 'agent') { // It got a reply of its own after all.
          steers.delete(p.runId);
          if (!ownRuns.has(key)) ownRuns.set(key, {run: p.runId, seen: true, at: Date.now()});
        }
      }
      if (event === 'chat' && ['final', 'aborted', 'error'].includes(p.state)) {
        if (ownRuns.get(key)?.run === p.runId) ownRuns.delete(key);
        if (key === selected) {
          finished = string(p.runId);
          endedAt = Date.now();
          if (current) current.active = false;
        }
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
          retell(target, typeof full === 'string' ? full : full.filter(v => v?.type === 'text' && !v.isReasoning).map(v => string(v.text)).join('\n'));
          target.whole = true;
        } else if (p.replace) {
          retell(target, string(p.deltaText));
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
// `connect` lets tests run the whole helper against a simulated Gateway.
export async function main(connect = localClient) {
  const out = x => process.stdout.write(JSON.stringify(x) + '\n');
  const lines = createInterface({input: process.stdin, crlfDelay: Infinity});
  let client;
  const dir = mkdtempSync(join(process.env.XDG_RUNTIME_DIR || tmpdir(), 'clanker-center-'));
  let web, desk, study, course, activity;
  process.on('exit', () => {
    web?.close();
    desk?.close();
    study?.close();
    course?.close();
    rmSync(dir, {recursive: true, force: true, maxRetries: 12, retryDelay: 40});
  });
  for (const signal of ['SIGTERM', 'SIGINT', 'SIGHUP']) process.on(signal, () => process.exit(0));
  const files = {
    dir,
    page: out => web = pageHost(dir, out),
    app: out => desk = appHost(dir, out),
    anki: out => study ??= ankiHost(dir, out),
    course: out => course ??= courseHost(out),
    activity: out => activity ??= activityHost(out, () => files.course(out).record(), files.course(out).root),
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
  const api = bridge({request: (...args) => client.request(...args), picture: p => client.picture(p), admin: (m, p) => client.admin(m, p), origin: () => client.origin, link: () => client.link()}, out, files);
  client = await connect(api.callbacks);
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
