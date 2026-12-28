// Runs one desktop program (Qt, GTK, SDL and other X11 toolkits) on an invisible screen and streams it.
// Three separate sandboxes share a private socket: the X server, our small window manager and the program.
// The program has no network, no sound, no devices and an empty home. It sees its own project folder, and
// whatever it writes there goes to memory and disappears when it closes. On request it can also read the
// person's files, still without network and with keys, browser profiles and tokens hidden.
import {spawn} from 'node:child_process';
import {existsSync, mkdirSync, rmSync, writeFileSync} from 'node:fs';
import {open, readdir, readFile, realpath, stat} from 'node:fs/promises';
import {homedir} from 'node:os';
import {basename, dirname, extname, join, sep} from 'node:path';
import {fileURLToPath} from 'node:url';
import {acceleratedStatus, gpuArgs, startAccelerated} from './accelerated.mjs';
import {windowsArgs, windowsFolder, windowsKind, wine} from './windows.mjs';

export function previewBackend(mode, backend, alone) {
  return mode === 'accelerated' && !alone && ['gamescope-x11', 'gamescope-wayland'].includes(backend) ? backend : 'xvfb';
}

const here = dirname(fileURLToPath(import.meta.url));
const toolkits = /^\s*(?:from|import)\s+(?:PySide[26]|PyQt[56]|tkinter|customtkinter|gi|wx|kivy|pygame|pyglet|arcade|dearpygui|glfw|sdl2|sdl3|ursina|raylib|pyray|flet|toga)\b/m;
const starts = /__main__|\bQ(?:Gui)?Application\s*\(|\bmainloop\s*\(|\.exec_?\s*\(|\bGtk\.(?:main|Application)|\.run\s*\(|\bdisplay\.set_mode\s*\(/;
const libraries = /lib(?:Qt[56](?:Gui|Widgets|Quick)|gtk-[34]|gtk-x11|SDL2|SDL3|SDL-1|X11|xcb|glfw|wayland-client|wx_gtk|fltk|raylib|sfml-window|GLX|vulkan)[\w.-]*\.so|UnityPlayer\.so/;
const known = new Map();
async function inspect(path, info) {
  const ext = extname(path).toLowerCase();
  if (['.py', '.pyw', '.exe', ''].includes(ext) || info.mode & 0o111) {
    const file = await open(path);
    try {
      const head = Buffer.alloc(Math.min(info.size, 262144));
      await file.read(head, 0, head.length, 0);
      if (head.subarray(0, 4).toString('latin1') === '\x7fELF') {
        if (!(info.mode & 0o111) || /\.so(\.|$)/.test(basename(path))) return '';
        const step = 4194304, chunk = Buffer.alloc(step + 128);
        for (let at = 0; at < Math.min(info.size, 402653184); at += step) {
          const {bytesRead} = await file.read(chunk, 0, chunk.length, at);
          if (libraries.test(chunk.toString('latin1', 0, bytesRead))) return 'binary';
        }
        return '';
      }
      if (ext === '.exe') return windowsKind(head);
      const text = head.toString('utf8');
      if ((['.py', '.pyw'].includes(ext) || /^#!.*\bpython/.test(text)) && toolkits.test(text) && starts.test(text)) return 'python';
    } finally {
      await file.close();
    }
  }
  if (ext === '.qml') return 'qml';
  if (ext === '.ui') return /<ui\s+version=/.test((await readFile(path, 'utf8')).slice(0, 2000)) ? 'designer' : '';
  return '';
}
// Which kind of program a file is, or '' when it is not something with a window.
export async function programKind(path) {
  const info = await stat(path).catch(() => null);
  if (!info?.isFile() || !info.size) return '';
  const old = known.get(path);
  if (old?.mtime === info.mtimeMs && old.size === info.size && old.mode === info.mode) return old.kind;
  const kind = await inspect(path, info).catch(() => '');
  known.set(path, {mtime: info.mtimeMs, size: info.size, mode: info.mode, kind});
  return kind;
}
// Folders too general to hand to a program: the root, a drive, the home folder or anything above it.
export function broad(folder, home = homedir()) {
  return folder.split(sep).filter(Boolean).length < 2 || folder === home || (home + sep).startsWith(folder + sep) ||
      ['Desktop', 'Downloads', 'Documents', '.config', '.local', '.ssh', '.cache'].some(n => folder === join(home, n)) || folder.startsWith('/tmp/.') ;
}
const markers = /^(\.git|CMakeLists\.txt|pyproject\.toml|requirements\.txt|setup\.py|meson\.build|package\.json|Cargo\.toml|\.venv|.+\.(pro|qmlproject|sln))$/;
export async function projectFolder(path, kind = '') {
  const folder = dirname(path);
  if (broad(folder)) return null;
  if (kind === 'windows') { // A finished program, often from elsewhere: its own folder, not the repository around it.
    const unreal = folder.replace(/\/[^/]+\/Binaries\/Win(?:64|32)$/, '');
    return broad(unreal) ? folder : unreal;
  }
  for (let at = folder, i = 0; i < 5 && !broad(at); at = dirname(at), ++i)
    if ((await readdir(at).catch(() => [])).some(n => markers.test(n))) return at;
  return folder;
}
export function xvfbPath() {
  return [
    process.env.CLANKER_XVFB, '/usr/bin/Xvfb', join(process.env.XDG_DATA_HOME || join(homedir(), '.local/share'), 'clanker-center/xvfb/Xvfb')
  ].find(p => p && existsSync(p));
}
function system(files, software = true) {
  const args = [
    '--unshare-all', '--die-with-parent', '--new-session', '--clearenv', '--cap-drop', 'ALL', '--hostname', 'preview', '--ro-bind', '/usr', '/usr', '--symlink', 'usr/lib', '/lib',
    '--symlink', 'usr/lib', '/lib64', '--symlink', 'usr/bin', '/bin', '--symlink', 'usr/bin', '/sbin', '--proc', '/proc',
    '--dev', '/dev', '--tmpfs', '/tmp', '--bind', files.socket, '/tmp/.X11-unix', '--ro-bind', files.passwd, '/etc/passwd', '--ro-bind', files.group, '/etc/group',
    '--setenv', 'PATH', '/usr/bin', '--setenv', 'DISPLAY', ':1', '--setenv', 'LANG', process.env.LANG || 'C.UTF-8'
  ];
  if (software) args.push('--setenv', 'LIBGL_ALWAYS_SOFTWARE', '1', '--setenv', '__GLX_VENDOR_LIBRARY_NAME', 'mesa',
    '--setenv', '__EGL_VENDOR_LIBRARY_FILENAMES', '/usr/share/glvnd/egl_vendor.d/50_mesa.json');
  for (const name of ['ld.so.cache', 'ld.so.conf', 'ld.so.conf.d', 'fonts', 'localtime', 'locale.conf', 'gtk-3.0', 'gtk-4.0', 'xdg', 'python', 'java-openjdk'])
    args.push('--ro-bind-try', '/etc/' + name, '/etc/' + name);
  return args;
}
// systemd keeps a runaway program from taking the whole computer. Without it the sandbox still applies.
function limited(command, args) {
  const uid = process.getuid();
  if (!existsSync('/usr/bin/systemd-run') || !existsSync(`/run/user/${uid}/systemd/private`)) return [command, args];
  return ['/usr/bin/systemd-run', ['--user', '--scope', '--quiet', '--collect', '-p', 'MemoryMax=4G', '-p', 'MemorySwapMax=0', '-p', 'TasksMax=600', '-p', 'CPUQuota=600%', '--', command, ...args]];
}
const secrets = [
  '.ssh', '.gnupg', '.openclaw', '.mozilla', '.config/chromium', '.config/google-chrome', '.config/BraveSoftware', '.config/discord', '.config/Bitwarden',
  '.config/1Password', '.config/gh', '.config/rclone', '.claude', '.codex', '.aws', '.azure', '.kube', '.docker', '.password-store', '.pki', '.thunderbird',
  '.local/share/keyrings', '.local/share/kwalletd', '.cache'
];
async function launch(path, kind, root, files, overlay, reads) {
  const accel = files.accel, video = accel && files.backend === 'gamescope-wayland' ? 'wayland' : 'x11';
  const args = system(files, !accel), exec = [];
  args.push(
      '--dir', '/home/app', '--dir', '/run/user/app', '--chmod', '0700', '/run/user/app', '--setenv', 'HOME', '/home/app', '--setenv', 'USER', 'app',
      '--setenv', 'XDG_RUNTIME_DIR', '/run/user/app', '--setenv', 'XDG_SESSION_TYPE', video, '--setenv', 'QT_QPA_PLATFORM', video === 'wayland' ? 'wayland' : 'xcb',
      '--setenv', 'GDK_BACKEND', video, '--setenv', 'SDL_VIDEODRIVER', video, '--setenv', 'SDL_VIDEO_DRIVER', video, '--setenv', 'SDL_AUDIODRIVER', accel ? 'pulseaudio' : 'dummy',
      '--setenv', 'GTK_USE_PORTAL', '0', '--setenv', 'NO_AT_BRIDGE', '1', '--setenv', 'GTK_A11Y', 'none', '--setenv', 'PYTHONUNBUFFERED', '1', '--setenv', 'PYTHONDONTWRITEBYTECODE', '1', '--setenv', 'APPIMAGE_EXTRACT_AND_RUN', '1');
  if (accel) {
    args.push(...gpuArgs(accel.gpu), '--setenv', 'DISPLAY', accel.display,
      '--ro-bind', accel.pulse, '/run/user/app/pulse-preview', '--setenv', 'PULSE_SERVER', 'unix:/run/user/app/pulse-preview',
      '--setenv', 'PULSE_SINK', 'clanker_preview');
    if (video === 'wayland') args.push('--ro-bind', accel.wayland, '/run/user/app/wayland-preview', '--setenv', 'WAYLAND_DISPLAY', 'wayland-preview');
  }
  const layer = folder => args.push(...overlay ? ['--overlay-src', folder, '--tmp-overlay', folder] : ['--ro-bind', folder, folder]);
  if (reads) {
    const home = homedir(), drive = sep + path.split(sep)[1];
    layer(home);
    if (!['/home', '/root', '/usr', '/tmp', '/run', '/etc', '/var', '/opt', '/boot', '/proc', '/sys', '/dev'].includes(drive)) layer(drive);
    for (const name of secrets) // The project folder is added back on top, even inside one of these.
      if (existsSync(join(home, name))) args.push('--tmpfs', join(home, name));
    for (const name of ['.netrc', '.git-credentials', '.npmrc', '.pypirc', '.claude.json', '.zsh_history', '.bash_history'])
      if (existsSync(join(home, name))) args.push('--ro-bind', '/dev/null', join(home, name));
    args.push('--setenv', 'HOME', home);
  }
  if (root) layer(root);
  else args.push('--ro-bind', path, path);
  if (kind === 'python') {
    let python = '/usr/bin/python3';
    for (const name of root ? ['.venv', 'venv'] : []) {
      const candidate = join(root, name, 'bin/python'), real = await realpath(candidate).catch(() => '');
      if (!real) continue;
      python = candidate;
      const prefix = dirname(dirname(real));
      if (!real.startsWith('/usr/') && !real.startsWith(root + sep)) {
        if (broad(prefix)) python = '/usr/bin/python3';
        else args.push('--ro-bind', prefix, prefix);
      }
      break;
    }
    exec.push(python, path);
  } else if (kind === 'qml')
    exec.push(['/usr/lib/qt6/bin/qml', '/usr/bin/qml6', '/usr/bin/qml'].find(p => existsSync(p)) ?? 'qml', path);
  else if (kind === 'designer') {
    args.push('--ro-bind', join(here, 'show_ui.py'), '/run/show_ui.py');
    exec.push('/usr/bin/python3', '/run/show_ui.py', path);
  } else if (kind === 'windows') {
    args.push(...windowsArgs(files.windows, accel));
    exec.push(wine, path);
  } else
    exec.push(path);
  args.push('--chdir', dirname(path), '--', ...exec);
  return limited('/usr/bin/bwrap', args);
}
const named = {
  Enter: 'Return', Backspace: 'BackSpace', Tab: 'Tab', Delete: 'Delete', ArrowLeft: 'Left', ArrowUp: 'Up', ArrowRight: 'Right',
  ArrowDown: 'Down', Home: 'Home', End: 'End', PageUp: 'Prior', PageDown: 'Next', Shift: 'Shift_L', Control: 'Control_L', Alt: 'Alt_L',
  Escape: 'Escape', Insert: 'Insert'
};
export function appHost(dir, out, viewer = join(here, '../build/app_view')) {
  let now = null, turn = 0;
  const gpuViewer = join(dirname(viewer), 'accelerated_view');
  function close() {
    const old = now;
    now = null;
    ++turn;
    if (!old) return;
    for (const p of old.processes) {
      try {
        process.kill(-p.pid, 'SIGKILL');
      } catch {
      }
    }
    try {
      rmSync(old.folder, {recursive: true, force: true, maxRetries: 12, retryDelay: 40});
    } catch { // The whole folder goes when the app closes.
    }
  }
  const tell = line => now?.view?.stdin.writable && now.view.stdin.write(line + '\n');
  const fail = (app, reason, detail = '') => {
    if (app !== now) return;
    out({type: 'page-error', job: app.job, reason, detail: detail.trim().slice(-3000)});
    close();
  };
  const size = m => `size ${Math.round(m.w * m.scale)} ${Math.round(m.h * m.scale)} ${m.natural ? 1 : 0}`;
  function program(app, overlay) {
    let log = '';
    const child = spawn(...app.command[overlay ? 0 : 1], {stdio: ['ignore', 'pipe', 'pipe'], detached: true});
    app.processes.push(child);
    const add = d => log = (log + d).slice(-8000);
    child.stdout.on('data', add);
    child.stderr.on('data', add);
    child.once('error', () => fail(app, 'missing'));
    child.once('close', code => {
      if (app !== now) return;
      if (overlay && !app.shown && /^bwrap: .*overlay/m.test(log)) return program(app, false); // This disk cannot be layered.
      fail(app, code ? 'crashed' : 'closed', log);
    });
    app.quiet = setTimeout(() => app === now && !app.shown && out({type: 'page-title', job: app.job, title: '', waiting: true}), 12000);
    app.quiet.unref();
  }
  return {
    status: () => acceleratedStatus(gpuViewer),
    async open({path, id, alone, ...shape}) { // `alone`: a received attachment sees only itself.
      close();
      const mine = ++turn, app = {job: id, processes: [], folder: join(dir, 'app-' + id), shown: false, acks: 0, w: shape.w, h: shape.h, scale: shape.scale, natural: !!shape.natural, reads: !!shape.reads && !alone};
      const backend = app.backend = previewBackend(shape.mode, shape.backend, alone), gpu = backend !== 'xvfb';
      if (gpu) app.reads = false;
      const real = await realpath(path), kind = await programKind(real), server = !gpu && xvfbPath();
      if (mine !== turn) return;
      const missing = !kind ? 'failed' : !gpu && !server ? 'no-screen' : !existsSync('/usr/bin/bwrap') ? 'no-sandbox' : kind === 'windows' && !existsSync(wine) ? 'no-wine' : !gpu && !existsSync(viewer) ? 'no-viewer' : '';
      if (missing) return out({type: 'page-error', job: id, reason: missing});
      const why = gpu && acceleratedStatus(gpuViewer);
      if (why) return out({type: 'page-error', job: id, reason: 'accelerated-unavailable', detail: why});
      const root = alone ? null : await projectFolder(real, kind), files = {socket: join(app.folder, 'x'), passwd: join(app.folder, 'passwd'), group: join(app.folder, 'group')};
      if (mine !== turn) return;
      now = app;
      mkdirSync(files.socket, {recursive: true, mode: 0o700});
      writeFileSync(files.passwd, `app:x:${process.getuid()}:${process.getgid()}::/home/app:/bin/sh\n`);
      writeFileSync(files.group, `app:x:${process.getgid()}:\n`);
      files.backend = backend;
      if (kind === 'windows') {
        const slow = setTimeout(() => app === now && out({type: 'page-title', job: id, title: '', waiting: true, preparing: true}), 700);
        try {
          files.windows = await windowsFolder(system(files, !gpu));
        } catch (e) {
          return fail(app, 'failed', e.message);
        } finally {
          clearTimeout(slow);
        }
        if (app !== now) return;
        out({type: 'page-title', job: id, title: ''});
      }
      let view;
      if (gpu) {
        files.accel = await startAccelerated({app, viewer: gpuViewer, system, files, alive: () => now === app,
          fail: (reason, detail) => fail(app, reason, detail)});
        if (!files.accel || app !== now) return;
        view = files.accel.view;
      }
      app.command = [await launch(real, kind, root, files, true, app.reads), await launch(real, kind, root, files, false, app.reads)];
      if (app !== now) return;
      if (!gpu) {
        // The server has its own /tmp, so it can never touch the sockets of the real desktop.
        const screen = spawn('/usr/bin/bwrap', [
          ...system(files), '--ro-bind', server, '/run/Xvfb', '--', '/run/Xvfb', ':1', '-screen', '0', '3200x2400x24', '-nolisten', 'tcp',
          '-nolisten', 'local', '-noreset', '-dpi', '96', '-extension', 'MIT-SHM'
        ], {stdio: ['ignore', 'ignore', process.env.CLANKER_DEBUG ? 'inherit' : 'ignore'], detached: true});
        app.processes.push(screen);
        screen.once('exit', () => fail(app, 'no-screen'));
        screen.once('error', () => fail(app, 'no-screen'));
        for (let i = 0; !existsSync(join(files.socket, 'X1')); ++i) {
          if (app !== now) return;
          if (i > 200) return fail(app, 'no-screen');
          await new Promise(r => setTimeout(r, 20));
        }
        if (app !== now) return;
        const frames = join(app.folder, 'frames');
        mkdirSync(frames, {mode: 0o700});
        view = spawn('/usr/bin/bwrap', [
          ...system(files), '--ro-bind', viewer, '/run/app_view', '--bind', frames, frames, '--', '/run/app_view', join(frames, 'f-')
        ], {stdio: ['pipe', 'pipe', process.env.CLANKER_DEBUG ? 'inherit' : 'ignore'], detached: true});
        app.processes.push(view);
      }
      app.view = view;
      const readyTimer = gpu && setTimeout(() => fail(app, 'accelerated-failed', 'The capture stream or input seat never became ready.\n' + files.accel.log()), 9000);
      if (readyTimer) readyTimer.unref();
      view.stdin.on('error', () => {});
      view.once('exit', () => { clearTimeout(readyTimer); fail(app, gpu ? 'accelerated-failed' : 'failed', files.accel?.log()); });
      view.once('error', () => fail(app, 'no-viewer'));
      let rest = '';
      view.stdout.on('data', data => {
        rest += data;
        for (let i; (i = rest.indexOf('\n')) >= 0;) {
          const line = rest.slice(0, i), cut = line.indexOf(' '), word = cut < 0 ? line : line.slice(0, cut), more = cut < 0 ? '' : line.slice(cut + 1);
          rest = rest.slice(i + 1);
          if (app !== now) return;
          if (word === 'ready') {
            clearTimeout(readyTimer);
            tell(size(app));
            program(app, true);
          } else if (word === 'window') {
            app.shown = true;
            clearTimeout(app.quiet);
          } else if (word === 'title')
            out({type: 'page-title', job: app.job, title: more});
          else if (word === 'frame') {
            if (gpu && !app.shown) { app.shown = true; clearTimeout(app.quiet); }
            if (app.shown) out({type: 'page-frame', job: app.job, path: more});
            else {
              rmSync(more, {force: true});
              tell('ack');
            }
          }
        }
      });
    },
    running: () => !!now,
    ack: () => tell('ack'),
    resize(m) {
      if (now) {
        Object.assign(now, {w: m.w, h: m.h, scale: m.scale, natural: m.natural ?? now.natural});
        tell(size(now));
      }
    },
    pause: on => tell('pause ' + (on ? 1 : 0)),
    blur: () => tell('blur'),
    input(m) {
      const app = now;
      if (!app?.view) return;
      const at = `${(Number(m.x) || 0) * app.scale} ${(Number(m.y) || 0) * app.scale}`, id = String(m.code || m.key || 'text').replace(/\s/g, '_') || 'text';
      const char = c => tell(`char ${id} ${c.codePointAt(0)}`);
      if (m.kind === 'move') tell('move ' + at);
      else if (m.kind === 'down' || m.kind === 'up') tell(`button ${m.button | 0} ${m.kind === 'down' ? 1 : 0} ${at}`);
      else if (m.kind === 'wheel') {
        const steps = v => Math.sign(v || 0) * Math.max(v ? 1 : 0, Math.round(Math.abs(v || 0) / 100));
        tell(`wheel ${steps(m.dx)} ${steps(m.dy)} ${at}`);
      } else if (app.backend !== 'xvfb') {
        if (m.kind === 'key' || m.kind === 'keyup') tell('scan ' + (m.scan | 0) + ' ' + (m.kind === 'key' ? 1 : 0));
      } else if (m.kind === 'key') {
        if (named[m.key]) tell(`key ${id} ${named[m.key]}`);
        else if (m.key === ' ' || (m.mods & 6 && [...String(m.key)].length === 1 && /[!-~]/.test(m.key))) char(m.key.toLowerCase());
        else app.pending = id; // The character itself follows as text, already in the person's layout.
      } else if (m.kind === 'keyup') tell('up ' + id);
      else if (m.kind === 'text') {
        const list = [...String(m.text).slice(0, 2000)];
        if (list.length === 1 && app.pending) tell(`char ${app.pending} ${list[0].codePointAt(0)}`);
        else
          for (const c of list) tell(`char paste ${c.codePointAt(0)}\nup paste`);
        app.pending = '';
      }
    },
    close
  };
}
