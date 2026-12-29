// Study: one folder per subject. The agent writes the plan and the days there; this checks them, keeps the progress and
// words the requests. Nothing here talks to OpenClaw: the view sends the requests through the subject's own conversation.
import {execFile} from 'node:child_process';
import {createHash} from 'node:crypto';
import {existsSync, mkdirSync, readdirSync, readFileSync, renameSync, statSync, writeFileSync} from 'node:fs';
import {homedir} from 'node:os';
import {join} from 'node:path';

export const studyFolder = () => process.env.CLANKER_STUDY || join(process.env.XDG_DATA_HOME || join(homedir(), '.local/share'), 'clanker-center/study');
const text = (v, max = 400) => typeof v === 'string' ? v.replace(/\r\n?/g, '\n').trim().slice(0, max) : '';
// Titles, goals and reasons are shown as plain words, whatever the agent marked in them.
const line = (v, max = 200) => text(v, max * 2).replace(/`+|\*\*|__/g, '').replace(/\s+/g, ' ').trim().slice(0, max);
const list = v => Array.isArray(v) ? v : [];
const isDate = v => typeof v === 'string' && /^\d{4}-\d\d-\d\d$/.test(v) && !Number.isNaN(Date.parse(v));
const pad = n => String(n).padStart(3, '0');
export const spans = {week: {days: 7, name: '1 week'}, month: {days: 30, name: '1 month'}, quarter: {days: 91, name: '3 months'}};
export const localDay = (at = new Date()) => `${at.getFullYear()}-${String(at.getMonth() + 1).padStart(2, '0')}-${String(at.getDate()).padStart(2, '0')}`;
export const addDays = (date, n) => new Date(Date.parse(date) + n * 864e5).toISOString().slice(0, 10);
const between = (a, b) => Math.round((Date.parse(b) - Date.parse(a)) / 864e5);

export const guide = folder => `# Study guide

This folder belongs to one subject the person is studying in Clanker Center. The app shows these files as a study page, so
write exactly this format, as valid JSON in UTF-8, and only inside this folder:

    ${folder}

Write in the language the person uses in this conversation. If a request is only a subject name, use the language they
normally use with you. In the chat, answer in two or three sentences: the content belongs in the files, not in the chat.
Only the lesson, questions, options and answers may use Markdown, with inline code and fenced code blocks; titles, goals and
reasons are plain text. Do not change course.json or progress.json.

## Step 1: separate the topics

If you cannot tell the level or the goal, ask once with ask_user: at most two short questions, each with ready options.
Then write plan.json with the topics in the order they should be studied (4 to 20, each a real piece of the subject):

    {"title": "C++ from zero",
     "summary": "One or two sentences: where this leads.",
     "topics": [{"id": "pointers", "title": "Pointers and references", "why": "One sentence.", "hours": 3}],
     "recommend": {"span": "month", "why": "One sentence."}}

\`span\` is "week", "month" or "quarter" (three months). Recommend the one that fits the amount of work. Do not make days yet:
the person first unticks what they do not want and chooses the time in the app.

## Step 2: make the study plan

The request says the first date, how long, days a week, minutes a day and which topics stay. Keep what plan.json has and add:

    "days": [{"n": 1, "date": "2027-01-04", "title": "What a pointer holds", "topics": ["pointers"],
              "goals": ["Read an address", "Use * and &"], "review": false}]

- Number the days from 1 without gaps, with rising dates inside the period and the asked days a week.
- Make each day fit the minutes. Every topic that stays appears.
- Bring topics back after about 1, 3, 7, 14 and 30 days, mixed into later days or as days with "review": true.
- The last day is a final test.

Then prepare days 1 to 3 as in step 3. The app asks for the others when they are due.

## Step 3: prepare a day

Read progress.json first: it has the days done and the questions missed. Come back to what was missed.
Write days/001.json (three digits, the number of the day):

    {"lesson": "Markdown. What to learn that day, with small examples, sized for the minutes.",
     "test": [{"q": "What does &x give?", "options": ["The address of x", "The value of x", "A copy of x"], "answer": 0, "why": "One sentence."}]}

- 4 to 8 questions, 2 to 5 options each, exactly one right. \`answer\` is its position, from 0. Make the wrong ones plausible.
- The app shuffles the options, so never write "the first option", "all of the above" or letters.
- Review days have a short lesson and more questions, from different topics.

After writing, read each file back and check that it parses.
`;
// Agents like to put the right answer first. The order here depends on the question alone, so it stays the same.
function shuffled(q, options, answer) {
  const rank = i => createHash('sha256').update(q + '\0' + options[i] + '\0' + i).digest('hex');
  const order = options.map((_, i) => i).sort((a, b) => rank(a) < rank(b) ? -1 : 1);
  return {options: order.map(i => options[i]), answer: order.indexOf(answer)};
}
export function readPlan(raw) {
  const p = JSON.parse(raw), seen = new Set(), topics = [], days = [];
  for (const [i, t] of list(p.topics).slice(0, 40).entries()) {
    const id = line(t?.id, 60) || `topic-${i + 1}`, title = line(t?.title);
    if (!title || seen.has(id)) continue;
    seen.add(id);
    topics.push({id, title, why: line(t.why, 300), hours: Number.isFinite(t.hours) ? Math.max(0, Math.min(999, t.hours)) : 0});
  }
  for (const d of list(p.days).slice(0, 400)) {
    if (!isDate(d?.date) || !Number.isInteger(d.n) || d.n < 1 || d.n > 999 || days.some(x => x.n === d.n)) continue;
    days.push({n: d.n, date: d.date, title: line(d.title) || `Day ${d.n}`, topics: list(d.topics).map(x => line(x, 60)).filter(x => seen.has(x)), goals: list(d.goals).map(x => line(x, 240)).filter(Boolean).slice(0, 8), review: !!d.review});
  }
  days.sort((a, b) => a.n - b.n);
  if (!topics.length) throw Error('topics');
  return {title: line(p.title, 120), summary: text(p.summary, 600), topics, days, recommend: {span: spans[p.recommend?.span] ? p.recommend.span : '', why: line(p.recommend?.why, 300)}};
}
export function readDay(raw) {
  const d = JSON.parse(raw), test = [];
  for (const t of list(d.test).slice(0, 30)) {
    const q = text(t?.q, 2000), options = list(t?.options).map(o => text(o, 600));
    if (!q || options.length < 2 || options.length > 6 || options.some(o => !o) || !Number.isInteger(t.answer) || !options[t.answer]) continue;
    test.push({q, ...shuffled(q, options, t.answer), why: text(t.why, 1000)});
  }
  const lesson = text(d.lesson, 60000);
  if (!lesson && !test.length) throw Error('empty');
  return {lesson, test};
}
export function courseHost(out, root = studyFolder(), today = localDay) {
  const at = (id, ...more) => {
    if (!/^[a-z0-9-]{1,60}$/.test(id ?? '')) throw Error('id');
    return join(root, id, ...more);
  };
  const save = (path, data) => {
    writeFileSync(path + '.new', JSON.stringify(data, null, 2) + '\n', {mode: 0o600});
    renameSync(path + '.new', path);
  };
  const load = id => {
    const c = JSON.parse(readFileSync(at(id, 'course.json'), 'utf8'));
    return {subject: '', note: '', chat: '', agent: '', created: 0, start: '', span: '', week: 5, minutes: 40, off: [], done: {}, shifts: [], model: '', ...c, id};
  };
  const names = () => {
    try {
      return readdirSync(root).filter(id => /^[a-z0-9-]{1,60}$/.test(id) && existsSync(join(root, id, 'course.json')));
    } catch {
      return [];
    }
  };
  const dayPath = (id, n) => at(id, 'days', pad(n) + '.json');
  function plan(id) {
    const path = at(id, 'plan.json');
    if (!existsSync(path)) return {plan: null, error: ''};
    try {
      return {plan: readPlan(readFileSync(path, 'utf8')), error: ''};
    } catch {
      return {plan: null, error: 'The plan file cannot be read.'};
    }
  }
  function show(id) {
    const c = load(id), {plan: p, error} = plan(id);
    const days = (p?.days ?? []).map(d => {
      // Days still to do move along when the person takes the plan up again later.
      const by = c.done[d.n] ? 0 : c.shifts.reduce((sum, s) => sum + (d.n >= s.from ? s.by : 0), 0), done = c.done[d.n];
      return {...d, date: done?.date || addDays(d.date, by), ready: existsSync(dayPath(id, d.n)), done: !!done, score: done?.score ?? 0, total: done?.total ?? 0};
    });
    return {id, folder: at(id), subject: c.subject, note: c.note, chat: c.chat, model: c.model, created: c.created, start: c.start, span: c.span, week: c.week, minutes: c.minutes, off: c.off, error,
      title: p?.title || c.subject, summary: p?.summary ?? '', topics: p?.topics ?? [], recommend: p?.recommend ?? {span: '', why: ''}, days};
  }
  let last = '', timer, opened = null, openedAt = 0;
  function all(force = false) {
    const items = names().flatMap(id => {
      try {
        return [show(id)];
      } catch {
        return [];
      }
    }).sort((a, b) => b.created - a.created);
    const now = JSON.stringify([today(), items]);
    if (force || now !== last) out({type: 'courses', today: today(), items});
    last = now;
  }
  const mtime = path => {
    try {
      return statSync(path).mtimeMs;
    } catch {
      return 0;
    }
  };
  function showDay(id, n) {
    const path = dayPath(id, n), e = {type: 'course-day', id, day: n, ready: false, lesson: '', test: [], answers: [], error: ''};
    opened = {id, n};
    openedAt = mtime(path);
    if (openedAt) try {
      Object.assign(e, readDay(readFileSync(path, 'utf8')), {ready: true});
      const old = load(id).done[n];
      if (old?.answers?.length === e.test.length) e.answers = old.answers;
    } catch {
      e.error = 'This day cannot be read.';
    }
    out(e);
  }
  // What the agent may read: which days are done and what was missed.
  function note(id, c) {
    save(at(id, 'progress.json'), {today: today(), done: Object.entries(c.done).map(([n, d]) => ({day: +n, date: d.date, right: d.score, questions: d.total, missed: d.missed ?? []}))});
  }
  const change = (id, f) => {
    const c = load(id);
    f(c);
    save(at(id, 'course.json'), c);
    return c;
  };
  // Everything ever done, kept apart from the subjects so that deleting one does not erase the days behind it.
  function record() {
    let log = {};
    try {
      log = JSON.parse(readFileSync(join(root, 'activity.json'), 'utf8'));
    } catch {
    }
    for (const id of names()) try { // Days done before this was recorded
      const c = load(id), p = Object.keys(c.done).length ? plan(id).plan : null;
      for (const [n, d] of Object.entries(c.done)) if (isDate(d.date)) log[`${id}:${n}:${d.date}`] ??= {date: d.date, review: !!p?.days.find(x => x.n === +n)?.review};
    } catch {
    }
    return log;
  }
  const ops = {
    'course-list': () => all(true),
    'course-watch'(m) {
      clearInterval(timer);
      timer = null;
      if (!m.on) return;
      all(true);
      timer = setInterval(() => {
        all();
        if (opened && mtime(dayPath(opened.id, opened.n)) !== openedAt) showDay(opened.id, opened.n);
      }, 1200);
      timer.unref();
    },
    'course-new'(m) {
      const subject = line(m.subject, 160);
      if (!subject || existsSync(at(m.id))) throw Error('new');
      mkdirSync(at(m.id, 'days'), {recursive: true, mode: 0o700});
      const c = {subject, note: text(m.note, 1000), chat: '', created: Date.now(), start: '', span: '', week: 5, minutes: 40, off: [], done: {}, shifts: [], model: line(m.model, 200)};
      save(at(m.id, 'course.json'), c);
      note(m.id, c);
      writeFileSync(at(m.id, 'guide.md'), guide(at(m.id)));
      all(true);
      ops['course-ask']({id: m.id, step: 'topics'});
    },
    'course-chat'(m) {
      change(m.id, c => c.chat = text(m.chat, 300));
      all(true);
    },
    'course-topic'(m) {
      change(m.id, c => c.off = m.on ? c.off.filter(x => x !== m.topic) : [...new Set([...c.off, line(m.topic, 60)])]);
      all(true);
    },
    'course-day': m => showDay(m.id, m.day),
    'course-shut': () => opened = null,
    'course-done'(m) { // With a test, the answers decide the score; without one the day is only ticked.
      if (!Number.isInteger(m.day)) throw Error('day');
      const c = change(m.id, c => {
        const log = record();
        if (!m.on) {
          const old = c.done[m.day]; // A tick by mistake never happened. A test that was answered did, also when it is tried again.
          if (old && !old.total) delete log[`${m.id}:${m.day}:${old.date}`];
          delete c.done[m.day];
          return save(join(root, 'activity.json'), log);
        }
        const done = {date: today(), score: 0, total: 0, answers: [], missed: []};
        if (list(m.answers).length) {
          const {test} = readDay(readFileSync(dayPath(m.id, m.day), 'utf8'));
          if (m.answers.length !== test.length || !m.answers.every(Number.isInteger)) throw Error('answers');
          Object.assign(done, {answers: m.answers, total: test.length, score: test.filter((t, i) => t.answer === m.answers[i]).length});
          done.missed = test.flatMap((t, i) => t.answer === m.answers[i] ? [] : [{q: t.q, chose: t.options[m.answers[i]] ?? '', right: t.options[t.answer]}]);
        }
        c.done[m.day] = done;
        log[`${m.id}:${m.day}:${done.date}`] = {date: done.date, review: !!plan(m.id).plan?.days.find(d => d.n === m.day)?.review};
        save(join(root, 'activity.json'), log);
      });
      note(m.id, c);
      all(true);
      showDay(m.id, m.day);
    },
    'course-resume'(m) { // The next day becomes today, the ones after it keep their distance.
      const next = show(m.id).days.find(d => !d.done), by = next ? between(next.date, today()) : 0;
      if (by > 0) change(m.id, c => c.shifts.push({from: next.n, by}));
      all(true);
    },
    'course-ask'(m) {
      const c = load(m.id), folder = at(m.id), where = `\`${join(folder, 'guide.md')}\``;
      let ask = '';
      writeFileSync(at(m.id, 'guide.md'), guide(folder)); // Always the current rules
      if (m.step === 'topics') ask = `${c.subject}\n\n${c.note ? c.note + '\n\n' : ''}I want to study this. Follow step 1 of ${where} and separate the topics.`;
      else if (m.step === 'plan') {
        // A length worked out from the hours, or one of the fixed ones
        const own = m.span === 'fit' && Number.isInteger(m.length) ? Math.max(3, Math.min(364, m.length)) : 0;
        const span = own ? 'fit' : spans[m.span] ? m.span : 'month', long = own || spans[span].days, name = own ? own % 7 || own < 14 ? `${own} days` : `${own / 7} weeks` : spans[span].name;
        const start = isDate(m.start) ? m.start : today(), p = plan(m.id).plan;
        const week = Math.max(1, Math.min(7, m.week | 0 || 5)), minutes = Math.max(10, Math.min(240, m.minutes | 0 || 40));
        change(m.id, c => Object.assign(c, {span, start, week, minutes, shifts: []}));
        const keep = (p?.topics ?? []).filter(t => !c.off.includes(t.id));
        ask = `Follow step 2 of ${where} and make my study plan.\n\n- Time: ${name}, from ${start} to ${addDays(start, long - 1)}\n- ${week} days a week, ${minutes} minutes a day\n- Topics: ${keep.length === p?.topics.length ? 'all of them' : keep.map(t => t.title).join('; ')}`;
        if (Object.keys(c.done).length) ask += '\n- Days already done keep their number, date and file. Plan the rest around them.';
      } else if (m.step === 'day') ask = `Follow step 3 of ${where} and prepare day ${m.day | 0}.`;
      else if (m.step === 'fix') ask = `The app cannot read a file you wrote in \`${folder}\`. Check them against ${where} and correct them.`;
      else if (m.step === 'mistakes') {
        const d = c.done[m.day];
        if (!d?.missed?.length) return;
        ask = `I finished the test of day ${m.day | 0} with ${d.score} of ${d.total}. Explain what I missed, briefly, with one small example each.\n` + d.missed.map(x => `\n- ${x.q}\n  I chose: ${x.chose}\n  Right: ${x.right}`).join('');
      }
      if (!ask) throw Error('step');
      out({type: 'course-prompt', id: m.id, text: ask});
      all(true);
    },
    async 'course-delete'(m) { // To the wastebasket, so it can be brought back.
      const from = at(m.id);
      await new Promise(done => execFile('gio', ['trash', from], {timeout: 15000}, done));
      if (existsSync(from)) renameSync(from, join(root, `.removed-${m.id}-${Date.now()}`));
      if (opened?.id === m.id) opened = null;
      all(true);
    }
  };
  return {
    close: () => clearInterval(timer),
    root,
    record: () => Object.values(record()).filter(d => isDate(d?.date)),
    async command(m) {
      try {
        await ops[m.op]?.(m);
      } catch {
        out({type: 'course-failed', id: text(m.id), op: m.op});
      }
    }
  };
}
