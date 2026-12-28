// Runs build/check-frames in a visible window on the private accelerated screen, so nothing appears on the desktop,
// and checks that every frame that reached the screen is one the interface really drew.
import {mkdtempSync, readFileSync, rmSync, writeFileSync} from 'node:fs';
import {join} from 'node:path';

import {appHost} from '../gateway/app.mjs';

const dir = mkdtempSync(join(process.env.XDG_RUNTIME_DIR, 'clanker-frames-')), passes = [[]];
let done;
const ended = new Promise(r => done = r);
const pixel = (f, x, y) => 16 + (y * f.readUInt32LE(8) + x) * 4;
const divider = f => [[20, 20], [900, 500], [1700, 900]].every(([x, y]) => (at => f[at] > 200 && f[at + 1] < 60 && f[at + 2] > 200)(pixel(f, x, y)));
const host = appHost(dir, e => {
  if (e.type === 'page-frame') {
    const f = readFileSync(e.path);
    host.ack();
    if (f.readUInt32LE(8) !== 1876) return;
    if (!divider(f)) passes.at(-1).push(f);
    else if (passes.at(-1).length) passes.push([]);
  }
  if (e.type === 'page-error') done(e);
});
setTimeout(() => done({reason: 'timeout'}), 80000).unref();
for (const signal of ['SIGTERM', 'SIGINT']) process.on(signal, () => (host.close(), process.exit(1)));
await host.open({path: join(process.cwd(), 'build/check-frames'), id: 1, mode: 'accelerated', backend: 'gamescope-wayland', w: 1876, h: 998, scale: 1});
const end = await ended;
host.close();
await new Promise(r => setTimeout(r, 300));
rmSync(dir, {recursive: true, force: true});
// Pixels that differ clearly, sampled over the whole picture.
const differ = (a, b) => {
  let n = 0;
  for (let i = 16; i + 2 < a.length; i += 12) n += Math.abs(a[i] - b[i]) + Math.abs(a[i + 1] - b[i + 1]) + Math.abs(a[i + 2] - b[i + 2]) > 24;
  return n;
};
passes.shift(); // Start-up
if (!passes.at(-1)?.length) passes.pop();
if (end.reason !== "closed") console.log((end.detail ?? "").trim());
console.log(end.reason, passes.map(p => p.length).join(' '));
let wrong = passes.length !== 12;
for (let look = 0; look * 4 + 3 < passes.length; ++look) {
  const [calm, loose, synced] = passes.slice(look * 4 + 1, look * 4 + 4);
  const score = list => list.map(f => Math.min(...calm.map(c => differ(f, c))));
  const a = score(loose), b = score(synced);
  console.log(['PSO J318.5', 'Jupiter', 'ASCII Void'][look].padEnd(11), 'without', a.join(' '), '| with', b.join(' '));
  if (process.env.KEEP) writeFileSync(join('build/live', `worst${look}.raw`), loose[a.indexOf(Math.max(...a))]);
  wrong ||= b.length < 6 || Math.max(...b) > 40;
}
if (!wrong) console.log('OK: consecutive frames stay separate in every style');
process.exit(wrong ? 1 : 0);
