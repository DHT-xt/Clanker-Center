// Runs one local HTML document in a private, headless Chromium and streams it as pictures.
// The page has its own empty profile. It can load files from its own folder and, unless the
// person allows it, nothing from the network. Chromium's sandbox stays on.
import {spawn} from 'node:child_process';
import {mkdirSync, rmSync} from 'node:fs';
import {readFile, realpath, rename, writeFile} from 'node:fs/promises';
import {basename, dirname, extname, join, sep} from 'node:path';

const base = 'http://preview.local/';
const mimes = {
  html: 'text/html; charset=utf-8', htm: 'text/html; charset=utf-8', css: 'text/css; charset=utf-8',
  js: 'text/javascript; charset=utf-8', mjs: 'text/javascript; charset=utf-8', json: 'application/json',
  svg: 'image/svg+xml', png: 'image/png', jpg: 'image/jpeg', jpeg: 'image/jpeg', webp: 'image/webp', gif: 'image/gif',
  avif: 'image/avif', ico: 'image/x-icon', woff: 'font/woff', woff2: 'font/woff2', ttf: 'font/ttf', otf: 'font/otf',
  mp3: 'audio/mpeg', wav: 'audio/wav', ogg: 'audio/ogg', mp4: 'video/mp4', webm: 'video/webm', wasm: 'application/wasm',
  glb: 'model/gltf-binary', gltf: 'model/gltf+json', txt: 'text/plain; charset=utf-8', csv: 'text/csv; charset=utf-8',
  md: 'text/plain; charset=utf-8', bin: 'application/octet-stream'
};
// Addresses on this computer or home network stay off limits even with the internet allowed.
export function privateHost(host) {
  const h = host.toLowerCase().replace(/^\[|\]$/g, '').replace(/\.$/, '');
  if (!h || h === 'localhost' || /\.(localhost|local|internal|lan|home|arpa)$/.test(h)) return true;
  if (h.includes(':')) return /^(::|::1|f[cd]|fe[89ab]|::ffff:|64:ff9b)/.test(h);
  const n = /^(\d+)\.(\d+)\.(\d+)\.(\d+)$/.exec(h)?.slice(1).map(Number);
  if (!n) return !h.includes('.');
  const [a, b] = n;
  return a === 0 || a === 10 || a === 127 || a >= 224 || (a === 100 && b >= 64 && b < 128) || (a === 169 && b === 254) ||
      (a === 172 && b >= 16 && b < 32) || (a === 192 && b === 168);
}
export function pageHost(dir, out) {
  let browser, job = 0, now = null;
  async function start() {
    const profile = join(dir, 'page-profile-' + job);
    mkdirSync(profile, {recursive: true, mode: 0o700});
    const blocked = ['localhost', '*.localhost', '*.local', '127.*', '10.*', '192.168.*', '169.254.*', '[::1]', '0.0.0.0'];
    const child = spawn(process.env.CLANKER_CHROMIUM || 'chromium', [
      '--headless=new', '--remote-debugging-pipe', `--user-data-dir=${profile}`, '--no-first-run',
      '--no-default-browser-check', '--disable-extensions', '--disable-background-networking', '--disable-sync',
      '--disable-component-update', '--disable-breakpad', '--disable-crash-reporter', '--password-store=basic',
      '--mute-audio', '--force-webrtc-ip-handling-policy=disable_non_proxied_udp', '--ignore-gpu-blocklist',
      ...(process.env.CLANKER_GPU ?? '--use-angle=gl-egl --enable-unsafe-swiftshader').split(' ').filter(Boolean),
      '--host-resolver-rules=' + blocked.map(h => `MAP ${h} ~NOTFOUND`).join(','), 'about:blank'
    ], {stdio: ['ignore', 'ignore', 'ignore', 'pipe', 'pipe'], detached: true});
    const waiting = new Map(), self = {child, profile, handlers: {}, gone: false};
    let id = 0, rest = Buffer.alloc(0);
    const end = () => {
      if (self.gone) return;
      self.gone = true;
      for (const [, reject] of waiting.values()) reject(Error('closed'));
      try {
        rmSync(profile, {recursive: true, force: true, maxRetries: 12, retryDelay: 40});
      } catch { // The whole folder goes when the app closes.
      }
      if (browser === self) {
        browser = null;
        if (now) out({type: 'page-error', job: now.job, reason: 'stopped'});
        now = null;
      }
    };
    child.once('exit', end);
    child.once('error', end);
    child.stdio[3].on('error', end);
    self.kill = () => {
      if (self.gone) return;
      try {
        process.kill(-child.pid, 'SIGKILL');
      } catch {
      }
      end();
    };
    self.send = (method, params = {}, sessionId) => new Promise((resolve, reject) => {
      if (self.gone) return reject(Error('closed'));
      waiting.set(++id, [resolve, reject]);
      child.stdio[3].write(JSON.stringify({id, method, params, sessionId}) + '\0');
    });
    child.stdio[4].on('data', data => {
      rest = Buffer.concat([rest, data]);
      for (let i; (i = rest.indexOf(0)) >= 0;) {
        const m = JSON.parse(rest.subarray(0, i));
        rest = rest.subarray(i + 1);
        if (m.id) {
          const [resolve, reject] = waiting.get(m.id) ?? [];
          waiting.delete(m.id);
          m.error ? reject?.(Error(m.error.message)) : resolve?.(m.result);
        } else
          self.handlers[m.method]?.(m.params, m.sessionId);
      }
    });
    await self.send('Browser.getVersion');
    await self.send('Target.setDiscoverTargets', {discover: true});
    self.handlers['Target.targetCreated'] = ({targetInfo: t}) => { // No pop-ups.
      if (now?.target && t.type === 'page' && t.targetId !== now.target && t.openerId) {
        if (/^https?:/.test(t.url)) out({type: 'page-link', job, url: t.url});
        self.send('Target.closeTarget', {targetId: t.targetId}).catch(() => {});
      }
    };
    return self;
  }
  // The document itself, or a visible file below its folder. Symbolic links cannot lead out.
  async function resource(page, url) {
    const name = decodeURIComponent(url.pathname).slice(1);
    if (name === page.name) return page.path;
    if (!page.folder || name.split('/').some(p => !p || p.startsWith('.'))) throw Error('path');
    const real = await realpath(join(page.folder, name));
    if (!real.startsWith(page.folder + sep) || real.slice(page.folder.length).includes(sep + '.')) throw Error('path');
    return real;
  }
  async function request(page, q) {
    const send = (m, p) => browser?.send(m, {requestId: q.requestId, ...p}, page.session).catch(() => {});
    const url = new URL(q.request.url), top = q.resourceType === 'Document' && q.frameId === page.frame;
    if (url.origin + '/' === base) {
      try {
        const file = await resource(page, url), body = await readFile(file);
        await send('Fetch.fulfillRequest', {
          responseCode: 200,
          responseHeaders: [
            {name: 'content-type', value: mimes[extname(file).slice(1).toLowerCase()] ?? 'application/octet-stream'},
            {name: 'cache-control', value: 'no-store'}
          ],
          body: body.toString('base64')
        });
      } catch {
        await send('Fetch.fulfillRequest', {responseCode: 404, responseHeaders: [], body: ''});
      }
      return;
    }
    if (top) { // The preview never leaves the document. Offer the address instead.
      if (/^https?:$/.test(url.protocol)) out({type: 'page-link', job: page.job, url: url.href});
      return send('Fetch.failRequest', {errorReason: 'Aborted'});
    }
    if (page.net && /^https?:$/.test(url.protocol) && !privateHost(url.hostname)) return send('Fetch.continueRequest', {});
    if (!page.net && !page.told && /^https?:$/.test(url.protocol)) {
      page.told = true;
      out({type: 'page-offline', job: page.job});
    }
    return send('Fetch.failRequest', {errorReason: 'BlockedByClient'});
  }
  async function show(page, data, ext, ack) {
    const path = join(dir, `page-${page.job}-${++page.count}.${ext}`);
    await writeFile(path + '.part', Buffer.from(data, 'base64'), {mode: 0o600});
    await rename(path + '.part', path);
    if (page !== now) return rmSync(path, {force: true});
    page.acks.push(ack);
    out({type: 'page-frame', job: page.job, path});
  }
  // Moving pictures are JPEG; once the page rests, one lossless picture keeps its text sharp.
  function settle(page) {
    clearTimeout(page.timer);
    page.timer = setTimeout(async () => {
      try {
        const shot = await browser.send('Page.captureScreenshot', {format: 'png', optimizeForSpeed: true}, page.session);
        if (page === now && !page.paused) await show(page, shot.data, 'png');
      } catch {
      }
    }, 260);
  }
  const metrics = p => ({width: p.w, height: p.h, deviceScaleFactor: p.scale, mobile: false});
  async function cast(page) {
    const b = browser;
    for (let tries = 0;; ++tries) {
      try {
        return await b.send('Page.startScreencast', {
          format: 'jpeg', quality: 90, maxWidth: Math.ceil(page.w * page.scale), maxHeight: Math.ceil(page.h * page.scale)
        }, page.session);
      } catch (e) { // Chromium needs a moment to activate a new page.
        if (tries > 80 || !/active page/.test(e.message) || page !== now) throw e;
        await new Promise(r => setTimeout(r, 40));
      }
    }
  }
  const size = m => ({
    w: Math.min(3000, Math.max(120, Math.round(m.w) || 600)),
    h: Math.min(3000, Math.max(120, Math.round(m.h) || 600)),
    scale: Math.min(4, Math.max(.5, Number(m.scale) || 1))
  });
  // Every document gets a new process and profile, so nothing carries over between them.
  function close() {
    clearTimeout(now?.timer);
    now = null;
    const old = browser;
    browser = null;
    old?.kill();
  }
  return {
    // `folder` is null for received attachments: they only see themselves.
    async open({path, folder, net, id, ...view}) {
      close();
      const page = {job: id, path, folder: folder && await realpath(folder), name: basename(path), net: !!net, count: 0, acks: [], ...size(view)};
      job = id;
      try {
        const b = await start(), h = b.handlers;
        if (job !== id) return b.kill();
        browser = b;
        page.context = (await b.send('Target.createBrowserContext', page.net ? {} : {proxyServer: 'http://127.0.0.1:9', proxyBypassList: '<-loopback>'})).browserContextId;
        page.target = (await b.send('Target.createTarget', {url: 'about:blank', browserContextId: page.context})).targetId;
        page.session = (await b.send('Target.attachToTarget', {targetId: page.target, flatten: true})).sessionId;
        if (job !== id) return b.kill();
        now = page;
        const mine = f => (p, s) => s === page.session && f(p);
        for (const [name, f] of Object.entries({
          'Fetch.requestPaused': q => request(page, q).catch(() => {}),
          'Page.javascriptDialogOpening': () => b.send('Page.handleJavaScriptDialog', {accept: true}, page.session).catch(() => {}),
          'Page.screencastFrame': f => {
            const ack = () => b.send('Page.screencastFrameAck', {sessionId: f.sessionId}, page.session).catch(() => {});
            if (page !== now || f.data === page.last) return ack(); // The still picture echoes one frame.
            page.last = f.data;
            show(page, f.data, 'jpg', ack).catch(ack);
            settle(page);
          },
          'Inspector.targetCrashed': () => out({type: 'page-error', job: id, reason: 'crashed'})
        })) h[name] = mine(f);
        const s = page.session;
        await b.send('Browser.setDownloadBehavior', {behavior: 'deny', browserContextId: page.context});
        await b.send('Page.enable', {}, s);
        page.frame = (await b.send('Page.getFrameTree', {}, s)).frameTree.frame.id;
        await b.send('Fetch.enable', {patterns: [{urlPattern: '*'}]}, s);
        await b.send('Emulation.setDeviceMetricsOverride', metrics(page), s);
        const arrived = new Promise((resolve, reject) => { // Pictures only start once the document has replaced the blank page.
          h['Page.frameNavigated'] = mine(({frame}) => frame.url.startsWith(base) && !frame.parentId && resolve());
          setTimeout(() => reject(Error('slow')), 10000).unref();
        });
        await Promise.all([arrived, b.send('Page.navigate', {url: base + encodeURIComponent(page.name)}, s)]);
        await b.send('Page.bringToFront', {}, s);
        await cast(page);
        settle(page); // A still page may never send a first moving picture.
      } catch (e) {
        if (job === id) out({type: 'page-error', job: id, reason: browser?.gone === false ? 'failed' : 'missing', detail: process.env.CLANKER_DEBUG && e.message});
      }
    },
    async again() { // The same address with new content, without starting another browser.
      const page = now;
      if (!page?.session) return false;
      await browser.send('Page.navigate', {url: base + encodeURIComponent(page.name)}, page.session);
      settle(page);
      return true;
    },
    ack() {
      now?.acks.shift()?.();
    },
    async resize(m) {
      const page = now;
      if (!page?.session) return;
      Object.assign(page, size(m));
      await browser.send('Page.stopScreencast', {}, page.session);
      await browser.send('Emulation.setDeviceMetricsOverride', metrics(page), page.session);
      page.last = '';
      if (!page.paused) {
        await cast(page);
        settle(page);
      }
    },
    async pause(on) {
      const page = now;
      if (!page?.session || !!page.paused === on) return;
      page.paused = on;
      page.last = '';
      if (on) await browser.send('Page.stopScreencast', {}, page.session);
      else {
        await cast(page);
        settle(page);
      }
    },
    // Leaving the page drops its text cursor, which would otherwise blink and redraw forever.
    blur: () => now?.session && browser.send('Runtime.evaluate', {expression: 'document.activeElement?.blur?.()'}, now.session),
    reload: () => now && browser.send('Page.reload', {ignoreCache: true}, now.session),
    async input(m) {
      if (!now?.session) return;
      const send = (method, p) => browser.send(method, p, now.session);
      const at = {x: Number(m.x) || 0, y: Number(m.y) || 0, modifiers: m.mods | 0};
      const button = ['none', 'left', 'middle', 'right'][m.button] ?? 'none';
      if (m.kind === 'move') await send('Input.dispatchMouseEvent', {type: 'mouseMoved', ...at, button, buttons: m.held | 0});
      if (m.kind === 'down' || m.kind === 'up')
        await send('Input.dispatchMouseEvent', {type: m.kind === 'down' ? 'mousePressed' : 'mouseReleased', ...at, button, clickCount: m.clicks || 1});
      if (m.kind === 'wheel') await send('Input.dispatchMouseEvent', {type: 'mouseWheel', ...at, deltaX: m.dx || 0, deltaY: m.dy || 0});
      if (m.kind === 'text') await send('Input.insertText', {text: String(m.text).slice(0, 4096)});
      if (m.kind === 'key' || m.kind === 'keyup')
        await send('Input.dispatchKeyEvent', {
          type: m.kind === 'keyup' ? 'keyUp' : m.text ? 'keyDown' : 'rawKeyDown',
          key: m.key, code: m.code, windowsVirtualKeyCode: m.vk, modifiers: at.modifiers, autoRepeat: !!m.repeat,
          ...(m.text ? {text: m.text} : {}), ...(m.vk === 65 && at.modifiers === 2 ? {commands: ['selectAll']} : {})
        });
    },
    async evaluate(expression) { // Tests only.
      return (await browser.send('Runtime.evaluate', {expression, returnByValue: true, awaitPromise: true}, now.session)).result.value;
    },
    close() {
      ++job;
      close();
    }
  };
}
