"""Studies one Anki collection with Anki's own library. JSON lines in, JSON lines out; no window.

Only one program may hold a collection, so it is opened while the study page is in use and closed after it.
Every opening starts with a backup in Anki's own format, kept apart from the ones Anki makes.
usage: anki_host.py collection.anki2 backup-folder
"""
import html as entities
import json
import os
import re
import sys
import time

from anki.collection import Collection
from anki.errors import DBError, UndoEmpty
from anki.scheduler.v3 import CardAnswer
from anki.sound import SoundOrVideoTag

path, backups = sys.argv[1:3]
col = None
now = None  # The card on the screen: (card, states)
deck = 0
saved = 0.0


def out(kind, **data):
    sys.stdout.write(json.dumps({"type": "anki-" + kind, **data}, ensure_ascii=False) + "\n")
    sys.stdout.flush()


def plain(html, limit=1500):
    html = re.sub(r"<!--.*?-->", "", html, flags=re.S)
    html = re.sub(r"\[anki:play:[qa]:\d+\]|\[sound:[^\]]*\]|<(script|style|rt)\b.*?</\1>", " ", html, flags=re.S | re.I)
    html = re.sub(r"<(br|/div|/p|/li|/h\d|/tr|hr)\b[^>]*>", "\n", html, flags=re.I)
    lines = [re.sub(r"\s+", " ", x).strip() for x in entities.unescape(re.sub(r"<[^>]*>", "", html)).split("\n")]
    return "\n".join(x for x in lines if x)[:limit]


def tree():
    rows = []

    def walk(node, depth):
        for d in node.children:
            rows.append({"id": str(d.deck_id), "name": d.name, "depth": depth, "new": d.new_count, "learn": d.learn_count, "review": d.review_count,
                         "parent": bool(d.children)})
            walk(d, depth + 1)

    walk(col.sched.deck_due_tree(), 0)
    top = [r for r in rows if not r["depth"]]
    start = (col.sched.day_cutoff - 86400) * 1000
    today, seconds, again = col.db.first("select count(), coalesce(sum(time), 0) / 1000, coalesce(sum(ease = 1), 0) from revlog where id > ? and ease > 0", start)
    return {"decks": rows, "due": sum(r["learn"] + r["review"] for r in top), "fresh": sum(r["new"] for r in top), "cards": col.card_count(),
            "today": today, "seconds": seconds, "again": again, "undo": bool(col.undo_status().undo), "deck": str(deck or "")}


def sounds(tags):
    return [t.filename for t in tags if isinstance(t, SoundOrVideoTag)]


def show():
    """Sends the next card of the chosen deck, or why there is none."""
    global now
    now = None
    queue = col.sched.get_queued_cards(fetch_limit=1)
    counts = {"new": queue.new_count, "learn": queue.learning_count, "review": queue.review_count}
    if not queue.cards:
        info = col._backend.congrats_info()
        return out("done", counts=counts, later=info.secs_until_next_learn if info.learn_remaining else 0, **tree())
    top = queue.cards[0]
    card = col.get_card(top.card.id)
    card.start_timer()
    now = (card, top.states)
    view = card.render_output()
    options = col.decks.config_dict_for_deck_id(card.current_deck_id())
    front, back = plain(view.question_text), plain(re.split(r"<hr[^>]*id=[\"']?answer[^>]*>", view.answer_text, flags=re.I)[-1])
    out("card", id=str(card.id), deckName=col.decks.name(card.current_deck_id()), css=view.css, ord=card.ord + 1,
        question=col.media.escape_media_filenames(view.question_text), answer=col.media.escape_media_filenames(view.answer_text),
        soundsQ=sounds(card.question_av_tags()), soundsA=sounds(card.answer_av_tags()), autoplay=options.get("autoplay", True), replayq=options.get("replayq", True),
        front=front, back=back, reps=card.reps, lapses=card.lapses, interval=card.ivl, stage=["new", "learn", "review", "learn"][card.type],
        next=[re.sub("[\u2066-\u2069]", "", x) for x in col.sched.describe_next_states(top.states)], counts=counts, **tree())


def close():
    global col, now
    if col:
        col.close()
    col = now = None


def held():
    """Whether another program has the collection open. Anki's own lock is lost when it makes a backup, so ask the system."""
    real = os.path.realpath(path)
    for pid in filter(str.isdigit, os.listdir("/proc")):
        if int(pid) == os.getpid():
            continue
        try:
            for fd in os.scandir(f"/proc/{pid}/fd"):
                if os.path.realpath(fd.path) == real:
                    return True
        except OSError:  # Gone, or not ours to look at.
            pass
    return False


def open_():
    global col, saved
    if not col and held():
        return out("state", state="busy", detail="")
    if not col:
        try:
            col = Collection(path)
        except DBError as e:
            busy = "already open" in str(e)
            return out("state", state="busy" if busy else "error", detail="" if busy else str(e)[:300])
        if time.time() - saved > 1800:
            os.makedirs(backups, mode=0o700, exist_ok=True)
            try:
                col.create_backup(backup_folder=backups, force=True, wait_for_completion=True)
            except Exception as e:
                close()
                return out("state", state="error", detail="No backup could be made, so nothing was opened. " + str(e)[:200])
            saved = time.time()
            col.close()  # The backup released the lock that keeps Anki out. Opening again takes it back.
            col = Collection(path)
    out("state", state="open", **tree())


def practice():
    """What went wrong today, else what was studied today, else what comes next."""
    for query, why in (("rated:1:1", "missed"), ("rated:1", "studied"), ("is:due", "due")):
        cards = list(col.find_cards(query))[:200]
        notes = list(dict.fromkeys(col.get_card(c).nid for c in cards))[:12]
        if notes:
            items = []
            for n in notes:
                card = col.get_note(n).cards()[0]
                view = card.render_output()
                items.append({"front": plain(view.question_text, 160), "back": plain(re.split(r"<hr[^>]*id=[\"']?answer[^>]*>", view.answer_text, flags=re.I)[-1], 260)})
            return out("practice", why=why, items=items)
    out("practice", why="none", items=[])


def handle(m):
    global deck
    op = m.get("op")
    if op == "open":
        return open_()
    if op == "close":
        close()
        return out("state", state="closed")
    if not col:
        return out("state", state="closed")
    if op == "study":
        deck = int(m["deck"])
        if not col.decks.get(deck, default=False):
            deck = 0
            return out("state", state="open", **tree())
        col.decks.set_current(deck)
        show()
    elif op == "next":
        show()
    elif op == "decks":
        deck = 0
        out("state", state="open", **tree())
    elif op == "answer":
        # Only the card on the screen may be answered, once.
        if not now or str(now[0].id) != m.get("card") or m.get("rating") not in (1, 2, 3, 4):
            return
        card, states = now
        rating = [CardAnswer.AGAIN, CardAnswer.HARD, CardAnswer.GOOD, CardAnswer.EASY][m["rating"] - 1]
        col.sched.answer_card(col.sched.build_answer(card=card, states=states, rating=rating))
        show()
    elif op == "undo":
        try:
            col.undo()
        except UndoEmpty:
            pass
        show() if deck else out("state", state="open", **tree())
    elif op == "practice":
        practice()


for line in sys.stdin:
    try:
        handle(json.loads(line))
    except Exception as e:
        out("state", state="error", detail=f"{type(e).__name__}: {e}"[:300])
        close()
close()
