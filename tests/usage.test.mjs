// Usage: the report, its formulas and exports against a simulated Gateway. Leaves build/usage-fixture.json for tests/usage_ui.cpp.
import assert from 'node:assert/strict';
import {mkdirSync, mkdtempSync, readFileSync, rmSync, writeFileSync} from 'node:fs';
import {tmpdir} from 'node:os';
import {join} from 'node:path';

import {modelControls} from '../gateway/chat-models.mjs';
import {plans, usageHost, usageParams} from '../gateway/usage.mjs';

const now = new Date(2026, 11, 28, 15);
assert.deepEqual([usageParams({range: '7d'}, now).startDate, usageParams({range: '7d'}, now).endDate, usageParams({range: 'today'}, now).startDate], ['2026-12-22', '2026-12-28', '2026-12-28']);
assert.equal(usageParams({range: 'all'}).range, 'all');
assert.deepEqual(usageParams({range: '7d', days: ['2026-12-27', 'x'], query: ' model:a '}, now).selectedDays, ['2026-12-27']);
// Speed: GPT models offer it as a service tier, Claude models as a flag, and "no" stays no.
const offers = row => modelControls({session: {sessionId: 's', modelProvider: 'p', model: 'm'}}, {models: [{provider: 'p', id: 'm', thinkingDefault: 'medium', ...row}]});
assert.deepEqual([{serviceTiers: ['priority']}, {supportsFastMode: true}, {supportsFastMode: false}, {}].map(r => offers(r).speed), [true, true, false, false]);
assert.equal(offers({}).thinkingDefault, 'medium');

const T = (input, output, cacheRead, cacheWrite, rate = 1) => ({input, output, cacheRead, cacheWrite, totalTokens: input + output + cacheRead + cacheWrite, inputCost: input * 4e-6 * rate, outputCost: output * 2e-5 * rate, cacheReadCost: cacheRead * 2e-7 * rate, cacheWriteCost: cacheWrite * 8e-6 * rate, totalCost: (input * 4e-6 + output * 2e-5 + cacheRead * 2e-7 + cacheWrite * 8e-6) * rate, missingCostEntries: 0});
const sum = list => list.reduce((a, t) => (Object.keys(t).forEach(k => a[k] = (a[k] ?? 0) + t[k]), a), {});
const kinds = [['claude-cli', 'claude-opus-5-6', 1], ['openai', 'gpt-6.3-astra', .8], ['anthropic', 'claude-opus-5-5', .9], ['openai', 'gpt-6.2-sol', .4]];
const days = Array.from({length: 30}, (_, i) => new Date(Date.UTC(2026, 10, 29 + i, 12)).toISOString().slice(0, 10)), cells = [];
days.forEach((date, i) => kinds.forEach(([provider, model, share], k) => {
  const w = i % 7 === 3 ? 0 : (1 + Math.sin(i * 1.3 + k)) * share * (1 + i / 14);
  if (w > .15) cells.push({date, provider, model, count: Math.round(w * 9), t: T(Math.round(w * 6e4), Math.round(w * 4e4), Math.round(w * 6e6), Math.round(w * 2e5))});
}));
const group = key => Object.entries(Object.groupBy(cells, key)).map(([k, v]) => [k, v, sum(v.map(c => c.t)), v.reduce((n, c) => n + c.count, 0)]);
const total = sum(cells.map(c => c.t)), titles = ['Clanker Center', 'Glass and light', 'Project notes', 'C++ study plan', 'Vulkan', 'Library', 'Wave report', 'Anki study'];
const session = (i, n = titles.length) => ({key: 'agent:main:dashboard:' + i, sessionId: 's' + i, label: titles[i % 8] + (i > 7 ? ' ' + i : ''), agentId: 'main', modelProvider: kinds[i % 4][0], model: kinds[i % 4][1], updatedAt: now - i * 5e6,
  usage: {...sum(cells.slice(0, Math.max(1, 40 - i * 5)).map(c => c.t)), firstActivity: now - 9e7, lastActivity: now - i * 5e6, durationMs: 9e7 - i * 5e6, messageCounts: {total: 90 - i, user: 12, assistant: 78 - i, toolCalls: 40, toolResults: 38, errors: i % 3}, toolUsage: {totalCalls: 40, uniqueTools: 3, tools: [{name: 'exec', count: 25}, {name: 'read', count: 10}, {name: 'web_fetch', count: 5}]}, modelUsage: [{provider: kinds[i % 4][0], model: kinds[i % 4][1], count: 78, totals: cells[i].t}]}});
const calls = [];
let broken = false;
const report = p => {
  const shown = p.selectedDays ? cells.filter(c => p.selectedDays.includes(c.date)) : cells;
  return {startDate: days[0], endDate: days.at(-1), updatedAt: +now, cacheStatus: {status: broken ? 'refreshing' : 'fresh'}, totals: sum(shown.map(c => c.t)), sessions: Array.from({length: Math.min(p.limit ?? 50, 60 - (p.offset ?? 0))}, (_, i) => session(i + (p.offset ?? 0))),
    aggregates: {sessionCount: 60, messages: {total: 2310, user: 410, assistant: 1900, toolCalls: 2208, toolResults: 2100, errors: 42}, tools: {totalCalls: 2208, uniqueTools: 14, tools: [{name: 'exec', count: 849}, {name: 'web_fetch', count: 454}, {name: 'progress_card', count: 259}]},
      byModel: kinds.map(([provider, model]) => ({provider, model, count: 100, totals: sum(cells.filter(c => c.model === model).map(c => c.t))})), byProvider: group(c => c.provider).map(([provider, , totals, count]) => ({provider, totals, count})),
      byAgent: [{agentId: 'main', totals: total}], byChannel: [], byCreator: [{key: '["profile","gateway-owner"]', actor: {type: 'human', id: 'gateway-owner'}, totals: total, sessionCount: 52}],
      costDaily: group(c => c.date).map(([date, , t]) => ({date, ...t})), modelDaily: cells.map(c => ({date: c.date, provider: c.provider, model: c.model, tokens: c.t.totalTokens, cost: c.t.totalCost, count: c.count})),
      daily: days.map((date, i) => ({date, messages: 77, toolCalls: 60, errors: i % 9 === 4 ? 6 : 0})), latency: {timedMs: 3.6e6, timedTokens: 1.2e6, timedCost: 9}},
    overview: {total: 60, tableSessionCount: 60, offset: p.offset ?? 0, limit: p.limit ?? 50, hourTokens: Array.from({length: 24}, (_, h) => h > 2 && h < 9 ? 0 : 1e6 * (3 + Math.sin(h))), weekdayTokens: [9e6, 8e6, 5e6, 7e6, 3e6, 2e6, 6e6], hourlyMessages: Array(24).fill(96), hourlyErrors: Array.from({length: 24}, (_, h) => h === 21 ? 9 : h === 4 ? 6 : 0), durationMs: 6e8, durationCount: 60}};
};
const quota = {providers: [{provider: 'anthropic', displayName: 'Anthropic', plan: 'Pro', accountEmail: 'private@example.com', windows: [{label: '5h', usedPercent: 78, resetAt: Date.now() + 9e6}, {label: 'Week', usedPercent: 29, resetAt: Date.now() + 9e7}]}, {provider: 'openai', displayName: 'OpenAI', plan: 'plus', windows: [{label: '5h', usedPercent: 16, resetAt: Date.now() + 1.2e7}, {label: 'Week', usedPercent: 19, resetAt: Date.now() + 5e8}], billing: [{type: 'balance', amount: 0, unit: 'credits'}]}]};
const folder = mkdtempSync(join(tmpdir(), 'clanker-usage-')), events = [];
const host = usageHost(async (method, p) => {
  calls.push([method, p]);
  if (method === 'models.list') return {models: [...kinds.map(([p, id]) => ({provider: p === 'claude-cli' ? 'anthropic' : p, id, name: {'claude-opus-5-6': 'Opus 5.6', 'gpt-6.3-astra': 'GPT-6.3 Astra', 'claude-opus-5-5': 'Opus 5.5', 'gpt-6.2-sol': 'GPT-6.2 Sol'}[id]})), {provider: 'anthropic', id: 'claude-fable-5-2', name: 'Fable 5.2'}, {provider: 'openai', id: 'gpt-6-luna', name: 'GPT-6 Luna'}]};
  if (method === 'usage.status') return quota;
  if (method === 'sessions.usage.timeseries') return {points: Array.from({length: 900}, (_, i) => ({timestamp: +now - (900 - i) * 6e4, totalTokens: 1000 + i, cost: .01, input: 100, output: 200, cacheRead: 600 + i, cacheWrite: 100}))};
  if (p.key) return {sessions: [{...session(0), contextWeight: {systemPrompt: {nonProjectContextChars: 27000}, skills: {promptChars: 13000, entries: [{name: 'weather', blockChars: 300}]}, tools: {listChars: 0, schemaChars: 160000, entries: [{name: 'automations', schemaChars: 19000}]}, injectedWorkspaceFiles: [{name: 'AGENTS.md', injectedChars: 684}]}}]};
  return report(p);
}, e => events.push(e), () => folder);
await host({op: 'usage', range: '30d'});
const r = events.at(-1), close = (a, b) => assert.ok(Math.abs(a - b) < Math.max(1e-6, Math.abs(b) * 1e-9), `${a} != ${b}`);
assert.equal(r.type, 'usage');
assert.equal(r.daily.length, 30);
for (const of of [r.daily, r.models, r.lists.providers]) close(of.reduce((n, d) => n + d.cost, 0), total.totalCost), close(of.reduce((n, d) => n + d.tokens, 0), total.totalTokens);
for (const d of r.daily) close(Object.values(d.by).reduce((n, v) => n + v.cost, 0), d.cost);
assert.deepEqual(r.models.map(m => m.name).sort(), ['GPT-6.2 Sol', 'GPT-6.3 Astra', 'Opus 5.5', 'Opus 5.6']);
assert.deepEqual(r.idle, ['Fable 5.2', 'GPT-6 Luna']);
assert.deepEqual(r.lists.providers.map(p => p.name).sort(), ['Anthropic', 'OpenAI']); // One vendor, however it was reached
close(r.hit, total.cacheRead / (total.input + total.cacheRead + total.cacheWrite));
assert.deepEqual([r.perMinute, r.errorRate, r.average, r.perMessage], [2e4, 42 / 2310, 1e7, Math.round(total.totalTokens / 2310)]);
assert.deepEqual(r.lists.errorHours.map(h => h.name), ['21:00', '04:00']);
assert.equal(r.lists.creators[0].name, 'You');
assert.deepEqual([r.plans[0].windows[0].left, r.plans[1].billing[0].unit], [22, 'credits']);
assert.ok(!JSON.stringify(r).includes('private@example.com')); // Account addresses stay with OpenClaw.
assert.deepEqual(plans(null), []);
const before = calls.length;
await host({op: 'usage', range: '30d', days: [days[5]], query: 'model:gpt-6.3-astra', sort: 'tokens', ascending: true, offset: 50});
const asked = calls.slice(before).find(c => c[0] === 'sessions.usage')[1];
assert.deepEqual([asked.selectedDays, asked.query, asked.sort, asked.sortDirection, asked.offset, asked.projection], [[days[5]], 'model:gpt-6.3-astra', 'tokens', 'asc', 50, 'overview']);
assert.ok(!calls.slice(before).some(c => c[0] === 'usage.status')); // Quotas are read once a minute at most.
await host({op: 'usage-session', key: 'agent:main:dashboard:0', range: '30d'});
const one = events.at(-1);
assert.deepEqual([one.replies, one.context.system, one.context.tools, one.context.top[0].name], [900, 14000, 160000, 'automations']);
assert.ok(one.points.length <= 400);
close(one.points.reduce((n, p) => n + p.tokens, 0), Array.from({length: 900}, (_, i) => 1000 + i).reduce((a, b) => a + b));
await host({op: 'usage', range: '30d'});
await host({op: 'usage-export', kind: 'sessions'}), await host({op: 'usage-export', kind: 'sessions'}), await host({op: 'usage-export', kind: 'json'}), await host({op: 'usage-export', kind: 'daily'});
const files = events.filter(e => e.type === 'usage-saved').map(e => e.path);
assert.equal(new Set(files).size, 4); // Never written over
assert.equal(readFileSync(files[0], 'utf8').trim().split('\r\n').length, 61);
assert.equal(JSON.parse(readFileSync(files[2], 'utf8')).sessions.length, 60);
broken = true;
await host({op: 'usage', range: '7d'});
assert.ok(events.at(-1).partial);
await host({op: 'usage-export', kind: 'daily'});
assert.equal(events.at(-1).path, ''); // Unfinished sums are not exported.
rmSync(folder, {recursive: true});
mkdirSync('build', {recursive: true});
writeFileSync('build/usage-fixture.json', JSON.stringify({report: r, session: one}));
console.log('OK: report, formulas, filters, details, exports, private account data, speed and effort');
