// Menu actions against a fake Gateway: exact sessions only, administrator access only for a new agent.
import assert from 'node:assert/strict';
import {mkdtempSync, readFileSync, rmSync} from 'node:fs';
import {tmpdir} from 'node:os';
import {join} from 'node:path';

import {rosterHost} from '../gateway/roster.mjs';

const dir = mkdtempSync(join(tmpdir(), 'clanker-roster-')), calls = [], admin = [], events = [], png = 'iVBORw0KGgo=';
const cast = rosterHost({
  dir, out: e => events.push(e), origin: () => 'http://127.0.0.1:1', picture: async p => (calls.push(['picture', p]), Buffer.from('face')),
  admin: async (m, p) => (admin.push([m, p]), {agentId: 'rin'}),
  async call(method, p) {
    calls.push([method, p]);
    if (method === 'agents.list') return {defaultId: 'main', agents: [{id: 'main', identity: {name: 'Clanker', avatarUrl: 'data:image/png;base64,' + png}}, {id: 'nova', name: 'Nova', identity: {avatarUrl: 'https://elsewhere.example/x.png'}}]};
    if (method === 'users.self') return {profile: {id: 'me', displayName: null, hasAvatar: true, updatedAt: 5}};
    if (method === 'sessions.patchMany') return {outcomes: p.targets.map((t, i) => ({ok: i !== 1, key: t.key}))};
    if (method === 'chat.history') return {messages: [{role: 'user', content: 'Hi'}, {role: 'assistant', content: [{type: 'thinking', thinking: 'secret'}, {type: 'text', text: 'Hello'}]}]};
    if (method === 'sessions.create') return {key: 'agent:main:dashboard:new'};
    return {};
  }
});
await cast.people();
const p = events.at(-1);
assert.deepEqual([p.main, p.origin, p.me.name, p.agents.map(a => a.name)], ['main', 'http://127.0.0.1:1', 'You', ['Clanker', 'Nova']]);
assert.equal(readFileSync(p.agents[0].face).toString('base64'), png);
assert.equal(p.agents[1].face, ''); // Nothing is fetched from other servers.
assert.ok(p.me.face && calls.some(c => c[0] === 'picture' && c[1].startsWith('/api/users/me/avatar')));
const row = {key: 'agent:main:dashboard:a', id: 's1', agent: 'main', marked: 7}, last = () => calls.at(-1);
const guard = {key: row.key, expectedSessionId: 's1'};
for (const [action, value, patch] of [['pin', true, {pinned: true}], ['rename', '  New ', {label: 'New'}], ['rename', '', {label: null}], ['unread', true, {unread: true}], ['unread', false, {unread: false, expectedMarkedUnreadAt: 7}], ['snooze', null, {snoozedUntil: null}], ['color', 'cyan', {color: 'cyan'}], ['color', 'url(x)', {color: null}], ['send', 'ask', {communication: {send: 'ask'}}], ['archive', true, {archived: true}]]) {
  await cast.session(row, {action, value});
  assert.deepEqual(last(), ['sessions.patch', {...guard, ...patch}], action);
}
await assert.rejects(cast.session(row, {action: 'snooze', value: 5}));
await assert.rejects(cast.session({...row, key: 'agent:main:main'}, {action: 'archive', value: true}));
await assert.rejects(cast.session(row, {action: 'anything'}));
await cast.session(row, {action: 'owner', value: 'agent:nova'});
assert.deepEqual(last()[1].owner, {type: 'agent', id: 'nova'});
assert.equal((await cast.session(row, {action: 'fork'})).open, 'agent:main:dashboard:new');
assert.deepEqual([last()[1].fork, last()[1].parentSessionKey], [true, row.key]);
assert.equal((await cast.session(row, {action: 'markdown'})).clip, '## You\n\nHi\n\n## Clanker\n\nHello\n');
const rows = [row, {...row, key: 'agent:main:dashboard:b', id: 's2'}, {...row, key: 'agent:main:dashboard:c', id: 's3', active: true}, {...row, key: 'agent:main:main', id: 's4'}, {...row, key: 'agent:main:dashboard:d', id: 's5'}];
const done = await cast.group({action: 'archive', name: 'Work', keys: rows.slice(0, 4).map(r => r.key)}, rows);
assert.deepEqual(last()[1].targets, [{key: row.key, expectedSessionId: 's1'}, {key: rows[1].key, expectedSessionId: 's2'}]); // Not the busy one, the main one or one that was not shown
assert.deepEqual(done, {archived: [row.key], failed: 1});
await cast.group({action: 'restore', keys: [row.key]}, []);
assert.deepEqual(last(), ['sessions.patch', {...guard, archived: false}]);
assert.equal(admin.length, 0);
await assert.rejects(cast.create({name: ' '}));
assert.equal(await cast.create({name: 'Rin', emoji: '🍊'}), 'rin');
assert.deepEqual(admin, [['agents.create', {name: 'Rin', emoji: '🍊'}]]);
rmSync(dir, {recursive: true});
console.log('OK: portraits, exact sessions, group actions, administrator access only for a new agent');
