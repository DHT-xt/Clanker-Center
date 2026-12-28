// The real helper, Anki and Chromium with a simulated Gateway, for tests/anki_ui.cpp. Nothing reaches OpenClaw.
import {main} from '../gateway/bridge.mjs';

const chats = new Map([['agent:main:dashboard:other', {title: 'Wave report', messages: [
  {role: 'user', content: 'Tell me about waves', __openclaw: {id: 'u'}},
  {role: 'assistant', content: 'Waves carry **energy** and not matter. The water only moves in small circles while the shape travels on, which is why a cork stays almost where it was.\n\n- Long waves travel faster.\n- Short waves fade sooner.\n\n| Kind | Speed |\n|---|---|\n| Deep | fast |\n| Shallow | slow |', __openclaw: {id: 'a'}}
]}]]);
let n = 0;
await main(async callbacks => ({
  start: () => callbacks.onHelloOk({auth: {scopes: ['operator.read', 'operator.write']}}),
  stop() {},
  async request(method, p) {
    const chat = chats.get(p?.key ?? p?.sessionKey);
    switch (method) {
      case 'sessions.subscribe':
      case 'sessions.list':
        return {sessions: [...chats].map(([key, c]) => ({key, kind: 'direct', displayName: c.title, agentId: 'main', model: 'Test model', updatedAt: Date.now(), sessionId: 's' + key.length}))};
      case 'sessions.create':
        chats.set(p.key, {title: p.displayName ?? 'New conversation', messages: []});
        return {key: p.key};
      case 'chat.history':
        return {sessionKey: p.sessionKey, sessionId: 's' + p.sessionKey.length, messages: chat.messages, sessionInfo: {model: 'Test model'}};
      case 'chat.send':
        chat.messages.push({role: 'user', content: p.message, __openclaw: {id: 'q' + ++n}},
                           {role: 'assistant', content: 'This sign is read **he**. It is the same in hiragana and katakana, and as a particle it is read *e*.', __openclaw: {id: 'r' + n}});
        setTimeout(() => callbacks.onEvent({event: 'chat', payload: {sessionKey: p.sessionKey, runId: p.idempotencyKey, state: 'final'}}), 50);
        return {runId: p.idempotencyKey, status: 'started'};
      default:
        return {};
    }
  }
}));
