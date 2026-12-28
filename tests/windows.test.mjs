// Runs a real Windows program (tests/fixtures/window.c, built into build/window.exe) in both kinds of preview.
import assert from 'node:assert/strict';
import {existsSync} from 'node:fs';
import {copyFile, mkdir, mkdtemp, readFile, rm, writeFile} from 'node:fs/promises';
import {createServer} from 'node:net';
import {tmpdir} from 'node:os';
import {join} from 'node:path';

import {appHost, programKind, projectFolder} from '../gateway/app.mjs';
import {programPaths} from '../gateway/bridge.mjs';
import {windowsKind} from '../gateway/windows.mjs';

assert.ok(existsSync('build/window.exe'), 'build tests/fixtures/window.c first');
assert.deepEqual(programPaths('Run `/a/Game.exe`, `Build/Game.x86_64`; see `notes.txt` or `*.exe`', '/r'), ['/a/Game.exe', '/r/Build/Game.x86_64']);
assert.equal(windowsKind(Buffer.from('MZ')), '');
const dir = await mkdtemp(join(tmpdir(), 'clanker-exe-')), project = join(dir, 'My game');
await mkdir(project);
await writeFile(join(dir, 'outside.txt'), 'SECRET');
const exe = join(project, 'Game.exe');
await copyFile('build/window.exe', exe);
await writeFile(join(project, 'fake.exe'), 'not a program');
assert.equal(await programKind(exe), 'windows');
assert.equal(await programKind(join(project, 'fake.exe')), '');
assert.equal(await projectFolder(exe, 'windows'), project);
assert.equal(await projectFolder('/data/Game/Shooter/Binaries/Win64/Shooter.exe', 'windows'), '/data/Game');
const server = createServer(s => s.end()).listen(0, '127.0.0.1');
await new Promise(r => server.once('listening', r));
await writeFile(join(project, 'port.txt'), String(server.address().port));
const events = [];
let last;
const host = appHost(dir, e => {
  events.push(e);
  if (e.type === 'page-frame') readFile(e.path).then(b => {
    const w = b.readUInt32LE(8), p = 16 + ((b.readUInt32LE(12) >> 1) * w + (w >> 1)) * 4;
    last = [b[p + 2], b[p + 1], b[p]].join();
  }, () => {}).finally(() => host.ack());
});
const until = async (what, f, ms) => {
  for (const end = Date.now() + ms; Date.now() < end; await new Promise(r => setTimeout(r, 20))) if (f()) return;
  throw Error(`timeout: ${what} ${last} ${JSON.stringify(events.filter(e => e.type !== 'page-frame').slice(-4))}`);
};
const red = () => /^25[0-5],[0-5],[0-5]$/.test(last), green = () => /^[0-5],25[0-5],[0-5]$/.test(last);
try {
  for (const [mode, backend] of [['safe', ''], ['accelerated', 'gamescope-x11']]) {
    if (process.argv[2] && process.argv[2] !== mode) continue;
    if (mode === 'accelerated' && host.status()) { console.log('skipped:', host.status()); continue; }
    last = '';
    const start = Date.now();
    await host.open({path: exe, id: mode, mode, backend, w: 640, h: 480, scale: 1});
    await until(mode + ' window', red, 60000);
    console.log(mode, 'window after', Date.now() - start, 'ms');
    for (const kind of ['move', 'down', 'up']) host.input({kind, x: 320, y: 240, button: 1});
    await until(mode + ' click', green, 5000);
    for (const kind of ['down', 'up']) host.input({kind, x: 320, y: 240, button: 1});
    await until(mode + ' end', () => events.some(e => e.job === mode && e.type === 'page-error'), 8000);
    const report = /REPORT (.*)/.exec(events.find(e => e.job === mode && e.type === 'page-error').detail)?.[1];
    console.log(mode, report);
    assert.match(report, /^d3d=1 write=1 outside=0 port=1 net=0/);
    assert.ok(!existsSync(join(project, 'made.txt')), 'the real folder stays untouched');
    host.close();
  }
  console.log('OK: Windows programs open, draw with Direct3D, take clicks and stay inside the sandbox');
} finally {
  host.close();
  server.close();
  await new Promise(r => setTimeout(r, 300));
  await rm(dir, {recursive: true, force: true});
}
process.exit(0);
