// The study page's helper on a throwaway copy of a collection: node tests/anki.test.mjs profile-folder [picture-folder]
// The media folder is only linked, and nothing in the original is written.
import assert from 'node:assert/strict';
import {copyFileSync, mkdirSync, mkdtempSync, readFileSync, rmSync, statSync, symlinkSync, writeFileSync} from 'node:fs';
import {tmpdir} from 'node:os';
import {join} from 'node:path';

import {ankiHost, cardPage} from '../gateway/anki.mjs';

const from = process.argv[2], pictures = process.argv[3], dir = mkdtempSync(join(tmpdir(), 'clanker-anki-'));
const real = join(from, 'collection.anki2'), before = statSync(real);
copyFileSync(real, join(dir, 'collection.anki2'));
symlinkSync(join(from, 'collection.media'), join(dir, 'collection.media'));
mkdirSync(join(dir, 'work'));
assert.ok(cardPage({question: '[anki:play:q:0]<b>x</b>[[type:A]]', css: '', ord: 1}, 'question', {}).includes('https://play.invalid/q/0'));
const events = [];
let frame = null, count = 0;
const host = ankiHost(join(dir, 'work'), e => {
  events.push(e);
  if (e.type === 'anki-frame') {
    frame = readFileSync(e.path);
    ++count;
    rmSync(e.path);
    host.command({op: 'anki-ack'});
  }
}, () => join(dir, 'collection.anki2'), join(dir, 'backups'));
const sleep = ms => new Promise(r => setTimeout(r, ms));
const next = async (type, act, ms = 15000) => {
  const at = events.length;
  await act();
  for (const end = Date.now() + ms; Date.now() < end; await sleep(10)) {
    const e = events.slice(at).find(e => e.type === type);
    if (e) return e;
  }
  throw Error(`timeout: ${type} ${JSON.stringify(events.slice(-4)).slice(0, 600)}`);
};
const still = async name => { // Wait for the lossless picture of the resting page.
  for (const end = Date.now() + 8000; Date.now() < end; await sleep(60)) if (frame?.readUInt32BE(0) === 0x89504e47) break;
  assert.equal(frame?.readUInt32BE(0), 0x89504e47, 'no still picture');
  if (pictures) writeFileSync(join(pictures, name + '.png'), frame);
  frame = null;
};
const send = m => host.command(m);
try {
  await send({op: 'anki-look', bg: '#101012', fg: '#f2f2f4', link: '#9ab4ff'});
  await send({op: 'anki-size', w: 760, h: 560, scale: 1});
  const open = await next('anki-state', () => send({op: 'anki-open'}));
  assert.equal(open.state, 'open');
  let n = 0;
  for (const d of open.decks.filter(d => !d.parent)) {
    const start = Date.now(), card = await next('anki-card', () => send({op: 'anki-study', deck: d.id}));
    assert.ok(!('question' in card) && card.next.length === 4);
    await next('anki-frame', () => {});
    console.log(d.name.padEnd(36), 'card', Date.now() - start, 'ms');
    await still(`card-${n}-q`);
    const flip = Date.now(), sound = card.sounds ? next('anki-sound', () => {}, 6000).catch(() => null) : null;
    await next('anki-frame', () => send({op: 'anki-flip'}));
    console.log('  answer', Date.now() - flip, 'ms, sounds', card.sounds);
    await still(`card-${n++}-a`);
    await sound;
  }
  const heard = events.filter(e => e.type === 'anki-sound');
  assert.ok(heard.length && readFileSync(heard[0].path).toString('latin1', 0, 4) === 'RIFF');
  const card = await next('anki-card', () => send({op: 'anki-study', deck: open.decks.find(d => d.review).id}));
  const after = await next('anki-card', () => send({op: 'anki-answer', card: card.id, rating: 3}));
  assert.equal(after.today, card.today + 1);
  assert.equal((await next('anki-card', () => send({op: 'anki-undo'}))).id, card.id);
  await still('last');
  await send({op: 'anki-input', kind: 'move', x: 300, y: 200});
  assert.equal((await next('anki-state', () => send({op: 'anki-close'}))).state, 'closed');
  assert.deepEqual([before.mtimeMs, before.size], [statSync(real).mtimeMs, statSync(real).size]);
  console.log('OK: cards, answers, sounds and undo; the original collection is untouched');
} finally {
  host.close();
  await sleep(500);
  rmSync(dir, {recursive: true, force: true});
}
process.exit(0);
