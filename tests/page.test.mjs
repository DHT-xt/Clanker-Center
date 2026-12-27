// Runs the real Chromium against throwaway pages. No personal files, no internet needed.
import assert from 'node:assert/strict';
import {createServer} from 'node:http';
import {mkdir, mkdtemp, readFile, rm, symlink, writeFile} from 'node:fs/promises';
import {tmpdir} from 'node:os';
import {join} from 'node:path';

import {pageHost, privateHost} from '../gateway/page.mjs';

for (const h of ['localhost', '127.0.0.1', '10.1.2.3', '172.20.0.1', '192.168.1.1', '[::1]', 'printer.local', 'router', '0.0.0.0', '100.100.1.1'])
  assert.ok(privateHost(h), h);
for (const h of ['example.com', '8.8.8.8', '172.32.0.1']) assert.ok(!privateHost(h), h);
const dir = await mkdtemp(join(tmpdir(), 'clanker-page-')), site = join(dir, 'My site');
await mkdir(site);
let hits = 0;
const server = createServer((_, res) => (++hits, res.end('private'))).listen(0, '127.0.0.1');
await new Promise(r => server.once('listening', r));
const port = server.address().port;
await writeFile(join(dir, 'secret.txt'), 'SECRET');
await writeFile(join(site, '.env'), 'SECRET');
await symlink(join(dir, 'secret.txt'), join(site, 'link.txt'));
await writeFile(join(site, 'style.css'), 'body{margin:0;background:rgb(1,2,3)}');
await writeFile(join(site, 'página 1.html'), `<!doctype html><title>t</title><link rel=stylesheet href=style.css>
<button id=b style="position:absolute;left:0;top:0;width:200px;height:60px" onclick="this.textContent='hit'">go</button>
<input id=i style="position:absolute;left:0;top:80px;width:200px;height:40px"><div style="height:3000px"></div>
<a id=a href="https://example.com/x">out</a>`);
const events = [], host = pageHost(dir, e => {
  events.push(e);
  if (e.type === 'page-frame') setTimeout(() => host.ack(), 5);
});
const sleep = ms => new Promise(r => setTimeout(r, ms));
const until = async f => {
  for (let i = 0; i < 200; ++i) {
    if (await f()) return;
    await sleep(25);
  }
  throw Error('timeout ' + f + JSON.stringify(events.slice(-4)));
};
try {
  await host.open({path: join(site, 'página 1.html'), folder: site, id: 1, w: 500, h: 400, scale: 1.5});
  await until(() => events.some(e => e.path?.endsWith('.png')));
  const png = await readFile(events.findLast(e => e.path?.endsWith('.png')).path);
  assert.deepEqual([png.readUInt32BE(16), png.readUInt32BE(20)], [750, 600]);
  assert.equal(await host.evaluate('getComputedStyle(document.body).backgroundColor'), 'rgb(1, 2, 3)');
  await sleep(700); // Loading may still paint once more after the first picture.
  const count = events.length;
  await sleep(1500);
  assert.ok(events.length - count <= 1, 'a resting page must not keep sending pictures');
  for (const kind of ['down', 'up']) await host.input({kind, x: 20, y: 20, button: 1});
  assert.equal(await host.evaluate('b.textContent'), 'hit');
  for (const kind of ['down', 'up']) await host.input({kind, x: 20, y: 95, button: 1});
  await host.input({kind: 'text', text: 'Olá'});
  await host.input({kind: 'key', key: 'Backspace', code: 'Backspace', vk: 8});
  assert.equal(await host.evaluate('i.value'), 'Ol');
  await host.input({kind: 'wheel', x: 300, y: 300, dy: 200});
  await until(() => host.evaluate('scrollY > 50'));
  const read = p => host.evaluate(`fetch(${JSON.stringify(p)}).then(r=>r.ok?r.text():'no',()=>'no')`);
  for (const p of ['.env', 'link.txt', '../secret.txt', '/..%2fsecret.txt', 'file:///etc/hostname', `http://127.0.0.1:${port}/`, 'https://example.com/'])
    assert.equal(await read(p), 'no', p);
  assert.match(await read('style.css'), /margin/);
  assert.ok(events.some(e => e.type === 'page-offline'));
  await host.evaluate('a.click()');
  await until(() => events.some(e => e.type === 'page-link' && e.url === 'https://example.com/x'));
  await host.evaluate('window.open("https://example.com/pop");1');
  assert.equal(await host.evaluate('document.title'), 't');
  console.log('WebGL:', await host.evaluate(`(()=>{const g=document.createElement('canvas').getContext('webgl2');if(!g)return 'none';const x=g.getExtension('WEBGL_debug_renderer_info');return x?g.getParameter(x.UNMASKED_RENDERER_WEBGL):'yes'})()`));
  // Allowing the internet must not open this computer or the home network.
  await host.open({path: join(site, 'página 1.html'), folder: site, net: true, id: 2, w: 500, h: 400, scale: 1});
  await until(() => events.some(e => e.job === 2 && e.type === 'page-frame'));
  for (const h of ['127.0.0.1', 'localhost']) {
    assert.equal(await read(`http://${h}:${port}/`), 'no');
    await host.evaluate(`new Promise(r=>{const w=new WebSocket('ws://${h}:${port}/');w.onopen=w.onerror=()=>r(1)})`);
  }
  assert.equal(hits, 0);
  // A received attachment sees only itself.
  await host.open({path: join(site, 'página 1.html'), folder: null, id: 3, w: 300, h: 300, scale: 1});
  await until(() => events.some(e => e.job === 3 && e.type === 'page-frame'));
  assert.equal(await read('style.css'), 'no');
  console.log('OK: page pictures, input, folder limits, offline, local network blocked');
} finally {
  host.close();
  server.close();
  await sleep(200);
  await rm(dir, {recursive: true, force: true, maxRetries: 5});
}
process.exit(0);
