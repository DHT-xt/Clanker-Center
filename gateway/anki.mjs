// Study with Anki inside the app. Three parts: Anki's own library (anki_host.py) keeps the collection, a private
// offline Chromium draws the card exactly as its template says, and ffmpeg prepares the sounds.
// Shared decks bring their own HTML and scripts, so a card never gets more than its page: no network, no files but the media folder.
import {execFile, spawn} from 'node:child_process';
import {existsSync, mkdirSync, readdirSync, statSync} from 'node:fs';
import {realpath, rename, rm, writeFile} from 'node:fs/promises';
import {homedir} from 'node:os';
import {dirname, join, sep} from 'node:path';
import {createInterface} from 'node:readline';
import {fileURLToPath} from 'node:url';

import {pageHost} from './page.mjs';

const here = dirname(fileURLToPath(import.meta.url));
// The profile used last, wherever Anki keeps its data.
export function findCollection() {
  if (process.env.CLANKER_ANKI) return process.env.CLANKER_ANKI;
  const base = process.env.ANKI_BASE || join(process.env.XDG_DATA_HOME || join(homedir(), '.local/share'), 'Anki2');
  let names = [];
  try { names = readdirSync(base); } catch { return ''; }
  return names.map(n => join(base, n, 'collection.anki2')).filter(existsSync).sort((a, b) => statSync(b).mtimeMs - statSync(a).mtimeMs)[0] ?? '';
}
const play = 'https://play.invalid/';
const color = v => /^#[0-9a-f]{6}$/i.test(v) ? v : '#101012';
export function cardPage(card, side, look) {
  const speaker = '<svg viewBox="0 0 24 24"><path d="M5 9v6h4l5 4V5L9 9z"/><path d="M17 9a4 4 0 0 1 0 6" fill="none" stroke-width="2"/></svg>';
  const body = card[side].replace(/\[anki:play:([qa]):(\d+)\]/g, (_, s, i) => `<a class="clanker-play" href="${play}${s}/${i}">${speaker}</a>`)
      .replace(/\[\[type:[^\]]*\]\]/g, '');
  const dark = !look.light, bg = dark ? color(look.bg) : '#fbfaf7', fg = dark ? color(look.fg) : '#1b1b1f', link = dark ? color(look.link) : '#3a57c9';
  return `<!doctype html><html class="${dark ? 'night-mode' : ''}"><head><meta charset="utf-8"><style>
:root{color-scheme:${dark ? 'dark' : 'light'}}
body{margin:0;padding:26px 24px;box-sizing:border-box;min-height:100vh;overflow-wrap:break-word;line-height:1.45}
img{max-width:100%;max-height:70vh;object-fit:contain}
hr{border:0;border-top:1px solid ${fg}33;margin:18px 0}
.clanker-play{display:inline-flex;width:34px;height:34px;margin:4px;border-radius:50%;border:1px solid ${fg}55;align-items:center;justify-content:center;vertical-align:middle}
.clanker-play:hover{border-color:${link}}.clanker-play svg{width:18px;height:18px;fill:${fg};stroke:${fg}}
${card.css}
html,body.card{background:${bg}!important}body.card{color:${fg}!important}a{color:${link}}
::-webkit-scrollbar{width:8px}::-webkit-scrollbar-thumb{background:${fg}44;border-radius:4px}
</style></head><body class="card card${card.ord} linux chrome ${dark ? 'nightMode night_mode' : ''}"><div id="qa">${body}</div>
<script>var a=document.getElementById('answer');a&&a.scrollIntoView()</script></body></html>`;
}
export function ankiHost(base, out, collection = findCollection, backups = join(process.env.XDG_DATA_HOME || join(homedir(), '.local/share'), 'clanker-center/anki-backups')) {
  const dir = join(base, 'anki');
  mkdirSync(dir, {recursive: true, mode: 0o700});
  let child = null, file = '', card = null, side = 'question', look = {}, view = null, shown = false, turn = 0, sound = 0, queue = Promise.resolve();
  const page = pageHost(dir, m => {
    if (m.type === 'page-frame') out({type: 'anki-frame', path: m.path});
    if (m.type === 'page-error') {
      shown = false;
      out({type: 'anki-page', reason: m.reason});
    }
    if (m.type === 'page-link') {
      if (!m.url.startsWith(play)) return out({type: 'anki-link', url: m.url});
      const [s, i] = m.url.slice(play.length).split('/'), name = (s === 'q' ? card?.soundsQ : card?.soundsA)?.[Number(i)];
      if (name) speak([name]);
    }
  });
  const media = () => file.replace(/\.anki2$/, '.media');
  async function speak(names) {
    const mine = ++sound;
    out({type: 'anki-hush'});
    for (const name of names) {
      try {
        const folder = await realpath(media()), from = await realpath(join(folder, name));
        if (!from.startsWith(folder + sep) || statSync(from).size > 32 << 20) continue;
        const to = join(dir, `sound-${mine}-${Math.random().toString(36).slice(2)}.wav`);
        await new Promise((ok, no) => execFile('ffmpeg', ['-v', 'error', '-y', '-protocol_whitelist', 'file', '-i', 'file:' + from, '-vn', '-ac', '2', '-ar', '48000', '-c:a', 'pcm_s16le', to], {timeout: 15000}, e => e ? no(e) : ok()));
        if (mine !== sound) return void rm(to, {force: true});
        out({type: 'anki-sound', path: to});
      } catch { // A missing sound leaves the card usable.
      }
    }
  }
  // One card page at a time; a newer one replaces any that has not started.
  function draw() {
    const mine = ++turn;
    queue = queue.then(async () => {
      if (mine !== turn || !card || !view) return;
      const path = join(dir, 'card.html');
      await writeFile(path + '.part', cardPage(card, side, look), {mode: 0o600});
      await rename(path + '.part', path);
      if (shown && await page.again()) return;
      shown = true;
      await page.open({path, folder: existsSync(media()) ? media() : null, net: false, id: mine, ...view});
    }).catch(() => {});
  }
  function start() {
    file = collection();
    if (!file) return out({type: 'anki-state', state: 'none', detail: ''});
    if (!existsSync('/usr/bin/python3')) return out({type: 'anki-state', state: 'error', detail: 'Python is missing.'});
    const p = child = spawn('/usr/bin/python3', ['-I', join(here, 'anki_host.py'), file, backups], {stdio: ['pipe', 'pipe', 'pipe']});
    let log = '';
    p.stderr.on('data', d => log = (log + d).slice(-2000));
    p.stdin.on('error', () => {});
    p.once('error', () => {});
    p.once('close', () => {
      if (child !== p) return;
      child = null;
      out({type: 'anki-state', state: 'error', detail: /No module named .?anki/.test(log) ? 'Anki is not installed.' : 'Anki stopped. ' + log.trim().split('\n').at(-1)});
    });
    createInterface({input: p.stdout}).on('line', line => {
      if (child !== p) return;
      const m = JSON.parse(line);
      if (m.type !== 'anki-card') {
        if (m.type === 'anki-done' || (m.type === 'anki-state' && m.state !== 'open')) {
          card = null;
          speak([]);
        }
        return out(m);
      }
      card = m;
      side = 'question';
      draw();
      const {css, question, answer, soundsQ, soundsA, ...rest} = m;
      out({...rest, sounds: soundsQ.length + soundsA.length, media: rest.front === ''});
      speak(m.autoplay ? soundsQ : []);
    });
    return true;
  }
  const ask = m => child?.stdin.write(JSON.stringify(m) + '\n');
  return {
    async command(m) {
      const op = m.op.slice(5);
      if (op === 'open') {
        if (m.view) view = m.view;
        if (child || start()) ask({op: 'open'});
      } else if (op === 'close') {
        card = null;
        shown = false;
        ++turn;
        page.close();
        speak([]);
        ask({op: 'close'});
      } else if (op === 'flip') {
        if (!card || side === 'answer') return;
        side = 'answer';
        draw();
        if (card.autoplay) speak(card.soundsA);
      } else if (op === 'replay') {
        if (card) speak(side === 'question' ? card.soundsQ : card.replayq ? [...card.soundsQ, ...card.soundsA] : card.soundsA);
      } else if (op === 'look') {
        look = m;
        if (card) draw();
      } else if (op === 'size') {
        view = {w: m.w, h: m.h, scale: m.scale};
        if (shown) await page.resize(view);
        else draw();
      } else if (op === 'ack') page.ack();
      else if (op === 'input') await page.input(m);
      else if (op === 'pause') await page.pause(!!m.on);
      else if (op === 'copy') {
        const text = await page.evaluate('String(getSelection())');
        if (text) out({type: 'anki-copied', text});
      } else if (['study', 'next', 'decks', 'answer', 'undo', 'practice'].includes(op)) {
        if (op === 'decks') {
          card = null;
          speak([]);
        }
        ask({...m, op});
      }
    },
    close() {
      page.close();
      child?.stdin.end(); // It closes the collection and leaves.
    }
  };
}
