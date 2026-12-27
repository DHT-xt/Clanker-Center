// A private stdio adapter, not a server. Authentication and the WebSocket stay in OpenClaw's SDK.
import {randomUUID} from 'node:crypto';
import {createRequire} from 'node:module';
import {homedir} from 'node:os';
import {join} from 'node:path';
import {createInterface} from 'node:readline';
import {pathToFileURL} from 'node:url';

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
  return new GatewayClient({
    url: `ws://${host}`,
    origin: `http://${host}`,
    token: auth.token,
    password: auth.password,
    clientName: 'gateway-client',
    clientDisplayName: 'Clanker Center',
    mode: 'webchat',
    role: 'operator',
    sharedStateMode: 'read-only',
    scopes: ['operator.read', 'operator.write'],
    caps: ['session-scoped-events'],
    requestTimeoutMs: 25000,
    ...callbacks
  });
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
export function bridge(client, out) {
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
    out({type: 'list', rows, sections: sections(rows, groups), writable});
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
    for (const m of data.messages) {
      const text = content(m);
      if (!text) continue;
      messages.push({
        user: m.role === 'user',
        text,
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
    try {
      if (!online) throw Error('offline');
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
        const created = await call('sessions.create', {key, agentId: 'main', idempotencyKey: randomUUID()});
        const actual = created.key ?? created.sessionKey ?? key;
        await list();
        if (!catalog.has(actual)) throw Error('new');
        out({type: 'created', key: actual});
        return;
      }
      if (!current || selected !== key || m.id !== current.id || !catalog.has(key) ||
          catalog.get(key).disabled || current.disabled)
        throw Error('changed');
      if (op === 'send' && typeof m.text === 'string' && m.text.trim() &&
          Buffer.byteLength(m.text) <= 32768) {
        const request = randomUUID();
        const result = await call('chat.send', {
          sessionKey: key,
          sessionId: current.id,
          expectedSessionId: current.id,
          message: m.text,
          deliver: false,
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
  lines.once('close', () => {
    client?.stop();
    process.exit(0);
  });
  process.stdout.on('error', () => process.exit(0));
  const api = bridge({request: (...args) => client.request(...args)}, out);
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
