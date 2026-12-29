// Study folders: plans and days from the agent are checked, progress is kept, requests are worded.
import assert from 'node:assert/strict';
import {existsSync, mkdtempSync, readFileSync, rmSync, writeFileSync} from 'node:fs';
import {tmpdir} from 'node:os';
import {join} from 'node:path';

import {addDays, courseHost, readDay, readPlan} from '../gateway/course.mjs';
const root = mkdtempSync(join(tmpdir(), 'clanker-study-')), events = [];
let day = '2027-01-04';
const host = courseHost(e => events.push(structuredClone(e)), root, () => day), run = (op, m = {}) => host.command({op: 'course-' + op, id: 'cpp', ...m});
const last = type => events.findLast(e => e.type === type), course = () => last('courses').items[0];
assert.equal(addDays('2027-01-31', 1), '2027-02-01');
await run('list');
assert.deepEqual(last('courses').items, []);
await run('new', {subject: 'C++', note: 'For games'});
assert.ok(last('course-prompt').text.startsWith('C++\n\nFor games') && last('course-prompt').text.includes(join(root, 'cpp', 'guide.md')));
assert.ok(readFileSync(join(root, 'cpp/guide.md'), 'utf8').includes(join(root, 'cpp')));
assert.deepEqual([course().title, course().topics, course().error], ['C++', [], '']);
await run('chat', {chat: 'agent:main:dashboard:x'});
assert.equal(course().chat, 'agent:main:dashboard:x');
// A half-written plan is an error, not a crash; doubtful parts of a good one are left out.
writeFileSync(join(root, 'cpp/plan.json'), '{"topics": [');
await run('list');
assert.ok(course().error);
const topics = [{id: 'a', title: 'Types', why: 'Base', hours: 2}, {id: 'b', title: '`Pointers`', hours: 3}, {id: 'b', title: 'Twice'}, {title: ''}];
const write = days => writeFileSync(join(root, 'cpp/plan.json'), JSON.stringify({title: 'C++ from zero', summary: 'S', topics, days, recommend: {span: 'month', why: 'W'}}));
write();
await run('list');
assert.deepEqual([course().topics.map(t => t.id), course().recommend.span, course().error], [['a', 'b'], 'month', '']);
await run('topic', {topic: 'a', on: false});
await run('ask', {step: 'plan', span: 'week', start: '2027-01-04', week: 3, minutes: 60});
assert.match(last('course-prompt').text, /1 week, from 2027-01-04 to 2027-01-10[\s\S]*3 days a week, 60 minutes[\s\S]*Topics: Pointers$/);
write([{n: 2, date: '2027-01-06', title: 'Two', topics: ['b', 'zz']}, {n: 1, date: '2027-01-04', title: 'One', goals: ['g']}, {n: 3, date: 'soon'}, {n: 3, date: '2027-01-08', title: 'Three', review: true}]);
writeFileSync(join(root, 'cpp/days/001.json'), JSON.stringify({lesson: '# L', test: [{q: 'Q1', options: ['right', 'x', 'y'], answer: 0, why: 'because'}, {q: 'Q2', options: ['x', 'right'], answer: 1}, {q: 'bad', options: ['only'], answer: 0}, {q: 'bad', options: ['a', 'b'], answer: 5}]}));
await run('list');
assert.deepEqual(course().days.map(d => [d.n, d.ready, d.topics]), [[1, true, []], [2, false, ['b']], [3, false, []]]);
await run('day', {day: 1});
const test = last('course-day').test;
assert.deepEqual(test.map(t => t.options[t.answer]), ['right', 'right']); // Shuffled, but still the right one
assert.deepEqual(readDay(readFileSync(join(root, 'cpp/days/001.json'), 'utf8')).test, test);
const lead = new Set(Array.from({length: 30}, (_, i) => readDay(JSON.stringify({test: [{q: 'q' + i, options: ['r', 'a', 'b', 'c'], answer: 0}]})).test[0].answer));
assert.ok(lead.size > 2);
await run('done', {day: 1, on: true, answers: [test[0].answer, 1 - test[1].answer]});
assert.deepEqual([course().days[0].done, course().days[0].score, course().days[0].total, last('course-day').answers.length], [true, 1, 2, 2]);
assert.deepEqual(JSON.parse(readFileSync(join(root, 'cpp/progress.json'), 'utf8')).done[0].missed.map(x => [x.q, x.right]), [['Q2', 'right']]);
await run('ask', {step: 'mistakes', day: 1});
assert.match(last('course-prompt').text, /1 of 2[\s\S]*Q2[\s\S]*I chose: x\n  Right: right/);
// A length worked out from the hours
await run('ask', {step: 'plan', span: 'fit', length: 70, start: '2027-01-04', week: 7, minutes: 60});
assert.match(last('course-prompt').text, /Time: 10 weeks, from 2027-01-04 to 2027-03-14/);
// Everything done stays on record: a repeated test too, a mistaken tick not.
assert.deepEqual(host.record(), [{date: '2027-01-04', review: false}]);
// Coming back late moves what is left; days done keep their date.
day = '2027-01-10';
await run('resume');
assert.deepEqual(course().days.map(d => d.date), ['2027-01-04', '2027-01-10', '2027-01-12']);
await run('resume');
assert.equal(course().days[1].date, '2027-01-10');
await run('done', {day: 2, on: true});
await run('done', {day: 2, on: false});
assert.equal(course().days[1].done, false);
assert.equal(host.record().length, 1);
await run('done', {day: 1, on: true, answers: [0]});
assert.equal(last('course-failed').op, 'course-done');
await host.command({op: 'course-day', id: '../../etc', day: 1});
assert.equal(last('course-failed').id, '../../etc');
assert.throws(() => readPlan('{"topics":[]}'));
await run('watch', {on: true});
await run('day', {day: 2});
writeFileSync(join(root, 'cpp/days/002.json'), '{"lesson":"Now"}');
await new Promise(r => setTimeout(r, 1500));
assert.equal(last('course-day').lesson, 'Now'); // Shows up by itself
assert.equal(course().days[1].ready, true);
await run('watch', {on: false});
host.close();
rmSync(root, {recursive: true});
assert.ok(!existsSync(root));
console.log('OK: subjects, topics, plan, days, shuffled tests, progress, resuming, broken files, safe folder names');
