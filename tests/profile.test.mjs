// The person's name and picture, what goes to OpenClaw and when, and that nothing personal can reach Git.
import assert from 'node:assert/strict';
import {execFileSync, spawnSync} from 'node:child_process';
import {existsSync, mkdirSync, mkdtempSync, readdirSync, readFileSync, rmSync, statSync, writeFileSync} from 'node:fs';
import {homedir, tmpdir} from 'node:os';
import {dirname, join} from 'node:path';

import {describe, gitState, privateFolder, profileHost} from '../gateway/profile.mjs';
import {rosterHost, sectionOrder} from '../gateway/roster.mjs';

// This project: ignored, nothing tracked, nothing in history, and a forced add is refused by the hook.
assert.ok(!process.env.CLANKER_PRIVATE && privateFolder() === join(process.cwd(), 'private'));
assert.equal(await gitState(privateFolder()), 'safe');
assert.equal(execFileSync('git', ['log', '--all', '--format=%h', '--', 'private', 'face-*'], {encoding: 'utf8'}), '');
// No tracked file names a place on this computer: the home folder, or the folder that holds this project.
for (const place of [homedir(), dirname(process.cwd())]) if (!['/', tmpdir()].includes(place))
  assert.equal(spawnSync('git', ['grep', '-IlF', '-e', place, '--', '.', ':!vendor'], {encoding: 'utf8'}).stdout, '', `a tracked file names ${place}`);
const work = mkdtempSync(join(tmpdir(), 'clanker-profile-')), git = (...a) => spawnSync('git', ['-C', work, '-c', 'user.name=t', '-c', 'user.email=t@example.com', ...a], {encoding: 'utf8'});
git('init', '-q');
mkdirSync(join(work, 'tools'));
writeFileSync(join(work, 'tools/protect-private.sh'), readFileSync('tools/protect-private.sh'));
execFileSync('sh', [join(work, 'tools/protect-private.sh')]);
const folder = join(work, 'private'), picture = join(work, 'me.png'), other = join(work, 'other.png');
for (const [path, color] of [[picture, 'red'], [other, 'blue']]) execFileSync('ffmpeg', ['-v', 'error', '-f', 'lavfi', '-i', `color=${color}:s=640x400`, '-frames:v', '1', path]);
let online = true, fail = false;
const calls = [], events = [];
const make = () => profileHost({folder, out: e => events.push(e), online: () => online, picture: async () => readFileSync(other), call: async (m, p) => {
  if (m === 'users.self') return {profile: {id: 'me', hasAvatar: true, updatedAt: 1}};
  if (fail) throw Error('busy');
  calls.push([m, p]);
}});
let own = make();
const last = () => events.at(-1), run = async m => (await own.command(m), last());
assert.equal((await run({op: 'profile'})).name, '');
assert.ok(!existsSync(folder)); // Looking creates nothing.
let e = await run({op: 'profile-name', value: '  Nina   T '});
assert.deepEqual([e.name, calls.length, e.syncName, e.git], ['Nina T', 0, false, 'safe']); // Off: OpenClaw is not touched. The folder ignores itself.
assert.deepEqual([statSync(folder).mode & 0o777, statSync(join(folder, 'profile.json')).mode & 0o777], [0o700, 0o600]);
e = await run({op: 'profile-sync', what: 'name', on: true});
assert.deepEqual(calls.pop(), ['users.setDisplayName', {profileId: 'me', displayName: 'Nina T'}]);
e = await run({op: 'profile-photo', path: picture});
assert.ok(e.photo.startsWith(folder) && calls.length === 0 && existsSync(e.photo));
await run({op: 'profile-sync', what: 'photo', on: true});
assert.equal(calls.at(-1)[0], 'users.setAvatar');
assert.deepEqual(Buffer.from(calls.pop()[1].avatarBase64, 'base64'), readFileSync(e.photo));
assert.equal(readdirSync(folder).filter(n => n.startsWith('openclaw-photo-')).length, 1); // The replaced one is kept.
await run({op: 'profile-photo', path: join(work, 'tools/protect-private.sh')});
assert.equal(last().note, 'That file is not a picture.');
assert.equal(last().photo, e.photo);
// Offline or refused: kept here and sent later, once.
online = false;
e = await run({op: 'profile-name', value: 'Mika'});
assert.deepEqual([e.unsent, calls.length], [['name'], 0]);
own = make(); // After a restart
online = true, fail = true;
await own.flush();
assert.deepEqual(last().unsent, ['name']);
fail = false;
await own.flush();
assert.deepEqual([last().unsent, calls.map(c => c[1].displayName)], [[], ['Mika']]);
await run({op: 'profile-sync', what: 'name', on: false});
await run({op: 'profile-name', value: 'Only here'});
await run({op: 'profile-photo', path: ''});
assert.deepEqual([calls.length, last().photo, last().name], [1, '', 'Only here']);
// Git: ignored normally, refused by force.
git('add', '-A');
assert.ok(!git('ls-files').stdout.includes('private/'));
git('add', '-f', 'private/profile.json');
assert.equal(await gitState(folder), 'exposed');
const commit = git('commit', '-m', 'x');
assert.ok(commit.status !== 0 && commit.stderr.includes('private/ must never be committed'));
git('reset', '-q');
git('rm', '-r', '-q', '--cached', '.');
writeFileSync(join(work, 'face-me-0123456789abcdef'), 'x');
git('add', '-f', 'face-me-0123456789abcdef');
assert.ok(git('commit', '-m', 'x').status !== 0); // A portrait is refused as well.
rmSync(work, {recursive: true});

// Connections: what is there, how, and no secrets.
const groups = describe({online: true, address: '127.0.0.1:18789', signin: 'token', ping: 3, hello: {server: {version: '1'}, auth: {scopes: ['operator.read'], deviceToken: 'SECRET-A'}}, anki: '',
  models: {models: [{provider: 'openai', id: 'a'}, {provider: 'anthropic', id: 'b'}, {provider: 'llama-cpp', id: 'c', local: true}]},
  auth: {providers: [{provider: 'openai', status: 'ok', usage: {plan: 'plus'}, profiles: [{profileId: 'openai:me@example.com', type: 'oauth', status: 'ok'}, {profileId: 'openai:default', type: 'api_key', status: 'ok', key: 'SECRET-B'}]}, {provider: 'claude-cli', status: 'ok', profiles: [], nativeAuth: {kind: 'subscription', plan: 'Pro'}}, {provider: 'xai', status: 'expired', profiles: [{profileId: 'xai:default', type: 'token', status: 'expired'}]}]},
  nodes: {nodes: [{displayName: 'pc', connected: false}]}, people: [{connectionId: 'x', clientId: 'openclaw-control-ui'}, {connectionId: 'y', clientId: 'openclaw-control-ui'}], channels: {channelLabels: {telegram: 'Telegram'}, channelAccounts: {telegram: [{accountId: 'default', connected: true}]}}});
const all = JSON.stringify(groups), rows = Object.fromEntries(groups.map(g => [g.title, g.rows.map(r => `${r.name}|${r.how}|${r.state}`)]));
assert.ok(!all.includes('SECRET'));
assert.deepEqual(rows['AI accounts'], ['OpenAI|Signed in with your account, Plus plan|on', 'Anthropic|Your Pro plan, through the Claude app on this computer|on', 'llama.cpp|Runs on this computer, no account needed|on']);
assert.deepEqual(rows['Direct AI connections'], ['OpenAI|Direct API key|on', 'xAI|Access token: expired|warn']);
assert.ok(rows['Services in OpenClaw'].includes('Telegram|Connected|on') && rows['Windows and devices'].includes('OpenClaw in the browser|Open 2 times|on'));
assert.equal(describe({online: false, hello: {}}).length, 1);

// The order of groups: one moves, all go back in, sections this app does not know stay.
const saved = {groups: [{name: 'A', position: 0}, {name: 'B', position: 1}, {name: 'New', position: 2}], sectionOrder: ['category:A', 'ungrouped', 'catalog:codex', 'category:B', 'groups', 'work']};
assert.deepEqual(sectionOrder(saved), ['category:A', 'category:New', 'ungrouped', 'category:B', 'groups', 'work']);
const put = [], cast = rosterHost({out() {}, dir: work, call: async (m, p) => m === 'sessions.groups.list' ? saved : put.push([m, p])});
const order = async (name, before) => (await cast.group({action: 'order', name, before}, []), put.at(-1)[1]);
assert.deepEqual(await order('category:B', 'category:A'), {names: ['B', 'A', 'New'], sectionOrder: ['category:B', 'category:A', 'category:New', 'ungrouped', 'catalog:codex', 'groups', 'work']});
assert.deepEqual((await order('category:A', '')).names, ['New', 'B', 'A']);
assert.equal((await order('ungrouped', 'category:A')).sectionOrder[0], 'ungrouped');
await assert.rejects(cast.group({action: 'order', name: 'pinned', before: ''}, []));
console.log('OK: private folder, name and picture, sending to OpenClaw, connections without secrets, order of groups');
