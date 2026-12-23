"""Emulated tests for the puzzles. play.py WORKDIR PART"""
import os, re, sys, random
TOP = os.path.abspath(os.path.dirname(__file__) + "/../.."); sys.path.insert(0, TOP + "/../frotz/port/sim")
from session import *
W, PART = os.path.abspath(sys.argv[1]), sys.argv[2]
APP, BIN = TOP + "/kindle/Puzzles", {"sim": TOP + "/out/puzzles.sim", "pc": TOP + "/out/puzzles.pc"}
IDS = re.findall(r'^\{ &(\w+),', open(TOP + "/port/games.c").read(), re.M)
FAILS = []
def ok(cond, what):
    if not cond: FAILS.append(what)

class Puzzles(Session):
    def __init__(self, build, name, last=None, seed=1):
        os.environ["PZ_SEED"] = str(seed); self.build, self.last = build, last
        super().__init__(BIN[build], "%s/%s.%s" % (W, name, build), APP)
    def start(self, binary, args=(), seed=1):
        os.makedirs(self.work + "/save", exist_ok=True)
        if self.last: open(self.work + "/save/last.txt", "w").write(self.last + "\n"); self.last = None
        super().start(binary, args, seed)
    def settle(self, limit=60):
        super().settle(limit)
        try:                            # a second process may be making a puzzle
            while open("/proc/%d/task/%d/children" % (self.p.pid, self.p.pid)).read().split() and self.alive(): time.sleep(.05)
        except FileNotFoundError: return
        super().settle(limit)
    def state(self):
        l = [x for x in self.text().split("\n") if x.startswith("STATE ")]
        m = re.match(r"STATE (\w+) type=(.*) status=(-?\d+) moves=(\d+) size=(\d+)x(\d+) tile=(\d+) cursor=(\S+) bar=(.*)", l[-1])
        return dict(id=m[1], type=m[2], status=int(m[3]), moves=int(m[4]), w=int(m[5]), h=int(m[6]), tile=int(m[7]), cursor=m[8], bar=m[9])
    def keys(self, s):
        """letters as typed; ^x = Alt+x, capitals = Shift, ~ = Enter, < = backspace; all in one go"""
        out, i = [], 0
        while i < len(s):
            c = s[i]; i += 1
            if c == "^": k = MAP[s[i]][0]; i += 1; out += [ALT, k, k + 128, ALT + 128]
            elif c == "~": out += [ENTER, ENTER + 128]
            elif c == "<": out += [BKSP, BKSP + 128]
            elif c.isupper(): k = MAP[c.lower()][0]; out += [SHIFT, k, k + 128, SHIFT + 128]
            else: k = MAP[c][0]; out += [k, k + 128]
        self.send(*out); self.settle()
    def pic(self, name): self.keep("%s/%s.%s.pgm" % (W, name, self.build))

MOVES = {  # something that shows as many kinds of marks as possible
 "blackbox": "wwwwwwwwwd~d~d~d~sss~aa~ss~d~", "bridges": "^s^d ^a^wsSA", "cube": "dsdwa", "dominosa": "d~sss~dd d1", "fifteen": "sdwa", "filling": "d3s4s5~dd",
 "flip": "ds~", "flood": "ddss~d~", "galaxies": "d~aaads~ss~dd~ddss~", "guess": "~ds~ds~dss~ds~<1234", "inertia": "dqs", "keen": "s1d2s3~d12", "lightup": "~dd dss~",
 "loopy": "~d~ds a~ss ", "magnets": "~dd~~ss dd  ss~", "map": "~dd~s sdd ", "mines": "ddss~ddd s ", "mosaic": "~d ds~ds d~", "net": "dds~ddrf  s ", "netslide": "dd~s~",
 "palisade": "d~dd~s s~", "pattern": "~d s^d^d^dSSS", "pearl": "~ddss~^d^dSD", "pegs": "ds~s~d", "range": "~dd ss~DDD", "rect": "~ddss~ddd~dd~", "samegame": "~s",
 "signpost": "~", "singles": "~d ds~s ", "sixteen": "dd~", "slant": "~d~~d ds~s ", "solo": "dds1d2s3~d123", "tents": "~d d~s sSS", "towers": "s1d2s3~d123DA",
 "tracks": "~d dd s~d dd~", "twiddle": "~d ", "undead": "sgdvszdd~sgvz", "unequal": "d2s3~d123", "unruly": "~ds~s d ", "untangle": "dds~dd"}

def log_ok(s, what):
    t = s.text()
    for bad in ("BAD RECT", "runtime error", "Sanitizer", "Assertion", "signal ", "died"):
        ok(bad not in t, "%s: %s in log" % (what, bad))

def pics(build, ids):
    """every puzzle: begin, make all kinds of marks, save, come back to the same picture"""
    for g in ids:
        s = Puzzles(build, "pic-" + g, g); s.tap(ENTER); s.pic(g + "0"); s.keys(MOVES[g]); s.pic(g + "1")
        a = s.state(); ok(a["moves"] > 1 or g in ("signpost", "samegame", "palisade", "untangle", "map", "bridges", "sixteen"), g + ": no move")
        ok(s.alive(), g + " died"); s.tap(BACK); ok(os.path.exists(s.work + "/save/%s.sav" % g), g + " not saved")
        s.tap(ENTER); b = s.state(); ok(a["moves"] == b["moves"] and a["type"] == b["type"], g + " came back differently")
        s.tap(PREV); s.tap(NEXT); ok(s.state()["moves"] == a["moves"], g + " undo and redo")
        log_ok(s, g); s.close()

def types(build, ids):
    """every type of a puzzle: make, draw, save, load, solve"""
    for i in ids:
        g, k = i.split("-")
        r = subprocess.run((["qemu-arm", "-cpu", "pxa255"] if build == "sim" else []) + [BIN[build], "check", g, k, "3"],
                           env=dict(os.environ, PZ_SEED=os.environ.get("PZ_SEED", "7"), ASAN_OPTIONS="detect_leaks=0"), capture_output=True, text=True)
        out = r.stdout.strip().split("\n")
        ok(not r.returncode and "error" not in r.stderr, "%s: %s %s" % (i, out[-1], [l for l in r.stderr.split("\n") if "rror" in l][:3]))
        print(r.stdout)

def session(build):
    """list, menus, types, custom type, preferences, help, solution, undo, saving"""
    s = Puzzles(build, "session"); s.pic("list1")
    s.tap(NEXT); s.pic("list2"); s.tap(PREV); [s.keys("s") for i in range(5)]; s.tap(ENTER)
    ok(s.state()["id"] == "slant", "letters in the list: " + s.state()["id"])
    s.keys("~d~"); n = s.state()["moves"]; ok(n == 3, "two moves")
    s.tap(SYM); s.pic("menu"); s.tap(BACK); ok(s.state()["moves"] == n, "menu and back")
    s.tap(SYM); s.tap(ENTER); ok(s.state()["moves"] == 1, "new puzzle"); s.tap(PREV); ok(s.state()["moves"] == 3, "undo of a new puzzle"); s.tap(NEXT); ok(s.state()["moves"] == 1, "redo of a new puzzle")
    s.tap(SYM); s.tap(DOWN); s.tap(ENTER); s.pic("types"); s.tap(DOWN); s.tap(ENTER); ok("Hard" in s.state()["type"] or s.state()["type"] != "8x8 Easy", "type " + s.state()["type"])
    # custom: 6 by 5
    s.tap(SYM); s.tap(DOWN); s.tap(ENTER)
    for i in range(20): s.send(DOWN, DOWN + 128)
    s.settle(); s.tap(ENTER); s.pic("custom")
    s.tap(ENTER); s.keys("<<6"); s.pic("typing"); s.tap(ENTER); s.tap(DOWN); s.tap(ENTER); s.keys("<<5~")
    s.tap(DOWN); s.tap(ENTER); s.tap(DOWN); s.pic("custom2"); s.tap(ENTER)
    st = s.state(); ok(st["type"] == "?" and st["w"] > st["h"], "custom type: %s" % st); s.pic("customgame")
    # an impossible one is refused, and the puzzle stays
    s.tap(SYM); s.tap(DOWN); s.tap(ENTER); s.tap(ENTER); s.tap(ENTER); s.keys("<<1~"); s.tap(DOWN); s.tap(DOWN); s.tap(DOWN); s.tap(ENTER); s.pic("refused")
    s.tap(BACK); s.tap(BACK); ok(s.state()["w"] == st["w"], "refused type")
    # help, solution, restart
    s.tap(SYM); [s.tap(DOWN) for i in range(4)]; s.tap(ENTER); s.pic("help"); s.tap(BACK)
    s.tap(SYM); [s.tap(DOWN) for i in range(3)]; s.tap(ENTER); ok(s.state()["status"] == 1, "solution"); s.pic("solved")
    s.tap(SYM); [s.tap(DOWN) for i in range(2)]; s.tap(ENTER); ok(s.state()["status"] == 0, "restart")
    a = s.state(); s.keys("~"); s.p.send_signal(15); s.p.wait(20); ok(s.p.returncode == 0, "exit on a signal: %s" % s.p.returncode)
    s.start(BIN[build]); s.tap(ENTER); b = s.state(); ok(b["id"] == "slant" and b["type"] == "?" and b["moves"] == a["moves"] + 1, "saved by a signal: %s" % b)
    # damaged saved game: a new puzzle instead
    s.tap(BACK); s.tap(BACK); s.p.wait(20); ok(s.p.returncode == 0, "leaving"); f = s.work + "/save/slant.sav"; d = open(f, "rb").read(); open(f, "wb").write(d[:len(d) // 2])
    s.start(BIN[build]); s.tap(ENTER); ok(s.state()["moves"] == 1, "damaged file"); s.tap(BACK)
    # preferences are kept
    s.keys("g"); s.keys("g"); s.tap(ENTER); ok(s.state()["id"] == "guess", "guess"); s.tap(SYM); s.tap(UP); s.keys("w"); [s.tap(DOWN) for i in range(5)]; s.pic("menu2"); s.tap(ENTER); s.pic("prefs")
    s.tap(ENTER); s.pic("prefs2"); [s.tap(DOWN) for i in range(6)]; s.tap(ENTER); s.keys("1234~"); s.pic("labels"); s.tap(BACK); ok(os.path.exists(s.work + "/save/guess.cfg"), "preferences file")
    log_ok(s, "session"); return s

def idle(build):
    os.environ["PZ_IDLE"] = "3"
    s = Puzzles(build, "idle", "net"); s.tap(ENTER); s.keys("~d~"); time.sleep(1.6); ok(os.path.exists(s.work + "/save/net.sav"), "saved while idle")
    s.p.wait(20); ok(s.p.returncode == 0, "left when idle"); os.environ.pop("PZ_IDLE"); s.start(BIN[build]); s.tap(ENTER); ok(s.state()["moves"] == 3, "back after idling"); return s

def stop(build):
    """Back stops the making of a puzzle that takes too long"""
    s = Puzzles(build, "stop", "mines"); s.tap(ENTER); s.tap(BACK); s.keys("l"); s.keys("l"); s.keys("s"); [s.keys("s") for i in range(5)]; s.tap(ENTER)
    if s.state()["id"] != "solo": ok(False, "solo expected, not " + s.state()["id"]); return s
    s.keys("d1"); a = s.state(); s.tap(SYM); s.tap(DOWN); s.tap(ENTER)
    for i in range(40): s.send(DOWN, DOWN + 128)
    s.settle(); s.tap(ENTER); s.tap(ENTER); s.keys("<<5~"); s.tap(DOWN); s.tap(ENTER); s.keys("<<5~"); [s.tap(DOWN) for i in range(5)]
    [s.tap(ENTER) for i in range(5)]; s.pic("solocustom"); [s.tap(DOWN) for i in range(12)]
    s.send(ENTER, ENTER + 128); time.sleep(4); s.pic("making"); s.send(BACK, BACK + 128); t = time.time(); s.settle(); ok(time.time() - t < 3, "Back did not stop it")
    b = s.state(); ok(b == a, "after stopping: %s, before: %s" % (b, a)); ok(s.alive(), "alive"); return s

def monkey(n):
    """random keys, menus included, in the checked build"""
    end, count = time.time() + 45, 0
    r = random.Random(n)
    todo = [g for i, g in enumerate(IDS) if i % 8 == n % 8]
    while time.time() < end:
        g = r.choice(todo) if count >= len(todo) else todo[count]; count += 1
        s = Puzzles("pc", "monkey%d" % n, g, r.randint(0, 99999)); s.tap(ENTER)
        for j in range(12):
            if not s.alive() or time.time() > end: break
            keys = []
            for i in range(50):
                x = r.random(); c = r.choice(ENTER_ISH) if x < .35 else r.choice(list(range(2, 12)) + list(range(16, 26)) + list(range(30, 39)) + list(range(44, 51)) + [52, 53, 57, 14])
                if x > .985: c = r.choice([SYM, BACK, AA])
                m = r.choice([0, 0, 0, 0, SHIFT, ALT]); keys += ([m] if m else []) + [c, c + 128] + ([m + 128] if m else [])
            s.send(*keys); s.settle(90)
        log_ok(s, g); s.close()
        if FAILS: ok(False, "seed %d puzzle %d" % (n, count)); break
    print(count, "rounds")
ENTER_ISH = [ENTER, ENTER, 57, 17, 30, 31, 32, 17, 30, 31, 32, UP, DOWN, PREV, NEXT]

def same(ids):
    """the ARM and PC builds draw the same"""
    for g in ids:
        if g == "undead": continue      # qsort puts its equal paths in another order: another puzzle from the same seed
        for k in "0" if g == "mines" else "01":           # Mines has a clock
            a, b = (open("%s/%s%s.%s.pgm" % (W, g, k, x), "rb").read() for x in ("sim", "pc"))
            ok(a == b, "%s%s differs" % (g, k))

if __name__ == "__main__":
    f, *a = PART.split(":")
    if f == "pics": pics(a[0], a[1].split(","))
    elif f == "types": types(a[0], a[1].split(","))
    elif f == "same": same(IDS)
    elif f == "monkey": monkey(int(a[0]))
    else: s = {"session": session, "idle": idle, "stop": stop}[f](a[0]); log_ok(s, f); s.close()
    print("FAIL %s: %s" % (PART, "; ".join(FAILS).replace("\n", " | ")) if FAILS else "PASS " + PART)
