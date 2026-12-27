import assert from 'node:assert/strict';

import {bridge, sections} from '../gateway/bridge.mjs';

const key = 'agent:main:dashboard:test';
const rows = [
  {key, kind: 'direct', displayName: 'Clanker Center', agentId: 'main', model: 'Test model', category: 'Alpha', hasActiveRun: true, startedAt: 1234},
  {key: 'agent:main:telegram:123', kind: 'direct'},
  {key: 'agent:main:dashboard:background', kind: 'direct', isBackground: true}
];
const calls = [], events = [];
const adapter = bridge(
    {
      async request(method, p) {
        calls.push([method, p]);
        switch (method) {
          case 'sessions.subscribe':
            return {list: {sessions: rows}};
          case 'sessions.list':
            return {sessions: rows};
          case 'sessions.groups.list':
            return {groups: [{name: 'Alpha', position: 0}, {name: 'Empty', position: 1}], sectionOrder: ['ungrouped', 'category:Alpha']};
          case 'sessions.create':
            rows.push({key: p.key, kind: 'direct'});
            return {key: p.key};
          case 'sessions.messages.subscribe':
          case 'sessions.messages.unsubscribe':
            return {};
          case 'chat.history':
            return {
              sessionKey: p.sessionKey,
              sessionId: 'sid1',
              messages: [
                {
                  role: 'assistant',
                  content: [{type: 'thinking', text: 'private'}, {type: 'text', text: 'Visible'}]
                },
                {role: 'toolResult', content: 'internal'}
              ],
              olderCursor: 'prev',
              sessionInfo: {model: 'Test'}
            };
          case 'chat.send':
            return {runId: 'our-run'};
          case 'chat.abort':
            return {aborted: true};
          default:
            throw Error(method);
        }
      }
    },
    e => events.push(e));
const {command, callbacks} = adapter;
await callbacks.onHelloOk({auth: {scopes: ['operator.read', 'operator.write']}});
assert.equal(events.at(-1).rows.length, 1);
assert.equal(events.at(-1).rows[0].section, 'category:Alpha');
assert.equal(events.at(-1).rows[0].started, 1234);
assert.deepEqual(events.at(-1).sections.map(s => s.title), ['Empty', 'Alpha']);
// Saved order, unplaced groups before the first built-in section, pins on top, no unused built-ins.
const saved = {
  groups: ['a', 'b', 'c'].map((name, position) => ({name, position})),
  sectionOrder: ['ungrouped', 'category:a', 'groups', 'work', 'category:deleted']
};
const ids = (rows, catalog) => sections(rows.map(section => ({section})), catalog).map(s => s.id);
assert.deepEqual(ids(['pinned', 'ungrouped'], saved), ['pinned', 'category:b', 'category:c', 'ungrouped', 'category:a']);
assert.deepEqual(ids(['ungrouped', 'category:new'], {}), ['category:new', 'ungrouped']);
assert.deepEqual(ids(['ungrouped', 'work']), ['ungrouped', 'work']);
await command({op: 'select', key});
assert.deepEqual(events.at(-1).messages.map(m => m.text), ['Visible']);
await command({op: 'older', key});
assert.equal(calls.at(-1)[1].cursor, 'prev');
await command({op: 'send', key, id: 'stale', text: 'Bad session'});
assert.equal(events.at(-1).type, 'error');
await command({op: 'send', key, id: 'sid1', text: 'Olá 123\nUma linha'});
assert.equal(events.at(-1).type, 'accepted');
const [method, params] = calls.at(-1);
assert.equal(method, 'chat.send');
assert.equal(params.deliver, false);
assert.equal(params.sessionKey, key);
assert.equal(params.sessionId, 'sid1');
assert.equal(params.message, 'Olá 123\nUma linha');
assert.ok(params.idempotencyKey);
callbacks.onEvent({
  event: 'chat',
  payload:
      {sessionKey: key, state: 'delta', message: {role: 'assistant', content: [{type: 'text', text: 'Olá!'}]}}
});
assert.equal(events.at(-1).text, 'Olá!');
await command({op: 'stop', key, id: 'sid1'});
assert.deepEqual(calls.at(-1), ['chat.abort', {sessionKey: key, runId: 'our-run'}]);
callbacks.onEvent({event: 'chat', payload: {sessionKey: key, state: 'final', runId: 'our-run'}});
await command({op: 'new'});
assert.equal(events.at(-1).type, 'created');
assert.ok(events.at(-1).key.startsWith('agent:main:dashboard:'));
callbacks.onClose();
assert.equal(events.at(-1).type, 'offline');
await command({op: 'send', key, id: 'sid1', text: 'No retry'});
assert.equal(calls.filter(([m]) => m === 'chat.send').length, 1);
console.log(
    'OK: groups, simulated create, history filtering, stale session, UTF-8 send, no delivery, stream, exact abort, offline');
