// Opt-in integration test: requires the same AMD/NVIDIA/Intel + Gamescope + PipeWire stack as the UI.
import assert from 'node:assert/strict';
import {execFileSync, spawn} from 'node:child_process';
import {copyFileSync, chmodSync, mkdtempSync, readFileSync, readdirSync, rmSync} from 'node:fs';
import {join, resolve} from 'node:path';
import {appHost, previewBackend} from '../gateway/app.mjs';

assert.equal(previewBackend('safe', 'gamescope-x11', false), 'xvfb');
assert.equal(previewBackend('accelerated', 'gamescope-x11', true), 'xvfb');
assert.equal(previewBackend('accelerated', 'arbitrary-command', false), 'xvfb');
const desktopSockets = () => readdirSync('/tmp/.X11-unix').sort();
const desktop = desktopSockets(), dir = mkdtempSync('/tmp/clanker-gpu-'), file = join(dir, 'accelerated_probe');
const viewer = resolve(process.env.CLANKER_TEST_VIEWER || 'build/app_view');
copyFileSync(join(viewer, '..', 'accelerated_probe'), file);
chmodSync(file, 0o700);
const sleep = ms => new Promise(r => setTimeout(r, ms));
let pic, last, frames = 0;
const host = appHost(dir, e => {
  if (e.type !== 'page-frame') { last = e; return; }
  const b = readFileSync(e.path);
  rmSync(e.path);
  const w = b.readUInt32LE(8), h = b.readUInt32LE(12), at = 16 + (Math.floor(h/2) * w + Math.floor(w/2))*4;
  pic = [b[at+2], b[at+1], b[at]];
  frames++;
  host.ack();
}, viewer);
const until = async (name, condition, timeout = 8000) => {
  for (const end = Date.now() + timeout; Date.now() < end; await sleep(30)) {
    if (condition()) return;
    if (last?.type === 'page-error') break;
  }
  assert.fail(name + ': ' + JSON.stringify({last, pic, frames}));
};
const is = (...color) => pic?.every((v, i) => Math.abs(v - color[i]) < 22);
let monitor;
try {
  assert.equal(host.status(), '', 'accelerated backend prerequisites');
  for (const [i, backend] of (process.argv.slice(2).length ? process.argv.slice(2) : ['gamescope-x11', 'gamescope-wayland']).entries()) {
    pic = last = null; frames = 0;
    await host.open({path: file, id: i+1, w: 480, h: 320, scale: 1, mode: 'accelerated', backend});
    await until(backend + ' Vulkan frame', () => is(40,120,210));
    assert.deepEqual(desktopSockets(), desktop, 'preview must not touch the host X11 socket directory');
    const pulse = 'unix:' + join(dir, 'app-' + (i+1), 'a/native');
    let nonzero = false;
    monitor = spawn('/usr/bin/parec', ['-s', pulse, '-d', 'clanker_preview.monitor', '--raw', '--format=s16le', '--rate=48000', '--channels=2', '--latency-msec=30'],
        {stdio: ['ignore', 'pipe', 'ignore']});
    monitor.stdout.on('data', b => { if (b.some(v => v !== 0)) nonzero = true; });
    await until(backend + ' nonzero PCM', () => nonzero, 3000);
    const hostStreams = JSON.parse(execFileSync('/usr/bin/pactl', ['-f', 'json', 'list', 'sink-inputs'], {encoding: 'utf8'}));
    assert.ok(hostStreams.some(s => s.properties?.['media.name'] === 'Clanker Preview' && !s.corked), 'playback was routed to a host sink');
    const sources = execFileSync('/usr/bin/pactl', ['-s', pulse, 'list', 'short', 'sources'], {encoding: 'utf8'});
    assert.deepEqual(sources.trim().split('\n').map(s => s.split('\t')[1]), ['clanker_preview.monitor'], 'the private server exposes no host microphone');
    monitor.kill();
    monitor = null;
    for (const kind of ['move', 'down', 'up']) host.input({kind, x: 240, y: 160, button: 1});
    await until(backend + ' private click', () => is(220,80,38));
    host.input({kind: 'key', scan: 4}); host.input({kind: 'keyup', scan: 4}); // SDL_SCANCODE_A
    await until(backend + ' private keyboard', () => is(25,192,64));
    // SDL_SCANCODE_Q: exit normally and report the selected video and audio drivers.
    host.input({kind: 'key', scan: 20}); host.input({kind: 'keyup', scan: 20});
    while (!last?.type && host.running()) await sleep(30);
    await until(backend + ' exit', () => last?.type === 'page-error');
    assert.equal(last.reason, 'closed', last.detail);
    assert.match(last.detail, backend.endsWith('x11') ? /RENDER x11 \/ vulkan/ : /RENDER wayland \/ vulkan/);
    assert.match(last.detail, /AUDIO pulseaudio/);
    assert.match(last.detail, /GPU (?!.*llvmpipe)(?!.*lavapipe).+ TYPE [123]/i);
    console.log(backend, last.detail.split('\n').filter(s => /^(RENDER|GPU|AUDIO)/.test(s)).join('; '), frames + ' frames');
  }
} finally {
  monitor?.kill(); host.close(); rmSync(dir, {recursive: true, force: true});
}
