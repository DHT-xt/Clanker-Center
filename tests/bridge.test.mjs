import assert from 'node:assert/strict';

import {mkdtemp, readFile, rm, writeFile} from 'node:fs/promises';
import {tmpdir} from 'node:os';
import {join} from 'node:path';

import {bridge, parts, readAttachments, sections} from '../gateway/bridge.mjs';

const dir = await mkdtemp(join(tmpdir(), 'clanker-test-'));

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
                {role: 'user', content: 'Look'},
                {
                  role: 'user',
                  content: [{type: 'text', text: '[media attached: /x/a.png (image/png)]\nLook'}],
                  __openclaw: {importedFrom: 'claude-cli'}
                },
                {
                  role: 'assistant',
                  content: [{type: 'thinking', text: 'private'}, {type: 'text', text: 'Visible'}, {type: 'image', artifactId: 'art-b64', alt: 'a/../plot.png', mimeType: 'image/png', width: 4, height: 3}, {type: 'attachment', attachment: {kind: 'document', artifactId: 'art-url', label: 'notes.txt', mimeType: 'text/plain'}}]
                },
                {role: 'toolResult', content: 'internal'}
              ],
              olderCursor: 'prev',
              sessionInfo: {model: 'Test'}
            };
          case 'chat.send':
            return {runId: 'our-run'};
          case 'sessions.patch':
            rows.find(r => r.key === p.key).category = p.category;
            return {};
          case 'artifacts.download':
            return p.artifactId === 'art-b64' ? {encoding: 'base64', data: Buffer.from('PIC').toString('base64')} :
                                                {url: '/api/file'};
          case 'exec.approval.list':
            return [{id: 'old'}];
          case 'plugin.approval.list':
          case 'openclaw.approval.list':
            return [];
          case 'approval.get':
            return {
              approval: {
                id: p.id,
                status: p.id === 'done' ? 'allowed' : 'pending',
                expiresAtMs: 99,
                presentation: {kind: 'exec', commandText: 'echo ' + p.id, allowedDecisions: ['allow-once', 'deny']}
              }
            };
          case 'approval.resolve':
            return {applied: true};
          case 'chat.abort':
            return {aborted: true};
          default:
            throw Error(method);
        }
      }
    },
    e => events.push(e), {
      dir,
      downloads: () => dir,
      fetch: async url => {
        assert.equal(url, '/api/file');
        return Buffer.from('NOTES');
      }
    });
const settle = () => new Promise(done => setTimeout(done, 20));
const {command, callbacks} = adapter;
await callbacks.onHelloOk({auth: {scopes: ['operator.read', 'operator.write', 'operator.approvals']}, policy: {maxPayload: 1048576, attachments: {maxImageBytes: 10, maxBytes: 20}}});
await settle();
// Requests made before connecting are recovered, and list stays the last event we check.
assert.equal(events.find(e => e.type === 'approval').body, 'echo old');
events.splice(0, events.length, events.findLast(e => e.type === 'list'));
assert.deepEqual(events[0].limits, {image: 10, file: 20, total: 589824});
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
assert.deepEqual(events.at(-1).messages.map(m => m.text), ['Look', 'Visible']);
assert.deepEqual(events.at(-1).messages[1].parts.map(p => p.text ?? p.media.name), ['Visible', 'a/../plot.png', 'notes.txt']);
await command({op: 'media', key, id: 'art-b64'});
assert.equal(await readFile(events.at(-1).path, 'utf8'), 'PIC');
await command({op: 'media', key, id: 'inbound:../../openclaw.json'});
assert.equal(events.at(-1).type, 'media-error');
for (const name of ['notes.txt', 'notes (1).txt']) {
  await command({op: 'save', key, id: 'art-url'});
  assert.equal(events.at(-1).path, join(dir, name));
}
await command({op: 'save', key, id: 'art-b64'});
assert.ok(events.at(-1).path.startsWith(dir));
// Uploads: only a bare file name inside the inbound folder gets an address.
const upload = url => parts({role: 'user', content: 'hi', __openclaw: {media: [{url, contentType: 'image/png', kind: 'image', fileName: 'x.png'}]}});
assert.equal(upload('media://inbound/x.png')[1].media.id, 'inbound:x.png');
assert.equal(upload('media://inbound/../x.png')[1].media.id, '');
assert.equal(upload('file:///etc/passwd')[1].media.id, '');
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
const png = join(dir, 'tiny.PNG'), big = join(dir, 'big.txt');
await writeFile(png, 'imagedata');
await writeFile(big, 'x'.repeat(21));
await command({op: 'send', key, id: 'sid1', text: '', files: [png]});
assert.equal(events.at(-1).type, 'accepted');
assert.deepEqual(calls.at(-1)[1].attachments, [{type: 'image', mimeType: 'image/png', fileName: 'tiny.PNG', origin: 'file', sizeBytes: 9, content: Buffer.from('imagedata').toString('base64')}]);
const sends = () => calls.filter(([m]) => m === 'chat.send').length, before = sends();
for (const bad of [big, join(dir, 'missing'), dir]) {
  await command({op: 'send', key, id: 'sid1', text: 'x', files: [bad]});
  assert.equal(events.at(-1).op, 'attach');
}
assert.equal(sends(), before);
await assert.rejects(readAttachments([png, png], {image: 10, file: 20, total: 15}));
// Approvals: exact id and kind, no resurrection after an answer, finished ones ignored.
const gate = (state, id) => callbacks.onEvent({event: `exec.approval.${state}`, payload: {id, request: {sessionKey: key}}});
gate('requested', 'one');
gate('requested', 'done');
await settle();
assert.deepEqual(events.filter(e => e.type === 'approval').map(e => [e.id, e.session]), [['one', key]]);
await command({op: 'decide', id: 'one', kind: 'exec', decision: 'deny'});
assert.deepEqual(calls.at(-1), ['approval.resolve', {id: 'one', kind: 'exec', decision: 'deny'}]);
assert.deepEqual(events.at(-1), {type: 'approval-end', id: 'one', applied: true});
gate('resolved', 'two');
gate('requested', 'two');
gate('requested', 'one');
await settle();
assert.equal(events.filter(e => e.type === 'approval').length, 1);
await command({op: 'move', key, category: 'Empty'});
assert.equal(events.at(-1).rows[0].section, 'category:Empty');
await command({op: 'move', key, category: ''});
assert.equal(calls.findLast(([m]) => m === 'sessions.patch')[1].category, null);
callbacks.onEvent({
  event: 'chat',
  payload:
      {sessionKey: key, state: 'delta', message: {role: 'assistant', content: [{type: 'text', text: 'Olá!'}]}}
});
assert.equal(events.at(-1).text, 'Olá!');
await command({op: 'stop', key, id: 'sid1'});
assert.deepEqual(calls.at(-1), ['chat.abort', {sessionKey: key, runId: 'our-run'}]);
callbacks.onEvent({event: 'chat', payload: {sessionKey: key, state: 'final', runId: 'our-run'}});
await command({op: 'new', category: 'Alpha'});
assert.equal(calls.findLast(([m]) => m === 'sessions.create')[1].category, 'Alpha');
assert.equal(events.at(-1).type, 'created');
assert.ok(events.at(-1).key.startsWith('agent:main:dashboard:'));
callbacks.onClose();
assert.equal(events.at(-1).type, 'offline');
await command({op: 'send', key, id: 'sid1', text: 'No retry'});
assert.equal(sends(), before);
await rm(dir, {recursive: true});
console.log(
    'OK: groups, media, attachments, approvals, simulated create, history filtering, stale session, UTF-8 send, no delivery, stream, exact abort, offline');
