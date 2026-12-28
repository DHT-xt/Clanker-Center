// Windows programs, run by the system's Wine inside the same sandbox as every other program.
// A Windows folder takes many seconds to set up, so one clean copy is prepared once and kept. Each run sees it
// through a layer in memory: programs start quickly and nothing they install or change is left behind.
import {spawn} from 'node:child_process';
import {existsSync, readdirSync} from 'node:fs';
import {copyFile, mkdir, rename, rm, stat} from 'node:fs/promises';
import {homedir} from 'node:os';
import {join} from 'node:path';

export const wine = '/usr/bin/wine';
const data = () => join(process.env.XDG_DATA_HOME || join(homedir(), '.local/share'), 'clanker-center');
const quiet = 'winemenubuilder.exe=;mscoree=;mshtml=';

// 'windows' for a program with a window; '' for libraries and command-line tools.
export function windowsKind(head) {
  if (head.length < 64 || head.toString('latin1', 0, 2) !== 'MZ') return '';
  const at = head.readUInt32LE(60);
  if (at + 94 > head.length || head.toString('latin1', at, at + 4) !== 'PE\0\0') return '';
  const library = head.readUInt16LE(at + 22) & 0x2000, graphical = head.readUInt16LE(at + 92) === 2;
  return graphical && !library ? 'windows' : '';
}
// DXVK turns Direct3D into Vulkan. The copy that comes with an installed GE-Proton is used when there is one.
function dxvk() {
  for (const base of ['.local/share/Steam', '.steam/root', '.steam/steam'].map(p => join(homedir(), p, 'compatibilitytools.d'))) {
    let names = [];
    try { names = readdirSync(base); } catch { continue; }
    for (const name of names.filter(n => /^GE-Proton/.test(n)).sort((a, b) => b.localeCompare(a, 'en', {numeric: true}))) {
      const path = join(base, name, 'files/lib/wine/dxvk');
      if (existsSync(join(path, 'x86_64-windows/d3d11.dll'))) return path;
    }
  }
  return '';
}
const direct = ['d3d8', 'd3d9', 'd3d10core', 'd3d11', 'dxgi'];
let preparing = null;
async function prepare(system) {
  const version = (await stat('/usr/share/wine/wine.inf').catch(() => null) ?? await stat(wine)).mtimeMs;
  const target = join(data(), 'wine-' + Math.round(version / 1000));
  if (existsSync(join(target, 'system.reg'))) return target;
  const draft = target + '.new';
  await rm(draft, {recursive: true, force: true});
  await mkdir(draft, {recursive: true, mode: 0o700});
  let log = '';
  await new Promise((done, fail) => {
    const child = spawn('/usr/bin/bwrap', [
      ...system, '--dir', '/home/app', '--bind', draft, '/home/app/.wine', '--setenv', 'HOME', '/home/app', '--setenv', 'USER', 'app', '--setenv', 'WINEPREFIX', '/home/app/.wine',
      '--setenv', 'WINEDLLOVERRIDES', quiet, '--setenv', 'WINEDEBUG', '-all', '--unsetenv', 'DISPLAY', '--', '/bin/sh', '-c', 'wineboot -i && wineserver -w'
    ], {stdio: ['ignore', 'pipe', 'pipe']});
    for (const s of [child.stdout, child.stderr]) s.on('data', d => log = (log + d).slice(-3000));
    const timer = setTimeout(() => child.kill('SIGKILL'), 180000);
    child.once('error', fail);
    child.once('close', code => (clearTimeout(timer), code ? fail(Error('Wine could not prepare its Windows folder.\n' + log)) : done()));
  });
  const from = dxvk();
  if (from)
    for (const [arch, folder] of [['x86_64-windows', 'system32'], ['i386-windows', 'syswow64']])
      for (const name of direct) // Under its own folder: only accelerated runs put these in place.
        if (existsSync(join(from, arch, name + '.dll'))) {
          await mkdir(join(draft, 'dxvk', folder), {recursive: true});
          await copyFile(join(from, arch, name + '.dll'), join(draft, 'dxvk', folder, name + '.dll'));
        }
  await rm(target, {recursive: true, force: true});
  await rename(draft, target);
  return target;
}
export function windowsFolder(system) {
  return preparing ??= prepare(system).finally(() => preparing = null);
}
export function windowsArgs(prefix, accelerated) {
  const fast = accelerated && existsSync(join(prefix, 'dxvk/system32/d3d11.dll'));
  const args = ['--overlay-src', prefix, '--tmp-overlay', '/home/app/.wine', '--setenv', 'WINEPREFIX', '/home/app/.wine', '--setenv', 'WINEDEBUG', '-all,err+module'];
  args.push('--setenv', 'WINEDLLOVERRIDES', quiet + (fast ? ';' + direct.join(',') + '=n,b' : ''), '--setenv', 'DXVK_LOG_LEVEL', 'none', '--setenv', 'DXVK_LOG_PATH', 'none');
  if (fast)
    for (const folder of ['system32', 'syswow64'])
      for (const name of direct) {
        const file = join(prefix, 'dxvk', folder, name + '.dll');
        if (existsSync(file)) args.push('--ro-bind', file, `/home/app/.wine/drive_c/windows/${folder}/${name}.dll`);
      }
  // Meant for Linux programs; a Windows build of SDL or Qt would look for drivers it does not have.
  for (const name of ['SDL_VIDEODRIVER', 'SDL_VIDEO_DRIVER', 'SDL_AUDIODRIVER', 'QT_QPA_PLATFORM', 'GDK_BACKEND']) args.push('--unsetenv', name);
  return args;
}
