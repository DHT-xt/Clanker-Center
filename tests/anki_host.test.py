"""Exercises gateway/anki_host.py on a throwaway copy of a collection: python3 tests/anki_host.test.py collection.anki2"""
import json, os, shutil, subprocess, sys, tempfile, time

host = os.path.join(os.path.dirname(os.path.abspath(__file__)), "../gateway/anki_host.py")
work = tempfile.mkdtemp(prefix="clanker-anki-")
target = work + "/collection.anki2"
shutil.copy(sys.argv[1], target)
before = os.stat(sys.argv[1])


class Host:
    def __init__(self):
        self.p = subprocess.Popen(["/usr/bin/python3", "-I", host, target, work + "/backups"], stdin=subprocess.PIPE, stdout=subprocess.PIPE, text=True)

    def ask(self, **m):
        self.p.stdin.write(json.dumps(m) + "\n")
        self.p.stdin.flush()
        return json.loads(self.p.stdout.readline())

    def end(self):
        self.p.stdin.close()
        return self.p.wait(10)


try:
    a, b = Host(), Host()
    start = time.time()
    r = a.ask(op="open")
    assert r["state"] == "open", r
    print("open with backup: %.2f s, %d cards, %d due" % (time.time() - start, r["cards"], r["due"]))
    assert len(os.listdir(work + "/backups")) == 1
    assert b.ask(op="open")["state"] == "busy"
    # Anki itself must be refused too, after the backup.
    anki = subprocess.run(["/usr/bin/python3", "-I", "-c", "import sys\nfrom anki.collection import Collection\nCollection(sys.argv[1])", target], capture_output=True, text=True)
    assert "already open" in anki.stderr, anki.stderr
    seen = 0
    for d in r["decks"]:
        c = a.ask(op="study", deck=d["id"])
        assert c["type"] in ("anki-card", "anki-done"), c
        if c["type"] == "anki-card":
            seen += 1
            assert len(c["next"]) == 4 and c["question"] and c["front"], c
            print("  %-38s %-6s %s  sounds %d/%d  %s => %s" % (d["name"][:38], c["stage"], c["next"], len(c["soundsQ"]), len(c["soundsA"]), c["front"][:24].replace("\n", " / "), c["back"][:40].replace("\n", " / ")))
    assert seen
    c = a.ask(op="study", deck=next(d["id"] for d in r["decks"] if d["review"]))
    total = c["today"]
    a.p.stdin.write(json.dumps({"op": "answer", "card": "1", "rating": 3}) + "\n")
    n = a.ask(op="answer", card=c["id"], rating=3)
    assert n["today"] == total + 1 and n["undo"], n
    u = a.ask(op="undo")
    assert (u["id"], u["reps"], u["counts"], u["today"]) == (c["id"], c["reps"], c["counts"], total)
    n = a.ask(op="answer", card=c["id"], rating=1)
    assert n["again"] == 1
    p = a.ask(op="practice")
    assert p["why"] == "missed" and p["items"][0]["front"], p
    assert a.ask(op="close")["state"] == "closed"
    r = b.ask(op="open")  # Now the other one may, and it sees the saved answer.
    assert r["state"] == "open" and r["today"] == total + 1, r
    assert a.end() == 0 and b.end() == 0
    after = os.stat(sys.argv[1])
    assert (before.st_mtime_ns, before.st_size) == (after.st_mtime_ns, after.st_size)
    print("OK: backup first, one program at a time, answers saved and undone, original untouched")
finally:
    shutil.rmtree(work, ignore_errors=True)
