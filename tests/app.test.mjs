// Runs real desktop programs on the invisible screen. Uses only throwaway files.
import assert from 'node:assert/strict';
import {execFileSync} from 'node:child_process';
import {createServer} from 'node:http';
import {chmod, mkdir, mkdtemp, readdir, readFile, rm, writeFile} from 'node:fs/promises';
import {homedir, tmpdir} from 'node:os';
import {join} from 'node:path';

import {appHost, broad, programKind, projectFolder} from '../gateway/app.mjs';

const home = '/home/x';
for (const p of ['/', '/data', '/home', home, home + '/Desktop', home + '/.ssh']) assert.ok(broad(p, home), p);
for (const p of [home + '/code/app', '/data/app']) assert.ok(!broad(p, home), p);
const sockets = async () => (await readdir('/tmp/.X11-unix', {withFileTypes: true})).map(f => f.name).sort().join();
const desktop = await sockets(), locks = execFileSync('sh', ['-c', 'ls -i /tmp/.X11-unix /tmp/.X*-lock 2>/dev/null; true']).toString();
const dir = await mkdtemp(join(tmpdir(), 'clanker-app-')), project = join(dir, 'My project');
await mkdir(join(project, 'src'), {recursive: true});
await writeFile(join(project, 'requirements.txt'), '');
await writeFile(join(dir, 'outside.txt'), 'SECRET');
const server = createServer((_, res) => res.end('x')).listen(0, '127.0.0.1');
await new Promise(r => server.once('listening', r));
const main = join(project, 'src/main.py');
await writeFile(main, `import os, sys, json, urllib.request
from PySide6.QtWidgets import *
from PySide6.QtCore import Qt
app = QApplication([])
def can(f):
    try: f(); return True
    except Exception: return False
report = dict(outside=can(lambda: open(${JSON.stringify(join(dir, 'outside.txt'))})), home=any(os.path.exists(os.path.join(${JSON.stringify(homedir())}, n)) for n in ('.config', '.local', '.bashrc', '.ssh', '.zshrc', '.openclaw/openclaw.json')),
              net=can(lambda: urllib.request.urlopen('http://127.0.0.1:${server.address().port}', timeout=2)), write=can(lambda: open('made.txt', 'w').write('x')),
              desktop=os.path.exists('/tmp/.X11-unix/X0'), run=os.listdir('/run/user'), gpu=os.path.exists('/dev/dri'))
print('REPORT ' + json.dumps(report), flush=True)
w = QWidget(); w.setWindowTitle('Teste é'); w.setStyleSheet('background:#102030;color:#fff')
b = QPushButton('go', w); b.setGeometry(0, 0, 200, 60)
e = QLineEdit(w); e.setGeometry(0, 80, 300, 40); e.setFocus()
def color(c): w.setStyleSheet(f'background:{c};color:#fff')
b.clicked.connect(lambda: color('#00a000'))
e.textChanged.connect(lambda t: (w.setWindowTitle(t), color('#0000b0') if t == 'Olá, Wç1!' else None))
from PySide6.QtGui import QShortcut, QKeySequence
def ask():
    d = QMessageBox(w); d.setStyleSheet('*{background:#fff}'); d.setText('Hi there, this is a dialog'); d.exec()
QShortcut(QKeySequence('Ctrl+D'), w, ask)
QShortcut(QKeySequence('Ctrl+Q'), w, lambda: (print('bye', flush=True), sys.exit(3)))
if len(sys.argv) == 1 and os.environ.get('NEVER') is None: w.show()
app.exec()
`);
assert.equal(await programKind(main), 'python');
assert.equal(await projectFolder(main), project);
const lib = join(project, 'src/widgets.py');
await writeFile(lib, 'from PySide6.QtWidgets import QWidget\nclass A(QWidget): pass\n');
assert.equal(await programKind(lib), '');
assert.equal(await programKind('/usr/bin/true'), '');
const events = [], pictures = [], host = appHost(dir, e => {
  events.push(e);
  if (e.type === 'page-frame') readFile(e.path).then(b => {
    pictures.push({w: b.readUInt32LE(8), h: b.readUInt32LE(12), at: (x, y) => {
      const p = 16 + (y * b.readUInt32LE(8) + x) * 4;
      return [b[p + 2], b[p + 1], b[p]];
    }});
    host.ack();
  }, () => host.ack());
});
const sleep = ms => new Promise(r => setTimeout(r, ms));
const until = async (what, f, ms = 15000) => {
  for (const end = Date.now() + ms; Date.now() < end; await sleep(20))
    if (f()) return;
  throw Error(`timeout: ${what} ${JSON.stringify(events.filter(e => e.type !== 'page-frame').slice(-3))} ${pictures.at(-1)?.w}x${pictures.at(-1)?.h}`);
};
const color = (x = 480, y = 390) => pictures.at(-1)?.at(x, y).join();
const click = (x, y) => ['move', 'down', 'up'].forEach(kind => host.input({kind, x, y, button: 1}));
const start = Date.now();
try {
  await host.open({path: main, id: 1, w: 500, h: 400, scale: 1});
  await until('window', () => color() === '16,32,48');
  console.log('window after', Date.now() - start, 'ms');
  assert.deepEqual([pictures.at(-1).w, pictures.at(-1).h], [500, 400]);
  await until('title', () => events.some(e => e.title === 'Teste é'));
  assert.equal(await sockets(), desktop, 'the real desktop must not be touched');
  const type = (c, code, mods = 0) => {
    host.input({kind: 'key', key: c, code, mods});
    host.input({kind: 'text', text: c, mods});
    host.input({kind: 'keyup', key: c, code, mods});
  };
  click(150, 100);
  type('O', 'KeyO', 8);
  type('l', 'KeyL');
  type('á', '');
  type(',', '');
  host.input({kind: 'key', key: ' ', code: 'Space', text: ' '});
  host.input({kind: 'keyup', key: ' ', code: 'Space'});
  host.input({kind: 'text', text: 'Wç1x'});
  host.input({kind: 'key', key: 'Backspace', code: 'Backspace'});
  host.input({kind: 'keyup', key: 'Backspace', code: 'Backspace'});
  type('!', 'Digit1', 8);
  await until('typing', () => color() === '0,0,176');
  click(50, 30);
  await until('click', () => color() === '0,160,0');
  host.resize({w: 700, h: 450, scale: 1});
  await until('resize', () => pictures.at(-1).w === 700 && pictures.at(-1).h === 450 && color(690, 440) === '0,160,0');
  const quiet = pictures.length;
  host.blur();
  await sleep(1500);
  assert.ok(pictures.length - quiet < 8, 'a program at rest sends almost nothing');
  const ctrl = (k, up = true) => {
    host.input({kind: 'key', key: 'Control', code: 'Control', mods: 2});
    host.input({kind: 'key', key: k, code: 'Key' + k.toUpperCase(), mods: 2});
    host.input({kind: 'keyup', key: k, code: 'Key' + k.toUpperCase()});
    host.input({kind: 'keyup', key: 'Control', code: 'Control'});
  };
  ctrl('d');
  await until('dialog', () => color(350, 225) !== '0,160,0');
  assert.equal(color(690, 440), '0,160,0'); // A dialog does not cover the window.
  host.input({kind: 'key', key: 'Enter', code: 'Enter'});
  host.input({kind: 'keyup', key: 'Enter', code: 'Enter'});
  await until('dialog closed', () => color(350, 225) === '0,160,0');
  ctrl('q');
  await until('exit', () => events.some(e => e.type === 'page-error'));
  const end = events.find(e => e.type === 'page-error');
  assert.equal(end.reason, 'crashed');
  assert.match(end.detail, /bye/);
  const report = JSON.parse(/REPORT (.*)/.exec(end.detail)[1]);
  assert.deepEqual(report, {outside: false, home: false, net: false, write: true, desktop: false, run: ['app'], gpu: false});
  assert.deepEqual(await readdir(join(project, 'src')), ['main.py', 'widgets.py'], 'writes stay in memory');
  // With permission to read, files are visible, secrets are not, and nothing changes on disk.
  const reader = join(project, 'reader.py');
  await writeFile(reader, `import os, sys, json
from PySide6.QtWidgets import QApplication
app = QApplication([])
home = ${JSON.stringify(homedir())}
def write(p):
    try: open(p, 'w').write('x'); return True
    except OSError: return False
print('REPORT ' + json.dumps(dict(home=os.environ['HOME'] == home and len(os.listdir(home)) > 5, wrote=write(home + '/clanker-must-not-exist'),
  hidden=[n for n in ('.ssh', '.gnupg', '.openclaw') if os.path.isdir(home + '/' + n) and os.path.exists(home + '/.openclaw/openclaw.json') or n != '.openclaw' and os.listdir(home + '/' + n)])), flush=True)
sys.exit(4)
app.exec()
`);
  await host.open({path: reader, id: 9, reads: true, w: 500, h: 400, scale: 1});
  await until('reader', () => events.some(e => e.job === 9 && e.type === 'page-error'));
  const seen = JSON.parse(/REPORT (.*)/.exec(events.find(e => e.job === 9 && e.type === 'page-error').detail)[1]);
  assert.deepEqual(seen, {home: true, wrote: true, hidden: []});
  assert.ok(!(await readdir(homedir())).includes('clanker-must-not-exist'));
  // Programs larger than the panel shrink as a whole.
  const big = join(project, 'big.py');
  await writeFile(big, `from PySide6.QtWidgets import *\napp=QApplication([])\nw=QWidget()\nw.setMinimumSize(1000,500)\nw.setStyleSheet('background:#304050')\nw.show()\napp.exec()\n`);
  await host.open({path: big, id: 2, w: 500, h: 400, scale: 1});
  await until('minimum size', () => pictures.at(-1).w === 1000 && pictures.at(-1).h === 800 && color(990, 790) === '48,64,80');
  const others = {
    'form.ui': '<ui version="4.0"><class>F</class><widget class="QWidget" name="F"><property name="styleSheet"><string>background:#405060</string></property></widget></ui>',
    'view.qml': 'import QtQuick\nRectangle { width: 300; height: 200; color: "#506070" }',
    'gtk.py': `import gi\ngi.require_version('Gtk','4.0')\nfrom gi.repository import Gtk, Gdk\ndef on(a):\n    w=Gtk.ApplicationWindow(application=a)\n    p=Gtk.CssProvider(); p.load_from_string('window{background:#607080}')\n    Gtk.StyleContext.add_provider_for_display(Gdk.Display.get_default(),p,800)\n    w.set_decorated(False); w.present()\na=Gtk.Application(application_id='a.b.c'); a.connect('activate',on); a.run()\n`
  };
  let id = 3;
  for (const [name, text] of Object.entries(others)) {
    await writeFile(join(project, name), text);
    const want = {'form.ui': '64,80,96', 'view.qml': '80,96,112', 'gtk.py': '96,112,128'}[name], t = Date.now();
    await host.open({path: join(project, name), id: id++, w: 500, h: 400, scale: 1});
    await until(name, () => color(250, 200) === want);
    console.log(name, Date.now() - t, 'ms');
  }
  host.close();
  await sleep(300);
  assert.equal(await sockets(), desktop);
  assert.equal(execFileSync('sh', ['-c', 'ls -i /tmp/.X11-unix /tmp/.X*-lock 2>/dev/null; true']).toString(), locks);
  console.log('OK: Qt, QML, Designer and GTK windows, mouse, layout-aware typing, dialogs, resize, isolation, real desktop untouched');
} finally {
  host.close();
  server.close();
  await sleep(200);
  await rm(dir, {recursive: true, force: true, maxRetries: 5});
}
process.exit(0);
