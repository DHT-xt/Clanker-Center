// Who is who, and the right-click menus of a conversation and a group: the same Gateway calls as the Control UI.
import {createHash} from 'node:crypto';
import {execFile} from 'node:child_process';
import {mkdir, readFile, rm, stat} from 'node:fs/promises';
import {basename, join} from 'node:path';

import {keep} from './profile.mjs';

const text = v => typeof v === 'string' ? v : '';
const colors = ['red', 'blue', 'green', 'yellow', 'purple', 'orange', 'pink', 'cyan'];
const words = m => typeof m.content === 'string' ? m.content : (m.content ?? []).filter(p => p?.type === 'text').map(p => p.text).join('\n');

const builtin = ['ungrouped', 'groups', 'work'];
// Every section in its saved order. Groups missing from that order go before its first built-in section.
export function sectionOrder(catalog = {}, extra = [], others = false) {
  const names = (catalog.groups ?? []).toSorted((a, b) => a.position - b.position).map(g => `category:${g.name}`);
  const left = new Set([...names, ...extra.filter(id => !names.includes(id))]), order = [];
  let at = -1;
  for (const id of new Set(catalog.sectionOrder ?? [])) {
    if (builtin.includes(id)) {
      if (at < 0) at = order.length;
      order.push(id);
    } else if (left.delete(id) || others && id !== 'pinned' && !id.startsWith('category:'))
      order.push(id);
  }
  order.splice(at < 0 ? order.length : at, 0, ...left);
  builtin.forEach((id, i) => {
    if (!order.includes(id)) order.splice(i ? order.indexOf(builtin[i - 1]) + 1 : order.length, 0, id);
  });
  return order;
}
export function rosterHost({call, out, dir, picture, admin, origin = () => '', mine = () => ({})}) {
  const put = new Map(); // Archived here: key -> session id, so undo restores exactly that one
  let agents = [], me = {id: '', name: 'You'}, main = 'main', at = 0, saved = new Map();
  // Portraits become files for the window; it never sees credentials.
  async function portrait(id, source) {
    if (!source) return '';
    const mark = createHash('sha256').update(source).digest('hex').slice(0, 16), path = join(dir, `face-${id.replace(/[^\w-]/g, '_')}-${mark}`);
    if (saved.get(id) === path) return path;
    try {
      const data = /^data:image\/[\w.+-]+;base64,/.test(source) ? Buffer.from(source.slice(source.indexOf(',') + 1), 'base64') : source.startsWith('/') ? await picture(source) : null;
      if (!data?.length || data.length > 8 << 20) return '';
      keep(dir, basename(path), data);
    } catch {
      return '';
    }
    saved.set(id, path);
    return path;
  }
  async function people(force = false) {
    if (!force && Date.now() - at < 60000) return;
    const [list, self] = await Promise.all([call('agents.list', {}).catch(() => null), call('users.self', {}).catch(() => null)]);
    if (!list) return;
    at = Date.now();
    main = text(list.defaultId) || 'main';
    agents = await Promise.all((list.agents ?? []).map(async a => ({id: a.id, name: text(a.identity?.name) || text(a.name) || a.id, emoji: text(a.identity?.emoji), face: await portrait('agent:' + a.id, text(a.identity?.avatarUrl) || text(a.identity?.avatar))})));
    const p = self?.profile;
    if (p) {
      const face = p.hasAvatar ? await portrait('me', `/api/users/${encodeURIComponent(p.id)}/avatar?v=${p.updatedAt ?? 0}`) : '', own = mine();
      // What was chosen in this app comes first; what OpenClaw has is shown on the profile page.
      me = {id: p.id, name: own.name || text(p.displayName) || 'You', face: own.photo || face, theirName: text(p.displayName), theirFace: face};
    }
    out({type: 'people', agents, me, main, origin: origin()});
  }
  async function markdown(key) {
    const pages = [];
    for (let cursor, n = 0; n < 40; ++n) {
      const h = await call('chat.history', {sessionKey: key, limit: 200, maxBytes: 786432, ...cursor ? {cursor} : {}});
      pages.unshift(h.messages ?? []);
      cursor = h.nextCursor ?? h.cursor;
      if (!cursor || !h.hasMore) break;
    }
    const name = agents.find(a => key.startsWith(`agent:${a.id}:`))?.name ?? 'Agent';
    return pages.flat().filter(m => ['user', 'assistant'].includes(m.role) && words(m).trim()).map(m => `## ${m.role === 'user' ? me.name : name}\n\n${words(m).trim()}`).join('\n\n') + '\n';
  }
  // One action of the menu on one conversation. The session it was opened for must still be the same.
  async function session(row, m) {
    const guard = {key: row.key, expectedSessionId: row.id}, set = patch => call('sessions.patch', {...guard, ...patch}), value = m.value;
    switch (m.action) {
      case 'pin': return set({pinned: !!value});
      case 'rename': return set({label: text(value).trim().slice(0, 512) || null});
      case 'unread': return value ? set({unread: true}) : set({unread: false, expectedMarkedUnreadAt: row.marked});
      case 'snooze':
        if (value !== null && !(Number.isInteger(value) && value > Date.now())) throw Error('time');
        return set({snoozedUntil: value});
      case 'archive':
        if (/:main$/.test(row.key)) throw Error('main');
        if (value) put.set(row.key, row.id);
        return set({archived: !!value});
      case 'icon': return set({icon: text(value).trim().slice(0, 32) || null});
      case 'color': return set({color: colors.includes(value) ? value : null});
      case 'send':
      case 'receive': return set({communication: {[m.action]: value}});
      case 'owner': {
        const [type, ...id] = text(value).split(':');
        return call('sessions.assignOwner', {key: row.key, owner: {type, id: id.join(':')}});
      }
      case 'child':
      case 'fork': {
        const made = await call('sessions.create', {agentId: row.agent, parentSessionKey: row.key, emitCommandHooks: true, succeedsParent: false, ...typeof m.value === 'string' && m.value ? {category: m.value} : {}, ...m.action === 'fork' ? {fork: true, forkFrom: 'last-completed'} : {}}, 60000);
        return {open: made.key ?? made.sessionKey};
      }
      case 'markdown': return {clip: await markdown(row.key)};
    }
    throw Error('unknown');
  }
  async function group(m, rows) {
    const name = text(m.name).trim(), to = text(m.value).trim().slice(0, 512);
    switch (m.action) {
      case 'create': return call('sessions.groups.create', {name: to});
      case 'rename': return call('sessions.groups.rename', {name, to});
      case 'order': { // The Gateway keeps one order for everyone; every group goes back in, only one of them moves.
        const catalog = await call('sessions.groups.list', {}), id = text(m.name), before = text(m.before);
        const order = sectionOrder(catalog, id.startsWith('category:') ? [id] : [], true).filter(x => x !== id);
        if (!id.startsWith('category:') && !builtin.includes(id)) throw Error('section');
        const at = before ? order.indexOf(before) : order.length;
        order.splice(at < 0 ? order.length : at, 0, id);
        const names = order.filter(x => x.startsWith('category:')).map(x => x.slice(9));
        if ((catalog.groups ?? []).some(g => !names.includes(g.name))) throw Error('groups');
        return call('sessions.groups.put', {names, sectionOrder: order});
      }
      case 'defaults': return call('sessions.groups.update', {name, cwd: to || null, worktree: !!m.worktree});
      case 'archive': {
        const targets = rows.filter(r => (m.keys ?? []).includes(r.key) && !r.active && !/:main$/.test(r.key)).slice(0, 100).map(r => ({key: r.key, expectedSessionId: r.id}));
        if (!targets.length) throw Error('none');
        const r = await call('sessions.patchMany', {targets, patch: {archived: true}}, 60000);
        for (const t of targets) put.set(t.key, t.expectedSessionId);
        return {archived: r.outcomes.filter(o => o.ok).map(o => o.key), failed: r.outcomes.filter(o => !o.ok).length};
      }
      case 'restore': {
        // Restoring names one exact session, and the Gateway takes those one at a time.
        const ids = (m.keys ?? []).slice(0, 100).map(key => [key, put.get(key) ?? rows.find(r => r.key === key)?.id]).filter(([, id]) => id);
        const done = await Promise.allSettled(ids.map(([key, id]) => call('sessions.patch', {key, expectedSessionId: id, archived: false})));
        const lost = done.filter(d => d.status === 'rejected');
        if (lost.length === ids.length) throw lost[0]?.reason ?? Error('none');
        return {failed: lost.length};
      }
    }
    throw Error('unknown');
  }
  // Creating an agent needs administrator access. It is asked for here, for this one call, and dropped again.
  async function create(m) {
    const name = text(m.name).trim().slice(0, 80), emoji = text(m.emoji).trim().slice(0, 16);
    if (!name) throw Error('A name is needed.');
    let avatar;
    if (m.picture) {
      const info = await stat(m.picture);
      if (!info.isFile() || info.size > 32 << 20) throw Error('That picture is too large.');
      const small = join(dir, 'new-face.png');
      await mkdir(dir, {recursive: true, mode: 0o700});
      await new Promise((ok, no) => execFile('ffmpeg', ['-v', 'error', '-y', '-protocol_whitelist', 'file', '-i', 'file:' + m.picture, '-frames:v', '1', '-vf', "crop='min(iw,ih)':'min(iw,ih)',scale=192:192:flags=lanczos", small], {timeout: 20000}, e => e ? no(Error('That file is not a picture.')) : ok()));
      avatar = 'data:image/png;base64,' + (await readFile(small)).toString('base64');
      await rm(small, {force: true});
    }
    const made = await admin('agents.create', {name, ...emoji ? {emoji} : {}, ...avatar ? {avatar} : {}});
    await people(true);
    return made.agentId;
  }
  return {people, session, group, create, names: () => ({agents, me}), main: () => main};
}
