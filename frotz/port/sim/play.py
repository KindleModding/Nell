"""play.py WORKDIR PART - scripted tests; each part runs on the ARM and the PC build, and every
picture must be the same on both. See ../../test.sh."""
import os, re, shutil, subprocess, sys
from concurrent.futures import ThreadPoolExecutor
from session import *
HERE = os.path.dirname(os.path.abspath(__file__)); TOP = os.path.dirname(os.path.dirname(HERE))
W, part = os.path.abspath(sys.argv[1]), sys.argv[2]
APP, TESTS = TOP + "/kindle/Frotz", TOP + "/src/test"
bad = []
def ok(cond, what):
    if not cond: bad.append(what)
def text(s): return open(s.work + "/text", encoding="latin-1").read() if os.path.exists(s.work + "/text") else ""

WALK = {
 1: "open mailbox/read leaflet/drop leaflet/south/east/open window/west/take all/west/take lamp/take sword/move rug/open trap door/turn on lamp/down/north/kill troll with sword/g/g/g/g/east/score/inventory/west/diagnose/wait/verbose/look/xyzzy/say \"hello, sailor\"/west/look/examine lamp/take all/drop all/take all but sword/again/version/superbrief/south/brief/what is a grue?/east/up",
 2: "take sword/take lamp/turn on lamp/south/south/south/look/inventory/score/examine sword/south/southwest/southeast/wait/look/north/ne/diagnose/version/verbose/look",
 3: "take lamp/turn on lamp/south/look/south/west/look/east/examine door/inventory/score/wait/wait/version/verbose/look"}

def zork(n, build):
    """the same commands and random numbers must give the same transcript as Frotz's plain version"""
    names = {1: "Zork I", 2: "Zork II", 3: "Zork III"}; story = "games/%s.z3" % names[n]
    s = Session(TOP + "/out/frotz." + build, "%s/zork%d.%s" % (W, n, build), APP, [story])
    cmds = WALK[n].split("/")
    s.type("script"); s.type("")
    for c in cmds:
        s.type(c)
        while text(s).rstrip().endswith("[MORE]"): s.tap(NEXT)
    s.type("save"); s.type("test one"); s.type("north"); s.type("restore"); s.type("test one"); s.type("look")
    s.type("unscript")
    ok(s.alive(), "zork%d died" % n)
    ref = s.work + ".ref"; shutil.rmtree(ref, ignore_errors=True); shutil.copytree(APP, ref)
    keys = ["script", "r"] + cmds + ["save", "one", "north", "restore", "one", "look", "unscript", "quit", "y"]
    subprocess.run([TOP + "/out/dfrotz", "-m", "-s", "1234", story], cwd=ref, input="\n".join(keys) + "\n",
                   text=True, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, timeout=60)
    def clean(f):       # file prompts differ, the rest may not
        t = open(f, encoding="utf-8").read()
        t = re.sub(r"(?s)>(save|restore)\n.*?Ok\.", r">\1 Ok.", t)
        return t.split()
    a, b = clean(s.work + "/saves/%s/%s.scr" % (names[n], names[n])), clean(ref + "/r.scr")
    ok(a == b and len(a) > 300, "zork%d transcript differs (%d, %d words)" % (n, len(a), len(b)))
    return s

def compliance(build):
    app = W + "/testgames." + build; shutil.rmtree(app, ignore_errors=True); os.makedirs(app + "/games")
    for f in ("praxix.z5", "strictz.z5", "etude/etude.z5"): shutil.copy(TESTS + "/" + f, app + "/games")
    def run(g): return Session(TOP + "/out/frotz." + build, "%s/%s.%s" % (W, g, build), app, ["games/%s.z5" % g])
    s = run("praxix"); s.type("all")
    for i in range(40):
        if not text(s).rstrip().endswith("[MORE]"): break
        s.tap(NEXT)
    ok("All tests passed" in text(s), "praxix"); s.close()
    s = run("strictz"); s.type("all")
    for i in range(30):
        s.tap(57)
        if not s.alive(): break
    ok("FAULT" not in s.text() and "ERROR" not in s.text(), "strictz"); s.close()
    s = run("etude"); s.tap(NEXT)
    for t in ("4", "6", "7", "12", "", "13"):           # styles, division, accents, preloaded line, undo
        s.type(t)
        while text(s).rstrip().endswith("[MORE]"): s.tap(NEXT)
        s.keep(s.work + "/etude_%s.pgm" % (t or "x"))
    ok("ERROR" not in text(s), "etude"); return s

def keys(build):
    app = W + "/keysapp." + build; shutil.rmtree(app, ignore_errors=True); shutil.copytree(APP, app)
    # a Blorb file, an empty one, a bad story, and things the list must ignore
    z = open(APP + "/games/Zork II.z3", "rb").read()
    body = b"IFRS" + b"RIdx" + (4).to_bytes(4, "big") + bytes(4) + b"ODD " + (3).to_bytes(4, "big") + b"abc\0" + b"ZCOD" + len(z).to_bytes(4, "big") + z
    open(app + "/games/Blorb.zblorb", "wb").write(b"FORM" + len(body).to_bytes(4, "big") + body)
    open(app + "/games/Empty.z5", "wb"); open(app + "/games/Rubbish.z8", "wb").write(b"\x63" * 5000)
    open(app + "/games/._Zork I.z3", "wb"); open(app + "/games/notes.txt", "wb")
    s = Session(TOP + "/out/frotz." + build, W + "/keys." + build, app)
    s.keep(s.work + "/list.pgm")
    s.tap(MAP["1"][0]); s.type("version"); ok("ZORK II" in text(s), "blorb")
    s.type("version")
    # leaving: "no" first, then yes, back to the list with the same game selected
    s.tap(BACK); s.tap(MAP["n"][0]); ok(s.text().count("playing") == 1, "left without a yes")
    s.tap(BACK); s.type("y", enter=False); s.keep(s.work + "/list2.pgm")
    ok(open(s.work + "/settings").read().split("\n")[1] == "Blorb.zblorb", "settings")
    for n in "23":                                      # Empty, Rubbish: a message, then the list again
        s.tap(MAP[n][0]); s.keep(s.work + "/bad%s.pgm" % n); s.tap(ENTER); ok(s.alive(), "bad story " + n)
    for size in (2, 0, 1):
        s.tap(AA); s.tap(MAP["4"][0]); ok(open(s.work + "/settings").read()[0] == str(size), "text size")
        s.type("open mailbox"); s.type("read leaflet"); s.keep(s.work + "/size%d.pgm" % size)
        s.tap(PREV); s.keep(s.work + "/size%d_back.pgm" % size)
        s.tap(NEXT); s.tap(BACK); s.type("y", enter=False)
    s.tap(MAP["4"][0])
    # typing: long line, tapped Shift, Shift+Backspace, history, unknown key, impatient typing
    s.type("tell the very old and extremely verbose man that he should open the mailbox", enter=False)
    s.keep(s.work + "/long.pgm"); s.send(SHIFT, SHIFT + 128, BKSP, BKSP + 128); s.settle()
    s.send(SHIFT, SHIFT + 128, MAP["q"][0], MAP["w"][0], SHIFT, MAP["."][0], SHIFT + 128, 100); s.settle(); s.tap(ENTER)
    ok("Qw," in text(s), "shift"); ok("key 100 " in s.text(), "unknown key")
    s.type("open mailbox"); s.type("inventory"); s.tap(UP); s.tap(UP); s.tap(DOWN); s.tap(UP); s.tap(ENTER)
    ok("already open" in text(s), "history")
    s.alt("u"); s.alt("h"); s.keep(s.work + "/help.pgm"); s.tap(ENTER); s.tap(AA)
    s.type("quit"); s.type("y"); ok("game has ended" in text(s), "ending"); s.tap(ENTER)
    s.keep(s.work + "/list3.pgm"); s.tap(BACK); ok(s.p.poll() == 0, "exit code"); return s

def timed(build):
    """input that times out while the player thinks must not redraw the screen or lose text"""
    app = W + "/timedapp." + build; shutil.rmtree(app, ignore_errors=True); os.makedirs(app + "/games")
    shutil.copy(TESTS + "/etude/etude.z5", app + "/games")
    s = Session(TOP + "/out/frotz." + build, W + "/timed." + build, app, ["games/etude.z5"])
    s.tap(NEXT); s.type("11")
    while text(s).rstrip().endswith("[MORE]"): s.tap(NEXT)
    s.tap(57); s.type("hel", enter=False); time.sleep(4.5); s.type("lo", enter=False); time.sleep(1); s.tap(ENTER)
    s.keep(s.work + "/timed.pgm"); ok('typed "hello"' in text(s), "timed line"); return s

def cursor(build):
    """the cursor hides while typing and comes back after a pause"""
    s = Session(TOP + "/out/frotz." + build, W + "/cursor." + build, APP, ["games/Zork I.z3"])
    s.tap(MAP["l"][0]); a = s.pixels(); time.sleep(2.4); b = s.pixels()
    s.tap(MAP["o"][0]); s.keep(s.work + "/typed.pgm"); c = s.pixels(); n = len(os.listdir(s.work + "/shots"))
    dark = lambda p: sum(v == 0 for v in p[600 * 760:])
    ok(dark(b) == dark(a) + 2 * 21, "cursor after a pause"); time.sleep(2.4)
    ok(dark(s.pixels()) == dark(c) + 2 * 21, "cursor hidden while typing")
    time.sleep(2.4); ok(len(os.listdir(s.work + "/shots")) == n + 1, "idle updates"); return s

def games(build):
    """the list of games: the arrow moves with a fast update, and nothing else happens"""
    old = W + "/oldapp." + build; shutil.rmtree(old, ignore_errors=True); shutil.copytree(APP, old)
    open(old + "/settings", "w").write("2 6\nZork II.z3\n")
    s = Session(TOP + "/out/frotz." + build, W + "/list." + build, old)
    s.tap(UP); s.tap(DOWN); s.tap(DOWN); time.sleep(3)
    ok([l.split()[2] for l in s.text().split("\n") if l.startswith("U ")] == ["ioctl", "part", "part", "part"], "list updates")
    s.keep(s.work + "/list.pgm"); s.tap(ENTER); ok("ZORK III:" in text(s), "old settings"); return s

n = 0
def both(f, *a, same=True):
    with ThreadPoolExecutor(2) as pool: ss = list(pool.map(lambda b: f(*a, b), ("sim", "pc")))
    for s in ss:
        for u in re.findall(r"part (\d+) (\d+) (\d+) (\d+)", s.text()):
            ok(int(u[1]) % 8 == 0 and int(u[3]) % 8 == 0 and int(u[3]) - int(u[1]) >= 16, "rows of a partial update")
        ok(not re.search("BAD RECT|FAULT|ERROR|runtime error|cannot save", s.text()), "log of " + s.work); s.close()
    shots = [sorted(os.listdir(s.work + "/shots")) for s in ss]
    if same:
        ok(shots[0] == shots[1], "number of updates"); ok(len(shots[0]) > 3, "no pictures")
        for f in shots[0]:
            if f in shots[1] and open(ss[0].work + "/shots/" + f, "rb").read() != open(ss[1].work + "/shots/" + f, "rb").read():
                bad.append("ARM and PC pictures differ: %s/%s" % (ss[0].work, f)); break
    print("%s: %d updates" % (part, len(shots[0])))
if part.startswith("zork"): both(zork, int(part[4]))
else: both({"compliance": compliance, "keys": keys, "timed": timed, "cursor": cursor, "games": games}[part],
          same=part not in ("timed", "cursor"))
print("FAIL %s: %s" % (part, "; ".join(bad)) if bad else "PASS " + part)
sys.exit(1 if bad else 0)
