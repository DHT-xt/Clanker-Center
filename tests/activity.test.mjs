// The streak: study days and Anki's history become days, and Anki's file is only read.
import assert from 'node:assert/strict';
import {createHash} from 'node:crypto';
import {mkdtempSync, readdirSync, readFileSync, rmSync} from 'node:fs';
import {tmpdir} from 'node:os';
import {join} from 'node:path';
import {DatabaseSync} from 'node:sqlite';

import {activityHost, readAnki, streaks} from '../gateway/activity.mjs';
assert.deepEqual(streaks(new Set(['2027-01-01', '2027-01-02', '2027-01-04', '2027-01-05', '2027-01-06']), '2027-01-07'), {streak: 3, best: 3}); // Today is not over yet.
assert.deepEqual(streaks(new Set(['2026-12-31', '2027-01-01', '2027-01-04']), '2027-01-07'), {streak: 0, best: 2});
assert.deepEqual(streaks(new Set(), '2027-01-07'), {streak: 0, best: 0});
const root = mkdtempSync(join(tmpdir(), 'clanker-activity-')), path = join(root, 'collection.anki2'), at = (...v) => new Date(...v).getTime();
const db = new DatabaseSync(path), now = at(2027, 0, 7, 12);
db.exec(`create table revlog (id integer primary key, ease integer); create table col (crt integer); create table cards (queue integer, due integer);
create table config (key text, val blob); insert into config values ('rollover', cast('4' as blob)); insert into col values (${at(2027, 0, 1, 4) / 1000});
insert into revlog values (${at(2027, 0, 6, 9)}, 3), (${at(2027, 0, 7, 2)}, 3), (${at(2027, 0, 7, 9)}, 1), (${at(2027, 0, 7, 10)}, 0);
insert into cards values (2, 6), (2, 7), (1, ${now / 1000 - 5}), (0, 1), (-1, 1)`);
db.close();
const sum = () => createHash('sha256').update(readFileSync(path)).digest('hex'), before = sum(), files = readdirSync(root).length;
assert.deepEqual(readAnki(path, now), {cards: {'2027-01-06': 2, '2027-01-07': 1}, waiting: 2}); // Two in the morning still belongs to the day before.
assert.equal(sum(), before);
assert.equal(readdirSync(root).length, files);
let last;
const host = activityHost(e => last = e, () => [{date: '2027-01-05', review: false}, {date: '2027-01-06', review: true}], root, {find: () => path, today: () => '2027-01-07'});
await host.command({});
assert.deepEqual([last.streak, last.best, last.total, last.active, last.anki.found], [3, 3, 4, 3, true]);
assert.deepEqual(last.days[1], {date: '2027-01-06', study: 0, reviews: 1, cards: 2});
// While Anki holds the collection the last reading stands.
const other = activityHost(e => last = e, () => [], root, {find: () => join(root, 'busy.anki2'), today: () => '2027-01-07'});
await other.command({});
assert.deepEqual([last.streak, last.anki.fresh, last.anki.waiting], [2, false, -1]);
rmSync(root, {recursive: true});
console.log('OK: streaks, days of Anki, untouched collection, last reading while busy');
