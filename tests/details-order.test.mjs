import assert from 'node:assert/strict';
import {bridge} from '../gateway/bridge.mjs';

const key = 'agent:main:dashboard:details-order';
const events = [], requests = [];
const sessions = [{key, kind: 'direct', agentId: 'main', displayName: 'Details ordering'}];
const snapshot = status => ({card: {steps: [{step: 'Build', status}]}});
const {command, callbacks} = bridge({
  async request(method, payload) {
    switch (method) {
      case 'sessions.subscribe': return {list: {sessions}};
      case 'sessions.list': return {sessions};
      case 'sessions.groups.list': return {groups: []};
      case 'chat.history': return {sessionKey: payload.sessionKey, sessionId: 'details-order', messages: []};
      case 'sessions.files.list': return {files: []};
      case 'progressCard.get': return new Promise(resolve => requests.push(resolve));
      default: return {};
    }
  }
}, message => events.push(message));
const turn = () => new Promise(resolve => setImmediate(resolve));
const values = () => events.filter(m => m.type === 'details').map(m => m.steps[0]?.state);
try {
  await callbacks.onHelloOk({auth: {scopes: ['operator.read']}});
  await command({op: 'select', key});
  const slow = command({op: 'details', on: true});
  await turn();
  const fast = command({op: 'details', on: true});
  await turn();
  assert.equal(requests.length, 2);
  requests[1](snapshot('completed'));
  await fast;
  requests[0](snapshot('pending'));
  await slow;
  const same = command({op: 'details', on: true});
  await turn();
  requests[2](snapshot('completed'));
  await same;
  assert.deepEqual(values(), ['completed'], 'a delayed snapshot must never undo a newer state or trigger a redundant repaint');
  console.log('OK: details ordering and duplicate suppression');
} finally {
  await command({op: 'details', on: false});
  callbacks.onClose();
}
