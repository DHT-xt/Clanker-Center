import assert from 'node:assert/strict';
import {bridge} from '../gateway/bridge.mjs';
const key = 'agent:main:dashboard:model-fixture', id = 'model-fixture';
const sessions = [{key, agentId: 'main', sessionId: id, kind: 'direct', displayName: 'Model settings'}];
const models = [
  {id: 'gpt-demo', provider: 'openai', available: true, supportsFastMode: true, thinkingLevels: [{id: 'low', label: 'low'}]},
  {id: 'claude-demo', provider: 'anthropic', available: true, supportsFastMode: false, thinkingLevels: [{id:'high',label:'high'}, {id:'ultra',label:'ultra'}]},
  {id: 'hidden', provider: 'other', manualSelectionAllowed: false},
  {id: 'unavailable', provider: 'other', available: false}
];
let model = models[0], revision = 1, thinking = 'low', fast, release;
const events = [], calls = [];
const describe = () => ({key, sessionId: id, sessionModelRevision: String(revision), model: model.id, modelProvider: model.provider,
  modelDisplayName: model.id, thinkingLevel: thinking, thinkingLevels: model.thinkingLevels, effectiveFastMode: fast ?? false, fastMode: fast});
const {callbacks, command} = bridge({async request(method, args) {
  calls.push([method,args]);
  if (method === 'sessions.subscribe' || method === 'sessions.list') return {sessions};
  if (method === 'sessions.groups.list') return {groups: []};
  if (method === 'sessions.describe') return {session: describe()};
  if (method === 'models.list') return {models};
  if (method === 'chat.history') return {sessionKey: key, sessionId: id, sessionInfo: describe(), messages: []};
  if (method === 'sessions.patch') {
    assert.equal(args.key, key); assert.equal(args.expectedSessionId, id);
    if (args.fastMode === true) await new Promise(r => {release = r;});
    if ('fastMode' in args) fast = args.fastMode ?? undefined;
    if ('thinkingLevel' in args) thinking = args.thinkingLevel ?? '';
    if (args.model) { model = models.find(m => m.provider + '/' + m.id === args.model); thinking = ''; fast = undefined; }
    revision++;
    return {ok: true};
  }
  if (method === 'chat.send') { assert.equal(fast, true); return {runId: 'model-fixture-run'}; }
  return {};
}}, m => events.push(m));
const settings = () => events.findLast(e => e.type === 'chat-model-options');
const apply = (field,value) => command({op:'chat-model-update', key,id,field,value,revision:settings().revision});
const patches = () => calls.filter(([method]) => method === 'sessions.patch');
try {
  await callbacks.onHelloOk({auth:{scopes:['operator.read','operator.write']}});
  await command({op:'select',key});
  await command({op:'chat-model-options',key,id});
  assert.equal(settings().selected, 'openai/gpt-demo');
  assert.deepEqual(settings().models.map(m => m.id), ['openai/gpt-demo','anthropic/claude-demo','other/unavailable']);
  assert.equal(settings().ultrafast, false);
  await apply('model', 'other/unavailable');
  await apply('speed', 'ultrafast');
  assert.equal(patches().length, 0);
  const save = apply('speed','fast');
  for (let i=0; !release && i<100; i++) await new Promise(r => setImmediate(r));
  assert.ok(release);
  const send = command({op:'send',key,id,text:'test'});
  assert.equal(calls.some(([m]) => m === 'chat.send'), false);
  release();
  await Promise.all([save,send]);
  assert.equal(settings().fast, 'fast');
  await apply('model','anthropic/claude-demo');
  assert.equal(settings().selected,'anthropic/claude-demo');
  await apply('effort','ultra');
  assert.equal(settings().thinking,'ultra');
  await apply('speed','fast');
  assert.equal(patches().length,3);
  await apply('effort',null);
  assert.equal(patches().at(-1)[1].thinkingLevel,null);
  await command({op:'chat-model-update', key,id,field:'model',value:'openai/gpt-demo',revision:'stale'});
  assert.equal(patches().length,4);
  console.log('OK: scoped catalog, model, Ultra effort, Fast, unsupported options, save/send order and stale revision');
} finally { callbacks.onClose(); }
