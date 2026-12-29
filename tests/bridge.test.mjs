import assert from 'node:assert/strict';

import {existsSync} from 'node:fs';
import {mkdtemp, readFile, rm, writeFile} from 'node:fs/promises';
import {tmpdir} from 'node:os';
import {join} from 'node:path';

import {bridge, documentKind, documentPaths, join2, movesIn, programPaths, modelPaths, mulaw, parts, readAttachments, sections, speakable, speechPieces} from '../gateway/bridge.mjs';

const dir = await mkdtemp(join(tmpdir(), 'clanker-test-'));

const key = 'agent:main:dashboard:test';
const rows = [
  {key, kind: 'direct', displayName: 'Clanker Center', agentId: 'main', model: 'Test model', category: 'Alpha', hasActiveRun: true, startedAt: 1234},
  {key: 'agent:main:telegram:123', kind: 'direct'},
  {key: 'agent:main:dashboard:background', kind: 'direct', isBackground: true}
];
const calls = [], events = [];
let modelText = '', moveCall = null, inFlight, failDelete = false, converted = 0;
let nextRun = 'first-run';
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
                {role: 'toolResult', content: 'internal'},
                ...modelText ? [{role: 'assistant', content: modelText}] : [],
                ...moveCall ? [{role: 'assistant', content: moveCall}] : []
              ],
              inFlightRun: inFlight,
              olderCursor: 'prev',
              sessionInfo: {model: 'Test'}
            };
          case 'chat.send':
            return {runId: nextRun};
          case 'sessions.patch':
            if ('category' in p) rows.find(r => r.key === p.key).category = p.category;
            return {};
          case 'sessions.delete':
            if (failDelete) throw Error('busy');
            rows.splice(rows.findIndex(r => r.key === p.key), 1);
            return {deleted: true};
          case 'sessions.groups.delete':
            return {ok: true};
          case 'tts.speak':
            return {audioBase64: Buffer.from('RIFF' + p.text).toString('base64')};
          case 'talk.session.create':
            return {sessionId: 'mic1', audio: {inputEncoding: 'g711_ulaw', inputSampleRateHz: 8000}};
          case 'talk.session.appendAudio':
            return {ok: true};
          case 'talk.session.close':
            callbacks.onEvent({event: 'talk.event', payload: {transcriptionSessionId: 'mic1', type: 'transcript', final: true, text: ' ditado pronto '}});
            return {ok: true};
          case 'artifacts.download':
            return p.artifactId === 'art-b64' ? {encoding: 'base64', data: Buffer.from('PIC').toString('base64')} :
                                                {url: '/api/file'};
          case 'sessions.files.list':
            return {root: dir, files: [{path: join(dir, 'edited.md'), kind: 'modified', missing: false}, {path: 'gone.md', kind: 'read', missing: true}]};
          case 'question.resolve':
            return {status: 'answered'};
          case 'question.list':
            return {questions: []};
          case 'progressCard.get':
            return {card: {markdown: 'Half way', steps: [{step: 'One', status: 'completed'}, {step: 'Two', status: 'in_progress'}]}};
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
      wav: (data, path) => writeFile(path, data),
      convert: async (from, to) => {
        ++converted;
        await writeFile(to, 'GLB of ' + from);
      },
      fetch: async url => {
        assert.equal(url, '/api/file');
        return Buffer.from('NOTES');
      }
    });
const settle = () => new Promise(done => setTimeout(done, 20));
const {command, callbacks} = adapter;
await callbacks.onHelloOk({auth: {scopes: ['operator.read', 'operator.write', 'operator.approvals', 'operator.talk']}, policy: {maxPayload: 1048576, attachments: {maxImageBytes: 10, maxBytes: 20}}});
await settle();
// Requests made before connecting are recovered, and list stays the last event we check.
assert.equal(events.find(e => e.type === 'approval').body, 'echo old');
events.splice(0, events.length, events.findLast(e => e.type === 'list'));
assert.deepEqual(events[0].limits, {image: 10, file: 20, total: 589824});
assert.equal(events.at(-1).rows.length, 1);
assert.equal(events.at(-1).rows[0].section, 'category:Alpha');
assert.equal(events.at(-1).rows[0].started, 1234);
assert.deepEqual(events.at(-1).sections.map(s => s.title), ['Empty', 'Other', 'Alpha']);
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
callbacks.onEvent({event: 'chat', payload: {sessionKey: key, state: 'final', runId: 'first-run'}});
await settle();
nextRun = 'our-run';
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
// Only the first delta repeats the whole message; later ones append. Tool calls sit where they happened.
const agent = (event, payload) => callbacks.onEvent({event, payload: {sessionKey: key, runId: 'r2', ...payload}});
const said = text => agent('chat', {state: 'delta', deltaText: text});
agent('chat', {state: 'delta', deltaText: 'Vou', message: {role: 'assistant', content: [{type: 'text', text: 'Vou'}]}});
said(' procurar a cad');
said('eira no Blender.');
assert.equal(events.at(-1).text, 'Vou procurar a cadeira no Blender.');
const tool = (phase, id, more = {}) => agent('agent', {stream: 'tool', data: {phase, toolCallId: id, name: 'mcp__openclaw__exec', ...more}});
tool('start', 't1', {args: {command: 'ls  -la\n/work', title: 'Listar'}});
assert.deepEqual(events.at(-1).parts[1], {tool: {id: 't1', label: 'Listar', detail: 'ls -la /work', state: 'running'}});
tool('result', 't1', {isError: true, result: {content: [{type: 'text', text: 'SECRET OUTPUT'}]}});
said('\n\nAchei.');
assert.deepEqual(events.at(-1).parts.map(p => p.text ?? p.tool.state), ['Vou procurar a cadeira no Blender.', 'failed', 'Achei.']);
assert.ok(!JSON.stringify(events).includes('SECRET OUTPUT'));
agent('chat', {state: 'delta', replace: true, deltaText: 'Recomeço'});
assert.equal(events.at(-1).text, 'Recomeço');
// An empty correction near the end of a reply must not blank what is already on the screen.
agent('chat', {state: 'delta', replace: true, deltaText: ''});
assert.equal(events.findLast(e => e.type === 'stream').text, 'Recomeço');
// Joining a run halfway waits for the beginning instead of showing a fragment.
const shownBefore = events.filter(e => e.type === 'stream').length;
callbacks.onEvent({event: 'chat', payload: {sessionKey: key, runId: 'r3', state: 'delta', deltaText: 'do texto'}});
assert.equal(events.filter(e => e.type === 'stream').length, shownBefore);
inFlight = {runId: 'r3', text: 'Começo do', events: [{stream: 'tool', data: {phase: 'start', toolCallId: 'x', name: 'read', args: {path: '/a'}, bufferEnd: 0}}]};
await command({op: 'refresh'});
// History and the reply in progress arrive as one event, so nothing is missing for a moment in between.
assert.deepEqual(events.at(-1).live.parts, [{tool: {id: 'x', label: 'Read file', detail: '/a', state: 'running'}}, {text: 'Começo do texto'}]);
inFlight = undefined;
assert.equal(join2('abc', 'bc'), 'abc');
assert.equal(join2('abc', 'cde'), 'abcde');
const run = parts({role: 'assistant', content: [{type: 'text', text: 'A'}, {type: 'toolcall', id: 'k', name: 'Bash', arguments: {command: 'pwd'}}, {type: 'tool_result', content: 'hidden'}]}, new Map([['k', false]]));
assert.deepEqual(run, [{text: 'A'}, {tool: {id: 'k', label: 'Run command', detail: 'pwd', state: 'done'}}]);
await command({op: 'stop', key, id: 'sid1'});
assert.deepEqual(calls.at(-1), ['chat.abort', {sessionKey: key, runId: 'our-run'}]);
// A message sent while the reply is being written joins it: the reply goes on and Stop still belongs to it.
nextRun = 'joined-run';
await command({op: 'send', key, id: 'sid1', text: 'E mais isto'});
assert.equal(calls.findLast(([m]) => m === 'chat.send')[1].queueMode, 'steer');
const taken = events.findLast(e => e.type === 'accepted');
assert.deepEqual([taken.steered, taken.canStop], [true, true]);
const ends = () => events.filter(e => e.type === 'end').length, endsBefore = ends();
await command({op: 'stop', key, id: 'sid1'});
assert.deepEqual(calls.at(-1), ['chat.abort', {sessionKey: key}]); // Also drops what is still waiting.
callbacks.onEvent({event: 'chat', payload: {sessionKey: key, state: 'final', runId: 'joined-run'}});
assert.equal(ends(), endsBefore); // Its own run ends at once and says nothing about the reply.
nextRun = 'our-run';
callbacks.onEvent({event: 'chat', payload: {sessionKey: key, state: 'final', runId: 'our-run'}});
const closedAt = events.length;
callbacks.onEvent({event: 'agent', payload: {sessionKey: key, runId: 'our-run', stream: 'tool', data: {phase: 'result', toolCallId: 'late', name: 'exec'}}});
assert.equal(events.length, closedAt);
// Questions from ask_user: shown whole, answered only from their own conversation, never when they want a credential.
const ask = (id, session, more = {}) => callbacks.onEvent({event: 'question.requested', payload: {id, sessionKey: session, status: 'pending', expiresAtMs: 9e12, questions: [
  {questionId: 'pick', header: 'Pick', question: 'Which **one**?', isOther: true, options: [{label: 'A (Recommended)', description: 'first'}, {label: 'B', value: 'b'}], ...more}]}});
ask('q1', key);
const card = events.at(-1);
assert.deepEqual([card.type, card.session, card.items[0].options.map(o => o.value), card.items[0].other, card.items[0].elsewhere], ['question', key, ['A (Recommended)', 'b'], true, false]);
ask('q2', 'agent:main:dashboard:someone-else');
const callsBefore = calls.length;
await command({op: 'reply', key, id: 'q2', answers: {pick: ['b']}});
assert.equal(calls.length, callsBefore, 'a question of another conversation must not be answered from here');
await command({op: 'reply', key, id: 'q1', answers: {pick: ['b']}});
assert.deepEqual(calls.at(-1), ['question.resolve', {id: 'q1', answers: {answers: {pick: ['b']}}}]);
assert.deepEqual(events.at(-1), {type: 'question-end', id: 'q1'});
ask('q1', key); // Late echo
assert.equal(events.at(-1).type, 'question-end');
ask('q3', key, {isSecret: true});
assert.ok(events.at(-1).items[0].elsewhere);
await command({op: 'reply', key, id: 'q3', cancel: true});
assert.deepEqual(calls.at(-1), ['question.resolve', {id: 'q3', cancel: true}]);
// Unread replies: only the open chat's own, still current state is acknowledged, exactly as the Control UI does.
Object.assign(rows[0], {unread: true, lastActivityAt: 50, markedUnreadAt: 7, sessionId: 'sid1'});
await command({op: 'refresh'});
const fresh = events.findLast(e => e.type === 'list').rows[0];
assert.deepEqual([fresh.unread, fresh.mark], [true, '50:7']);
await command({op: 'seen', key});
assert.deepEqual(calls.at(-1), ['sessions.patch', {key, expectedSessionId: 'sid1', unread: false, expectedMarkedUnreadAt: 7}]);
rows[0].unread = false;
await command({op: 'refresh'});
const quietCalls = calls.length;
await command({op: 'seen', key});
assert.equal(calls.length, quietCalls);
// 3D files mentioned in text, including links, quotes and spaces; near misses are ignored.
assert.deepEqual(modelPaths('Saved `/a/My Dir/x.blend`, [here](file:///t/a%20b.glb), /t/c.fbx. and /t/d.glb.bak or rel/e.glb').sort(),
                 ['/a/My Dir/x.blend', '/t/a b.glb', '/t/c.fbx']);
const blend = join(dir, 'chair.blend');
await writeFile(blend, 'BLEND');
modelText = `Done: \`${blend}\` and \`${dir}/missing.glb\``;
await command({op: 'refresh'});
const shape = events.at(-1).messages.at(-1).parts.at(-1).media;
assert.equal(shape.id, 'local:' + blend);
assert.ok(shape.model);
// A program written as code becomes a card with Run, also when it is a Windows one.
const demo = join(process.cwd(), 'examples/windows/ClankerDemo.exe');
modelText = `Ready: \`${demo}\``;
await command({op: 'refresh'});
const program = events.at(-1).messages.at(-1).parts.at(-1).media;
assert.deepEqual([program.name, program.app], ['ClankerDemo.exe', true]);
modelText = `Done: \`${blend}\``;
await command({op: 'refresh'});
for (let i = 0; i < 2; ++i) {
  await command({op: 'model', id: shape.id});
  assert.equal(await readFile(events.at(-1).path, 'utf8'), 'GLB of ' + blend);
}
assert.equal(converted, 1);
await command({op: 'model', id: 'local:/etc/passwd'});
assert.equal(events.at(-1).type, 'model-error');
// Side panel: plan, files from the session, moves that really happened, and documents a reply mentions.
assert.deepEqual(documentPaths('See `memory/a.md`, [g](docs/My%20Guide.html#x), https://x.y/z.html, [w](https://a.b/c.md) and /t/r.html.', '/w').sort(),
                 ['/t/r.html', '/w/docs/My Guide.html', '/w/memory/a.md']);
assert.deepEqual(documentPaths('`memory/a.md`'), []);
assert.deepEqual(['a.md', 'b.HTM', 'c.cpp', 'd.pdf', 'e.png', 'f.blend', 'Makefile'].map(documentKind), ['md', 'html', 'text', 'none', 'image', 'model', 'text']);
assert.deepEqual(movesIn('cd "/a b" && mv x "s/y z"; mv -f /1 /2 /d/', '/w').map(m => [m.from, m.to]), [['/a b/x', '/a b/s/y z'], ['/1', '/d'], ['/2', '/d']]);
for (const c of ['mv $A /b', 'mv *.png /z', 'mv a b', 'echo "mv /a /b"', 'cat <<E\nmv /a /b\nE', 'cd x && mv a b', 'mv "/a'])
  assert.deepEqual(movesIn(c), [], c);
await writeFile(join(dir, 'edited.md'), '# Title\n\n![pic](pic.png)\n![out](../x.png)\n');
await writeFile(join(dir, 'pic.png'), 'x');
await writeFile(join(dir, 'moved.txt'), 'moved');
await writeFile(join(dir, 'raw.dat'), Buffer.from([1, 0, 2]));
modelText = 'Saved `edited.md` and `' + join(dir, 'raw.dat') + '`.';
moveCall = [{type: 'toolcall', id: 'mv1', name: 'exec', arguments: {command: `mv ${dir}/old.txt ${dir}/moved.txt && mv ${dir}/old2.txt ${dir}/nowhere.txt`}}, {type: 'tool_result', tool_use_id: 'mv1', content: 'x'}];
await command({op: 'refresh'});
assert.deepEqual(events.at(-1).messages.flatMap(m => m.parts).filter(p => p.media?.doc).map(p => p.media.name), ['edited.md']);
await command({op: 'details', on: true});
const side = events.at(-1);
assert.deepEqual(side.steps, [{text: 'One', state: 'completed'}, {text: 'Two', state: 'in_progress'}]);
assert.deepEqual(side.files.map(f => [f.name, f.kind, f.view]), [['moved.txt', 'moved', 'text'], ['edited.md', 'modified', 'md'], ['ClankerDemo.exe', 'mentioned', 'app']]);
assert.equal(side.files[0].from, join(dir, 'old.txt'));
await command({op: 'doc', id: side.files[1].id});
assert.deepEqual(events.at(-1).parts.map(p => p.media?.id ?? p.text), ['# Title', 'file:' + join(dir, 'pic.png'), '![out](../x.png)']);
await writeFile(join(dir, 'edited.md'), '# Changed');
for (let i = 0; i < 40 && events.at(-1).text !== '# Changed'; ++i) await new Promise(done => setTimeout(done, 100));
assert.equal(events.at(-1).text, '# Changed');
await command({op: 'doc-close'});
await command({op: 'doc', id: 'local:/etc/passwd'});
assert.deepEqual([events.at(-1).type, events.at(-1).reason], ['doc-error', 'unknown']);
// Download copies the original, never over an existing file, and only for files that were offered.
for (const name of ['moved (1).txt', 'moved (2).txt']) {
  await command({op: 'save', key, id: side.files[0].id});
  assert.deepEqual(events.at(-1), {type: 'saved', id: side.files[0].id, path: join(dir, name)});
}
assert.equal(await readFile(join(dir, 'moved.txt'), 'utf8'), 'moved');
await command({op: 'save', key, id: 'local:/etc/hostname'});
assert.equal(events.at(-1).type, 'media-error');
// Desktop programs are recognized by what they contain, not only by their name.
assert.deepEqual(programPaths('Run `python3 src/main.py`, `/a/build/view er`, `make -j4`, `x.cpp`, `https://a.b/c`, `ls /tmp | wc`, `/a/b/`', '/w').sort(), ['/a/build/view er', '/w/src/main.py']);
await writeFile(join(dir, 'tool.py'), 'print(1)\n');
await writeFile(join(dir, 'window.py'), 'from PyQt6.QtWidgets import QApplication\napp = QApplication([])\napp.exec()\n');
modelText = 'Try `window.py` and `tool.py`.';
await command({op: 'refresh'});
assert.deepEqual(events.findLast(e => e.type === 'history').messages.flatMap(m => m.parts).filter(p => p.media?.doc).map(p => [p.media.name, p.media.app]), [['window.py', true]]);
await command({op: 'doc', id: 'local:' + join(dir, 'window.py'), source: true});
assert.deepEqual([events.at(-1).view, events.at(-1).app], ['text', true]);
await command({op: 'doc-close'});
await command({op: 'details', on: false});
modelText = '';
moveCall = null;
// Read aloud: readable text only, in order, and silent after stop.
assert.equal(speakable('# Oi 🟢\n**Veja** [o site](https://x.y)\n```js\ncode\n```\n| A | B |\n|---|---|\n| 1 | 2 |'), 'Oi\nVeja o site\nA, B.\n1, 2.');
const long = 'Uma frase simples. '.repeat(80), pieces = speechPieces(long);
assert.equal(pieces.join(' '), long.trim());
assert.ok(pieces[0].length <= 180 && pieces.every(x => x.length <= 420));
await command({op: 'speak', id: 'm1', text: long});
assert.deepEqual(events.filter(e => e.type === 'speech').map(e => e.last), pieces.map((_, i) => i === pieces.length - 1));
const spoken = events.filter(e => e.type === 'speech').length, running = command({op: 'speak', id: 'm2', text: long});
await command({op: 'speak-stop'});
await running;
assert.equal(events.filter(e => e.type === 'speech').length, spoken);
// Dictation: audio in order, final text after stop, nothing after cancel.
assert.deepEqual([...mulaw(Buffer.from(new Int16Array([0, 1000, -1000, 32767]).buffer))], [0xff, 0xce, 0x4e, 0x80]);
await command({op: 'dictate', key});
assert.deepEqual(events.at(-1), {type: 'dictation', state: 'ready', key, rate: 8000});
await command({op: 'audio', data: Buffer.alloc(8).toString('base64')});
await command({op: 'dictate-stop'});
assert.equal(calls.findLast(([m]) => m === 'talk.session.appendAudio')[1].audioBase64, Buffer.alloc(4, 255).toString('base64'));
assert.deepEqual(events.slice(-2).map(e => [e.state, e.text]), [['text', 'ditado pronto'], ['done', undefined]]);
await command({op: 'dictate', key});
const heard = events.length;
await command({op: 'dictate-cancel'});
assert.equal(events.length, heard);
// Deleting: archive then delete the archived copy; a failure restores it.
rows.push({key: 'agent:main:dashboard:gone', kind: 'direct', sessionId: 'sg'}, {key: 'agent:main:main', kind: 'direct', sessionId: 'sm'});
await command({op: 'refresh'});
failDelete = true;
await command({op: 'delete', key: 'agent:main:dashboard:gone'});
assert.equal(events.at(-1).op, 'delete');
assert.deepEqual(calls.at(-1)[1], {key: 'agent:main:dashboard:gone', expectedSessionId: 'sg', archived: false});
failDelete = false;
await command({op: 'delete', key: 'agent:main:dashboard:gone'});
assert.deepEqual(calls.findLast(([m]) => m === 'sessions.delete')[1],
                 {key: 'agent:main:dashboard:gone', expectedSessionId: 'sg', deleteTranscript: true, archivedOnly: true});
assert.ok(events.some(e => e.type === 'deleted'));
const deletes = () => calls.filter(([m]) => m === 'sessions.delete').length, count = deletes();
await command({op: 'delete', key: 'agent:main:main'});
await command({op: 'delete', key}); // Still running.
assert.equal(deletes(), count);
await command({op: 'delete-group', name: 'Empty'});
assert.deepEqual(calls.find(([m]) => m === 'sessions.groups.delete')[1], {name: 'Empty'});
await command({op: 'delete-group', name: 'Unknown'});
assert.equal(calls.filter(([m]) => m === 'sessions.groups.delete').length, 1);
await command({op: 'new', category: 'Alpha'});
assert.equal(calls.findLast(([m]) => m === 'sessions.create')[1].category, 'Alpha');
assert.equal(events.at(-1).type, 'created');
assert.ok(events.at(-1).key.startsWith('agent:main:dashboard:'));
// Groups inside a project are only the app's: a group of OpenClaw is emptied into the project's, and goes when nothing is left.
const patched = () => calls.filter(([m, p]) => m === 'sessions.patch' && p.category === 'Harbor').length;
rows.push({key: 'agent:main:dashboard:in-group', sessionId: 'g1', agentId: 'main', category: 'Empty'});
await command({op: 'absorb', name: 'Empty', category: 'Harbor'});
assert.deepEqual(events.findLast(e => e.type === 'absorbed'), {type: 'absorbed', name: 'Empty', keys: ['agent:main:dashboard:in-group']});
assert.equal(patched(), 1);
assert.deepEqual(calls.findLast(([m]) => m === 'sessions.groups.delete')[1], {name: 'Empty'});
await command({op: 'place', keys: ['agent:main:dashboard:in-group'], category: 'Harbor'});
assert.equal(patched(), 2);
rows.splice(rows.findIndex(r => r.key.endsWith('in-group')), 1);
// Projects: a file on this computer is attached where it is, an attachment gets a copy, and a lost one is reported.
await writeFile(join(dir, 'wave.html'), '<h1>Wave</h1>');
await command({op: 'pins', paths: [join(dir, 'wave.html'), join(dir, 'gone.html'), 'relative.html']});
assert.deepEqual(events.at(-1), {type: 'pins', items: [{path: join(dir, 'wave.html'), lost: false, view: 'html'}, {path: join(dir, 'gone.html'), lost: true, view: 'none'}]});
await command({op: 'attach', id: 'art-url', to: 'project:1', folder: 'projects/files'}); // Never into the current folder
assert.ok(events.at(-1).type === 'attach-failed' && !existsSync('projects/files'));
await command({op: 'attach', id: 'local:' + join(dir, 'wave.html'), to: 'project:1', folder: join(dir, 'kept')});
assert.deepEqual(events.at(-1), {type: 'attached', id: 'local:' + join(dir, 'wave.html'), to: 'project:1', path: join(dir, 'wave.html'), name: 'wave.html', view: 'html'});
for (const name of ['notes.txt', 'notes (1).txt']) {
  await command({op: 'attach', id: 'art-url', to: 'project:1', folder: join(dir, 'kept')});
  assert.deepEqual([events.at(-1).type, events.at(-1).path, events.at(-1).name], ['attached', join(dir, 'kept', name), 'notes.txt']);
}
await command({op: 'attach', id: 'local:/etc/passwd', to: 'project:1', folder: join(dir, 'kept')}); // Never shown in a chat
assert.equal(events.at(-1).type, 'attach-failed');
callbacks.onClose();
assert.equal(events.at(-1).type, 'offline');
await command({op: 'send', key, id: 'sid1', text: 'No retry'});
assert.equal(sends(), before + 1); // Only the one that joined a reply
await rm(dir, {recursive: true});
console.log(
    'OK: groups, side panel, streaming, tool steps, media, 3D paths, speech, dictation, deletion, attachments, approvals, simulated create, history filtering, stale session, UTF-8 send, no delivery, stream, exact abort, offline');
