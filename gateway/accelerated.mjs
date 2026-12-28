// Trusted services for the opt-in preview. No host display, PipeWire or EIS socket is mounted into the guest.
import {spawn} from 'node:child_process';
import {existsSync, mkdirSync, readFileSync, readdirSync, realpathSync, statSync} from 'node:fs';
import {join} from 'node:path';

const programs = ['gamescope', 'Xwayland', 'pipewire', 'wireplumber', 'pipewire-pulse', 'pactl', 'parec', 'pacat'];
const delay = ms => new Promise(r => setTimeout(r, ms));
const hostRun = () => process.env.XDG_RUNTIME_DIR || '/run/user/' + process.getuid();
const socket = file => { try { return statSync(file).isSocket(); } catch { return false; } };
const read = file => { try { return readFileSync(file, 'utf8').trim(); } catch { return ''; } };

export function graphicsDevice() {
  let names;
  try { names = readdirSync('/sys/class/drm').filter(s => /^renderD\d+$/.test(s)); } catch { return null; }
  const cards = names.map(name => {
    const sys = '/sys/class/drm/' + name + '/device';
    try {
      const vendor = read(join(sys, 'vendor')).slice(2), id = read(join(sys, 'device')).slice(2);
      const pci = realpathSync(sys).split('/').at(-1);
      return {name, vendor, id, pci};
    } catch { return null; }
  }).filter(c => c && /^[a-f0-9]{4}$/.test(c.vendor) && /^[a-f0-9]{4}$/.test(c.id) && existsSync('/dev/dri/' + c.name));
  const card = cards.find(c => c.vendor === '10de') || cards[0];
  if (!card) return null;
  const nodes = ['/dev/dri/' + card.name];
  if (card.vendor === '10de') {
    const minor = /^Device Minor:\s*(\d+)/m.exec(read('/proc/driver/nvidia/gpus/' + card.pci + '/information'))?.[1];
    for (const n of ['/dev/nvidiactl', '/dev/nvidia-modeset', minor === undefined ? '/dev/nvidia0' : '/dev/nvidia' + minor])
      if (existsSync(n)) nodes.push(n);
  }
  const primary = readdirSync('/sys/class/drm/' + card.name + '/device/drm').find(n => /^card\d+$/.test(n));
  return {device: card.vendor + ':' + card.id, nodes, primary: primary && '/dev/dri/' + primary};
}

export function acceleratedStatus(viewer) {
  const missing = programs.filter(p => !existsSync('/usr/bin/' + p));
  if (!existsSync(viewer)) return 'Build the accelerated_view helper (PipeWire and libei development files).';
  if (missing.length) return 'Missing: ' + missing.join(', ');
  if (!graphicsDevice()) return 'No graphics render device found.';
  if (!socket(join(hostRun(), 'pipewire-0')) || !socket(join(hostRun(), 'pulse/native'))) return 'The desktop PipeWire and PulseAudio services are required.';
  return '';
}

export function gpuArgs(gpu) {
  return ['--ro-bind', '/sys', '/sys', ...gpu.nodes.flatMap(p => ['--dev-bind', p, p])];
}

export async function startAccelerated({app, viewer, system, files, alive, fail}) {
  let diagnostic = '';
  const addLog = data => { diagnostic = (diagnostic + data.toString().replace(/\x1b\[[0-9;]*m/g, '')).slice(-8000); };
  const spawnService = (cmd, args, env, stdio, label, watch = true) => {
    const child = spawn(cmd, args, {env, stdio, detached: true, cwd: app.folder});
    app.processes.push(child);
    child.stderr?.on('data', addLog);
    child.once('error', e => alive() && fail('accelerated-failed', label + ': ' + e.message + '\n' + diagnostic));
    if (watch) child.once('exit', code => alive() && fail('accelerated-failed', label + ' stopped (' + (code ?? 'signal') + ').\n' + diagnostic));
    return child;
  };
  async function until(look, what) {
    for (let i = 0; i < 220; ++i) {
      if (!alive()) return;
      const value = look();
      if (value) return value;
      await delay(25);
    }
    if (alive()) fail('accelerated-failed', what + '\n' + diagnostic);
  }
  const runtime = join(app.folder, 'r'), audio = join(app.folder, 'a'), frames = join(app.folder, 'frames');
  for (const folder of [runtime, audio, frames]) mkdirSync(folder, {mode: 0o700});
  const host = hostRun(), gpu = graphicsDevice();
  if (!gpu) return fail('accelerated-failed', 'No graphics render device found.');
  const clean = {PATH: '/usr/bin', LANG: process.env.LANG || 'C.UTF-8'};
  const audioEnv = {...clean, HOME: audio, XDG_RUNTIME_DIR: audio, PIPEWIRE_RUNTIME_DIR: audio, PULSE_RUNTIME_PATH: audio, XDG_STATE_HOME: audio};
  const pulse = join(audio, 'native');
  spawnService('/usr/bin/pipewire', [], audioEnv, ['ignore', 'ignore', 'pipe'], 'Private PipeWire');
  if (!await until(() => socket(join(audio, 'pipewire-0')), 'Private PipeWire socket not ready.')) return;
  spawnService('/usr/bin/wireplumber', ['--profile=policy'], audioEnv, ['ignore', 'ignore', 'pipe'], 'Private audio policy');
  spawnService('/usr/bin/pipewire-pulse', [], audioEnv, ['ignore', 'ignore', 'pipe'], 'Private PulseAudio');
  if (!await until(() => socket(pulse), 'Private PulseAudio socket not ready.')) return;
  const sink = await new Promise(resolve => {
    const child = spawnService('/usr/bin/pactl', ['-s', 'unix:' + pulse, 'load-module', 'module-null-sink',
      'sink_name=clanker_preview', 'sink_properties=device.description=ClankerPreview'], audioEnv, ['ignore', 'ignore', 'pipe'], 'Private audio sink', false);
    child.once('close', code => resolve(code === 0));
  });
  if (!alive()) return;
  if (!sink) return fail('accelerated-failed', 'Could not create the private playback sink.\n' + diagnostic);
  const pcm = ['--raw', '--format=s16le', '--rate=48000', '--channels=2', '--latency-msec=30'];
  const capture = spawnService('/usr/bin/parec', ['-s', 'unix:' + pulse, '-d', 'clanker_preview.monitor', ...pcm], audioEnv,
    ['ignore', 'pipe', 'pipe'], 'Preview audio capture');
  const playback = spawnService('/usr/bin/pacat', ['-s', 'unix:' + join(host, 'pulse/native'), '--playback', '--stream-name=Clanker Preview', ...pcm],
    {...clean, HOME: process.env.HOME || audio, XDG_RUNTIME_DIR: host}, ['pipe', 'ignore', 'pipe'], 'Preview audio output');
  playback.stdin.on('error', () => {});
  capture.stdout.pipe(playback.stdin);

  const border = (v, lo, hi) => Math.min(hi, Math.max(lo, Math.round((v || lo) / 2) * 2));
  const w = app.natural ? 1280 : border(app.w * app.scale, 320, 1920), h = app.natural ? 720 : border(app.h * app.scale, 240, 1080);
  const screen = spawnService('/usr/bin/bwrap', [
    ...system(files, false), ...gpuArgs(gpu), ...(gpu.primary ? ['--dev-bind', gpu.primary, gpu.primary] : []), '--bind', runtime, '/run/preview', '--dir', '/run/host-pipewire',
    '--ro-bind', join(host, 'pipewire-0'), '/run/host-pipewire/pipewire-0',
    '--setenv', 'XDG_RUNTIME_DIR', '/run/preview', '--setenv', 'HOME', '/run/preview',
    '--setenv', 'PIPEWIRE_RUNTIME_DIR', '/run/host-pipewire', '--unsetenv', 'DISPLAY',
    '--', '/usr/bin/gamescope', '--backend', 'headless', '--expose-wayland', '--force-composition',
    '--prefer-vk-device', gpu.device, '-W', String(w), '-H', String(h), '-w', String(w), '-h', String(h), '-r', '60',
    '--', '/usr/bin/sleep', 'infinity'
  ], clean, ['ignore', 'ignore', 'pipe'], 'Gamescope');
  let node = '', wayland = '';
  screen.stderr.on('data', () => {
    node ||= /stream available on node ID: (\d+)/.exec(diagnostic)?.[1] || '';
    wayland ||= /Running compositor on wayland display '(gamescope-\d+)'/.exec(diagnostic)?.[1] || '';
  });
  // Only paths created in this private namespace may be used for guest display or EIS input.
  const display = await until(() => {
    if (!node || !wayland || !socket(join(runtime, wayland)) || !socket(join(runtime, wayland + '-ei'))) return '';
    const x = readdirSync(files.socket).find(n => /^X\d+$/.test(n) && socket(join(files.socket, n)));
    return x && ':' + x.slice(1);
  }, 'Gamescope did not advertise a private display, capture stream and input seat.');
  if (!display || !alive()) return;
  const seat = join(runtime, wayland + '-ei');
  const view = spawnService(viewer, [node, seat, join(frames, 'g-')],
    {...clean, XDG_RUNTIME_DIR: host, PIPEWIRE_RUNTIME_DIR: host}, ['pipe', 'pipe', 'pipe'], 'Accelerated viewer', false);
  return {view, display, wayland: join(runtime, wayland), pulse, gpu, log: () => diagnostic};
}
