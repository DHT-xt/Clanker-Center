// The real helper and Chromium with a simulated Gateway, for tests/panel_ui.cpp. Uses only the folder it is given.
import {readFileSync} from 'node:fs';
import {join} from 'node:path';

import {main} from '../gateway/bridge.mjs';

const dir = process.env.CLANKER_TEST_DIR, key = 'agent:main:dashboard:panel';
const call = (id, name, args) => [{type: 'toolcall', id, name, arguments: args}, {type: 'tool_result', tool_use_id: id, content: 'x'}];
const messages = [
  {role: 'user', content: 'Build the report and tidy the folder', __openclaw: {id: 'u'}},
  {role: 'assistant', content: [{type: 'text', text: 'I will write the guide first.'}, ...call('a', 'write', {path: dir + '/guide.md'})], __openclaw: {id: 'a1'}},
  {role: 'assistant', content: [...call('b', 'exec', {title: 'Move the old notes', command: `mv "${dir}/notes.txt" "${dir}/archive/notes.txt"`}), ...call('c', 'exec', {title: 'Render the wave demo and check that it loads', command: `node build.mjs --out ${dir}/demo.html --theme jupiter --verbose && ls -la ${dir}`})], __openclaw: {id: 'a2'}},
  {role: 'assistant', content: [{type: 'text', text: `Done. The guide is in \`${dir}/guide.md\` and the page in \`${dir}/demo.html\`. The desktop version is \`${dir}/wave_app.py\`.`}], __openclaw: {id: 'a3'}}
];
await main(async callbacks => ({
  start: () => callbacks.onHelloOk({auth: {scopes: ['operator.read', 'operator.write']}}),
  stop() {},
  async request(method) {
    switch (method) {
      case 'sessions.subscribe':
      case 'sessions.list':
        return {sessions: [{key, kind: 'direct', displayName: 'Wave report', agentId: 'main', model: 'OpenClaw', category: 'Clanker Center', updatedAt: Date.now(), sessionId: 's'}]};
      case 'sessions.groups.list':
        return {groups: [{name: 'Clanker Center', position: 0}]};
      case 'chat.history':
        return {sessionKey: key, sessionId: 's', messages, sessionInfo: {model: 'OpenClaw'}};
      case 'sessions.files.list':
        return {root: dir, files: [{path: dir + '/guide.md', kind: 'modified', missing: false}, {path: dir + '/wave.cpp', kind: 'read', missing: false}]};
      case 'progressCard.get':
        return {card: JSON.parse(readFileSync(join(dir, 'card.json'), 'utf8'))};
      default:
        return {};
    }
  }
}));
