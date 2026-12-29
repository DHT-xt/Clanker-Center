// What was done on each day: study days from the subjects, reviews from Anki's own history. For the streak on the profile.
// Anki's collection is only ever read here, and never while another program holds it: then the last reading is used.
import {existsSync, readFileSync, renameSync, writeFileSync} from 'node:fs';
import {join} from 'node:path';
import {DatabaseSync} from 'node:sqlite';
import {pathToFileURL} from 'node:url';

import {findCollection} from './anki.mjs';
import {addDays, localDay} from './course.mjs';

export function readAnki(path, now = Date.now()) {
  // With no write-ahead log beside it the file is at rest, and reading it as unchanging leaves no trace.
  const url = pathToFileURL(path);
  url.search = existsSync(path + '-wal') ? '?mode=ro' : '?mode=ro&immutable=1';
  const db = new DatabaseSync(url, {readOnly: true});
  try {
    let rollover = 4;
    try {
      const v = db.prepare("select val from config where key = 'rollover'").get();
      if (v) rollover = JSON.parse(Buffer.from(v.val).toString());
    } catch {
    }
    const cards = {}; // Anki's day begins at the rollover hour, not at midnight.
    for (const {id} of db.prepare('select id from revlog where ease > 0').iterate()) {
      const day = localDay(new Date(id - rollover * 36e5));
      cards[day] = (cards[day] ?? 0) + 1;
    }
    const today = Math.floor((now / 1000 - db.prepare('select crt from col').get().crt) / 86400);
    const waiting = db.prepare('select count(*) n from cards where (queue = 1 and due <= ?) or (queue in (2, 3) and due <= ?)').get(Math.floor(now / 1000), today).n;
    return {cards, waiting};
  } finally {
    db.close();
  }
}
// A day counts when anything was done. Today does not break the row before it is over.
export function streaks(done, today) {
  let streak = 0, best = 0, run = 0, before = '';
  for (let d = done.has(today) ? today : addDays(today, -1); done.has(d); d = addDays(d, -1)) ++streak;
  for (const d of [...done].sort()) {
    run = before && addDays(before, 1) === d ? run + 1 : 1;
    best = Math.max(best, run);
    before = d;
  }
  return {streak, best};
}
export function activityHost(out, study, root, {find = findCollection, today = localDay} = {}) {
  const store = join(root, 'anki-days.json');
  let kept = {cards: {}, waiting: -1};
  try {
    kept = {...kept, ...JSON.parse(readFileSync(store, 'utf8'))};
  } catch {
  }
  function show() {
    const path = find();
    let fresh = false;
    if (path) try {
      kept = readAnki(path);
      fresh = true;
      if (existsSync(root)) {
        writeFileSync(store + '.new', JSON.stringify(kept), {mode: 0o600});
        renameSync(store + '.new', store);
      }
    } catch { // In use, or a kind of collection this does not know
    }
    const days = new Map(), at = date => days.get(date) ?? days.set(date, {date, study: 0, reviews: 0, cards: 0}).get(date);
    for (const d of study()) ++at(d.date)[d.review ? 'reviews' : 'study'];
    for (const [date, n] of Object.entries(kept.cards)) at(date).cards += n;
    const now = today(), from = addDays(now, -370);
    // An Anki day is one task, however many cards it had.
    const tasks = d => d.study + d.reviews + (d.cards ? 1 : 0), all = [...days.values()];
    const year = all.filter(d => d.date > addDays(now, -365) && d.date <= now);
    out({type: 'activity', today: now, ...streaks(new Set(all.map(d => d.date)), now), total: year.reduce((sum, d) => sum + tasks(d), 0), active: year.length,
      days: all.filter(d => d.date >= from).sort((a, b) => a.date < b.date ? -1 : 1), anki: {found: !!path, fresh, waiting: fresh ? kept.waiting : -1}});
  }
  return {command: async () => show()};
}
