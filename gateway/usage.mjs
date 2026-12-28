// Everything the Usage page of the Control UI reports, from the same Gateway methods and with the same formulas.
import {writeFile} from 'node:fs/promises';
import {join} from 'node:path';

const text = v => typeof v === 'string' ? v : '', num = v => Number.isFinite(v) ? v : 0, list = v => Array.isArray(v) ? v : [];
const pad = n => String(n).padStart(2, '0');
export function day(date, utc = false) {
  return utc ? date.toISOString().slice(0, 10) : `${date.getFullYear()}-${pad(date.getMonth() + 1)}-${pad(date.getDate())}`;
}
const spans = {today: 1, '7d': 7, '30d': 30, '90d': 90, '1y': 365};
export function usageParams(m, now = new Date()) {
  const utc = !!m.utc, p = {agentScope: 'all', groupBy: m.family ? 'family' : 'instance'};
  if (utc) p.mode = 'utc';
  else Object.assign(p, {mode: 'specific', timeZone: Intl.DateTimeFormat().resolvedOptions().timeZone});
  if (spans[m.range]) {
    const from = new Date(now);
    utc ? from.setUTCDate(from.getUTCDate() - spans[m.range] + 1) : from.setDate(from.getDate() - spans[m.range] + 1);
    Object.assign(p, {startDate: day(from, utc), endDate: day(now, utc)});
  } else
    p.range = 'all';
  const days = list(m.days).filter(d => /^\d{4}-\d{2}-\d{2}$/.test(d));
  if (days.length) p.selectedDays = days;
  if (text(m.query).trim()) p.query = m.query.trim();
  if (text(m.creator)) p.creatorKey = m.creator;
  return p;
}
const totals = t => ({
  tokens: num(t?.totalTokens), cost: num(t?.totalCost), input: num(t?.input), output: num(t?.output), read: num(t?.cacheRead), write: num(t?.cacheWrite),
  inputCost: num(t?.inputCost), outputCost: num(t?.outputCost), readCost: num(t?.cacheReadCost), writeCost: num(t?.cacheWriteCost), unpriced: num(t?.missingCostEntries)
});
const add = (a, b) => (Object.keys(b).forEach(k => a[k] = num(a[k]) + b[k]), a);
// The runtime that serves Claude plans books its work as claude-cli; people know it as Anthropic.
const vendor = p => p === 'claude-cli' ? 'anthropic' : p === 'codex-cli' || p === 'openai-codex' ? 'openai' : text(p);
const names = {anthropic: 'Anthropic', openai: 'OpenAI', openclaw: 'OpenClaw', google: 'Google', 'llama-cpp': 'llama.cpp', ollama: 'Ollama'};
// Who started a session: a person, an agent or something nobody recorded. `face` names the portrait the window has.
const actor = (c, {agents, me}) => {
  const a = c.actor, id = a?.identity?.id ?? a?.id;
  if (!a || c.key?.includes('"unknown"')) return {name: 'Not recorded', face: '', kind: 'Older sessions'};
  if (a.type === 'agent') return {name: agents.find(x => x.id === id)?.name ?? (text(a.label) || text(id)), face: 'agent:' + id, kind: 'Agent'};
  if (a.type === 'human') return id === me.id || !me.id && id === 'gateway-owner' ? {name: me.name || 'You', face: 'me', kind: ''} : {name: text(a.label) || text(id), face: '', kind: 'Person'};
  return {name: text(a.label) || 'System', face: '', kind: 'System'};
};
const merge = (rows, key) => {
  const found = new Map();
  for (const r of rows) {
    const k = key(r), old = found.get(k);
    if (old) old.count += num(r.count), add(old, totals(r.totals));
    else found.set(k, {id: k, count: num(r.count), ...totals(r.totals)});
  }
  return [...found.values()].filter(r => r.tokens || r.cost).sort((a, b) => b.cost - a.cost || b.tokens - a.tokens);
};
export function usageReport(r, catalog = [], providers = null, cast = {agents: [], me: {}}) {
  const a = r.aggregates ?? {}, o = r.overview ?? {}, sum = totals(r.totals), msgs = a.messages ?? {}, lat = a.latency ?? {}, prompt = sum.input + sum.read + sum.write;
  const label = new Map(catalog.map(m => [m.id, text(m.name) || m.id]));
  const models = merge(list(a.byModel), m => vendor(m.provider) + '/' + (text(m.model) || 'unknown')).map(m => {
    const cut = m.id.indexOf('/'), id = m.id.slice(cut + 1);
    return {...m, name: label.get(id) ?? id, provider: names[m.id.slice(0, cut)] ?? m.id.slice(0, cut), query: 'model:' + id};
  });
  const used = new Set(models.map(m => m.id));
  const byDay = new Map(list(a.costDaily).map(d => [d.date, totals(d)])), perProvider = new Map();
  for (const m of list(a.modelDaily)) {
    const d = perProvider.get(m.date) ?? {}, v = names[vendor(m.provider)] ?? vendor(m.provider);
    d[v] ??= {tokens: 0, cost: 0};
    d[v].tokens += num(m.tokens), d[v].cost += num(m.cost);
    perProvider.set(m.date, d);
  }
  const start = text(r.startDate), end = text(r.endDate), daily = [], extra = new Map(list(a.daily).map(d => [d.date, d]));
  const first = [...byDay.keys()].sort()[0] ?? end;
  // Every day of the range has a column, also the quiet ones; "All" starts at the first use.
  for (let t = Date.parse((start < first && Date.parse(first) - Date.parse(start) > 400 * 864e5 ? first : start) + 'T12:00:00Z'); t <= Date.parse(end + 'T12:00:00Z') && daily.length < 1500; t += 864e5) {
    const date = new Date(t).toISOString().slice(0, 10), x = extra.get(date);
    daily.push({date, ...byDay.get(date) ?? totals(), messages: num(x?.messages), calls: num(x?.toolCalls), errors: num(x?.errors), by: perProvider.get(date) ?? {}});
  }
  const rate = (e, n) => n ? e / n : 0;
  return {
    type: 'usage', start, end, updated: num(r.updatedAt), partial: !!r.cacheStatus && r.cacheStatus.status !== 'fresh', total: sum, daily, models,
    idle: catalog.filter(m => m.available !== false && !used.has(vendor(m.provider) + '/' + m.id)).map(m => text(m.name) || m.id),
    sessions: num(o.total ?? a.sessionCount), messages: num(msgs.total), user: num(msgs.user), assistant: num(msgs.assistant), errors: num(msgs.errors), results: num(msgs.toolResults),
    calls: num(a.tools?.totalCalls), tools: num(a.tools?.uniqueTools), perMessage: msgs.total ? Math.round(sum.tokens / msgs.total) : 0,
    perMinute: lat.timedMs ? num(lat.timedTokens) / (lat.timedMs / 6e4) : 0, costPerMinute: lat.timedMs ? num(lat.timedCost) / (lat.timedMs / 6e4) : 0,
    hit: prompt ? sum.read / prompt : 0, prompt, errorRate: rate(num(msgs.errors), num(msgs.total)), average: o.durationCount ? o.durationMs / o.durationCount : 0,
    hours: Array.from({length: 24}, (_, i) => num(o.hourTokens?.[i])), weekdays: Array.from({length: 7}, (_, i) => num(o.weekdayTokens?.[i])),
    lists: {
      providers: merge(list(a.byProvider), p => vendor(p.provider)).map(p => ({name: names[p.id] ?? p.id, tokens: p.tokens, cost: p.cost, count: p.count, query: 'provider:' + (p.id === 'anthropic' ? 'claude-cli' : p.id)})),
      tools: list(a.tools?.tools).slice(0, 8).map(t => ({name: t.name, count: t.count, query: 'tool:' + t.name})),
      agents: list(a.byAgent).map(x => ({name: cast.agents.find(y => y.id === x.agentId)?.name ?? x.agentId, face: 'agent:' + x.agentId, ...totals(x.totals), query: 'agent:' + x.agentId})).filter(x => x.tokens),
      channels: list(a.byChannel).map(x => ({name: x.channel, ...totals(x.totals), query: 'channel:' + x.channel})).filter(x => x.tokens),
      errorDays: list(a.daily).filter(d => d.errors).map(d => ({name: d.date, count: d.errors, rate: rate(d.errors, d.messages)})).sort((x, y) => y.rate - x.rate).slice(0, 5),
      errorHours: Array.from({length: 24}, (_, h) => ({name: pad(h) + ':00', count: num(o.hourlyErrors?.[h]), rate: rate(num(o.hourlyErrors?.[h]), num(o.hourlyMessages?.[h]))})).filter(h => h.count).sort((x, y) => y.rate - x.rate).slice(0, 5),
      creators: list(a.byCreator).map(c => ({...actor(c, cast), id: text(c.key), ...totals(c.totals), count: num(c.sessionCount)})).filter(x => x.count || x.tokens).sort((x, y) => !x.id.includes('"unknown"') && y.id.includes('"unknown"') ? -1 : x.id.includes('"unknown"') && !y.id.includes('"unknown"') ? 1 : y.tokens - x.tokens).slice(0, 8)
    },
    rows: list(r.sessions).map(s => {
      const u = s.usage ?? {}, main = list(u.modelUsage).toSorted((x, y) => num(y.totals?.totalTokens) - num(x.totals?.totalTokens))[0];
      const model = text(s.model) || text(main?.model);
      return {
        key: s.key, id: text(s.sessionId), agent: text(s.agentId), agentName: cast.agents.find(y => y.id === s.agentId)?.name ?? text(s.agentId), title: text(s.label) || s.key, model: label.get(model) ?? model, provider: names[vendor(s.modelProvider || main?.provider)] ?? vendor(s.modelProvider || main?.provider), channel: text(s.channel),
        tokens: num(u.totalTokens), cost: num(u.totalCost), messages: num(u.messageCounts?.total), errors: num(u.messageCounts?.errors), calls: num(u.toolUsage?.totalCalls), duration: num(u.durationMs),
        updated: num(u.lastActivity) || num(s.updatedAt), known: !!s.usage
      };
    }),
    offset: num(o.offset), limit: num(o.limit) || 50, matching: num(o.tableSessionCount ?? o.total), plans: providers
  };
}
export function plans(status) {
  return list(status?.providers).map(p => ({
    id: text(p.provider), name: text(p.displayName) || text(p.provider), plan: text(p.plan), error: text(p.error), summary: text(p.summary),
    windows: list(p.windows).map(w => ({label: text(w.label), group: text(w.groupLabel), left: Math.round(100 - Math.max(0, Math.min(100, num(w.usedPercent)))), reset: num(w.resetAt)})),
    billing: list(p.billing).map(b => ({kind: text(b.type), amount: num(b.amount ?? b.used), limit: num(b.limit), unit: text(b.unit)}))
  }));
}
// One conversation: how it grew, what it is made of and what every message carries along.
export function sessionReport(row, series, catalog = []) {
  const u = row?.usage ?? {}, w = row?.contextWeight, points = list(series?.points).filter(p => p.totalTokens > 0), size = list => list.reduce((n, x) => n + num(x.chars ?? x.blockChars ?? x.schemaChars), 0);
  const step = Math.max(1, Math.ceil(points.length / 400));
  return {
    type: 'usage-session', key: row?.key, total: totals(u), messages: u.messageCounts ?? {}, duration: num(u.durationMs), first: num(u.firstActivity), last: num(u.lastActivity), calls: num(u.toolUsage?.totalCalls), kinds: num(u.toolUsage?.uniqueTools),
    tools: list(u.toolUsage?.tools).slice(0, 6).map(t => ({name: t.name, count: t.count})),
    models: merge(list(u.modelUsage), m => text(m.model) || 'unknown').slice(0, 6).map(m => ({name: catalog.find(c => c.id === m.id)?.name ?? m.id, tokens: m.tokens, cost: m.cost, count: m.count})),
    replies: points.length,
    // Long conversations are drawn in groups of replies; the sums stay exact.
    points: Array.from({length: Math.ceil(points.length / step)}, (_, i) => points.slice(i * step, i * step + step).reduce((s, p) => ({at: p.timestamp, tokens: s.tokens + num(p.totalTokens), cost: s.cost + num(p.cost), output: s.output + num(p.output), input: s.input + num(p.input), read: s.read + num(p.cacheRead), write: s.write + num(p.cacheWrite)}), {tokens: 0, cost: 0, output: 0, input: 0, read: 0, write: 0})),
    context: w ? {
      system: num(w.systemPrompt?.nonProjectContextChars) - num(w.skills?.promptChars), skills: num(w.skills?.promptChars), tools: num(w.tools?.listChars) + num(w.tools?.schemaChars), files: list(w.injectedWorkspaceFiles).reduce((n, f) => n + num(f.injectedChars), 0),
      top: [...list(w.tools?.entries).map(t => ({name: t.name, kind: 'tool', chars: num(t.schemaChars) + num(t.summaryChars)})), ...list(w.skills?.entries).map(k => ({name: k.name, kind: 'skill', chars: num(k.blockChars)})), ...list(w.injectedWorkspaceFiles).map(f => ({name: f.name, kind: 'file', chars: num(f.injectedChars)}))].sort((a, b) => b.chars - a.chars).slice(0, 8)
    } : null
  };
}
const cell = v => {
  if (v === undefined || v === null) return '';
  let s = String(v);
  if (typeof v === 'string' && /^\s*[=+\-@]/.test(s)) s = "'" + s; // Never a formula in a spreadsheet
  return /[",\r\n]/.test(s) ? `"${s.replaceAll('"', '""')}"` : s;
};
const sheet = rows => rows.map(r => r.map(cell).join(',')).join('\r\n') + '\r\n';
export function exportSessions(sessions) {
  const c = {key: s => s.key, label: s => s.label, agentId: s => s.agentId, channel: s => s.channel, provider: s => s.modelProvider ?? s.providerOverride, model: s => s.model ?? s.modelOverride, updatedAt: s => s.updatedAt && new Date(s.updatedAt).toISOString(), durationMs: s => s.usage?.durationMs, messages: s => s.usage?.messageCounts?.total, errors: s => s.usage?.messageCounts?.errors, toolCalls: s => s.usage?.messageCounts?.toolCalls, inputTokens: s => s.usage?.input, outputTokens: s => s.usage?.output, cacheReadTokens: s => s.usage?.cacheRead, cacheWriteTokens: s => s.usage?.cacheWrite, totalTokens: s => s.usage?.totalTokens, totalCost: s => s.usage?.totalCost};
  return sheet([Object.keys(c), ...sessions.map(s => Object.values(c).map(f => f(s)))]);
}
export function exportDaily(days) {
  return sheet([['date', 'inputTokens', 'outputTokens', 'cacheReadTokens', 'cacheWriteTokens', 'totalTokens', 'totalCost'], ...days.map(d => [d.date, d.input, d.output, d.cacheRead, d.cacheWrite, d.totalTokens, d.totalCost])]);
}
export function usageHost(call, out, folder, cast = () => ({agents: [], me: {}})) {
  let turn = 0, catalog = null, status = null, asked = 0, last = null;
  async function report(m) {
    const mine = ++turn, p = usageParams(m), sort = ['recent', 'tokens', 'cost', 'messages', 'errors'].includes(m.sort) ? m.sort : 'cost';
    try {
      catalog ??= (await call('models.list', {}).catch(() => null))?.models ?? null;
      const fresh = Date.now() - asked > 60000 || m.force;
      const [r, s] = await Promise.all([
        call('sessions.usage', {...p, projection: 'overview', sort, sortDirection: m.ascending ? 'asc' : 'desc', offset: num(m.offset), limit: 50}, 60000),
        fresh ? call('usage.status', {}, 30000).catch(() => null) : status
      ]);
      if (fresh && s) asked = Date.now();
      status = s ?? status;
      if (mine !== turn) return;
      last = {p, r};
      out({...usageReport(r, catalog ?? [], plans(status), cast()), missing: !status});
    } catch (e) {
      if (mine === turn) out({type: 'usage-error', text: String(e.message ?? e).slice(0, 200)});
    }
  }
  async function session(m) {
    const p = usageParams(m), scope = {key: m.key, ...m.agent ? {agentId: m.agent} : {}};
    delete p.agentScope, delete p.query, delete p.creatorKey;
    try {
      const {selectedDays, groupBy, ...range} = p;
      const [r, series] = await Promise.all([
        call('sessions.usage', {...p, ...scope, includeContextWeight: true}, 60000),
        call('sessions.usage.timeseries', {key: m.key}, 60000).catch(() => null)
      ]);
      const row = r.sessions?.[0];
      out(row ? sessionReport(row, series, catalog ?? []) : {type: 'usage-session', key: m.key, missing: true});
    } catch {
      out({type: 'usage-session', key: m.key, missing: true});
    }
  }
  async function save(m) {
    try {
      if (!last || last.r.cacheStatus && last.r.cacheStatus.status !== 'fresh') throw Error('Usage is still being summarized. Refresh and export again.');
      let sessions = [];
      for (let offset = 0, all = 1; offset < all && offset < 5000; offset += 200) {
        const r = await call('sessions.usage', {...last.p, projection: 'overview', limit: 200, offset}, 60000);
        sessions.push(...r.sessions);
        all = num(r.overview?.tableSessionCount ?? r.sessions.length);
      }
      const {sessions: _, ...rest} = last.r;
      const kinds = {sessions: ['sessions.csv', () => exportSessions(sessions)], daily: ['daily.csv', () => exportDaily(list(last.r.aggregates?.costDaily))], json: ['usage.json', () => JSON.stringify({...rest, sessions}, null, 2)]};
      const [name, body] = kinds[m.kind], base = `openclaw-${last.r.startDate}-${last.r.endDate}-${name}`;
      for (let n = 1;; ++n) {
        const path = join(folder(), n > 1 ? base.replace(/(\.\w+)$/, ` (${n})$1`) : base);
        try {
          await writeFile(path, body(), {flag: 'wx'});
          return out({type: 'usage-saved', path});
        } catch (e) {
          if (e.code !== 'EEXIST' || n > 99) throw e;
        }
      }
    } catch (e) {
      out({type: 'usage-saved', path: '', text: String(e.message).slice(0, 160)});
    }
  }
  return m => m.op === 'usage' ? report(m) : m.op === 'usage-session' ? session(m) : m.op === 'usage-export' ? save(m) : undefined;
}
