"""Emulated tests for NetHack. play.py WORKDIR PART"""
import os, re, sys
TOP = os.path.abspath(os.path.dirname(__file__) + "/../.."); sys.path.insert(0, TOP + "/../frotz/port/sim")
import session
from session import *
ZOOM = AA
for c, base in (("<", "z"), (">", "x"), ("_", "l"), ("[", "c"), ("$", "h"), ("+", "d"), ("\\", "b")): MAP.setdefault(c, (SYM, MAP[base][0]))
W, PART = os.path.abspath(sys.argv[1]), sys.argv[2]
APP, BIN = TOP + "/kindle/NetHack", {"sim": TOP + "/out/sim/nethack", "pc": TOP + "/out/pc/nethack.pc"}

class Game(Session):
    def __init__(self, build, name, seed=1, options="", idle=None):
        os.environ.update(NH_SEED=str(seed), NETHACKOPTIONS="@options.txt")
        os.environ.pop("NH_IDLE", None)
        if idle: os.environ["NH_IDLE"] = str(idle)
        self.build, self.options = build, options
        super().__init__(BIN[build], "%s/%s.%s" % (W, name, build), APP)
    def start(self, binary, args=(), seed=1):
        if self.build == "pc": shutil.copy(TOP + "/out/pc/nhdat", self.work)
        if self.options: open(self.work + "/options.txt", "a").write("\n" + self.options + "\n"); self.options = ""
        super().start(binary, args, seed)
    def keys(self, s):
        """one key at a time; capitals are typed with Shift"""
        for c in s:
            if c.isupper(): self.send(SHIFT, *[k + d for k in MAP[c.lower()] for d in (0, 128)], SHIFT + 128); self.settle()
            else: self.type(c, enter=False)
    def screen(self):
        """the last game screen: messages, map, status"""
        t = self.text().rsplit("SCREEN\n", 1)[1].split("\n")
        return ([l[4:] for l in t if l.startswith("MSG ")], [l[4:] for l in t if l.startswith("MAP ")], [l[5:] for l in t if l.startswith("STAT ")][0])

def ok(cond, what):
    if not cond: FAILS.append(what)
FAILS = []

def begin(g, name="ada"):
    """answer the questions of a new game with the first line of each menu"""
    g.type(name)
    for i in range(5):
        if "SCREEN" in g.text() and "welcome to NetHack" in g.text(): return g
        g.tap(ENTER)
    ok(False, "start"); return g

def start(build):
    """new game with every question, all menus, zooms, moving, looking"""
    g = Game(build, "start"); begin(g)
    m, _, st = g.screen(); ok("lawful" in " ".join(m), "greeting"); ok("moves=1" in st, "first turn")
    n = 0
    def pic(name): g.keep("%s/%s.%s.pgm" % (W, name, build))
    pic("game"); g.tap(CLICK); pic("commands"); g.tap(NEXT); pic("commands2"); g.tap(BACK)
    g.tap(ZOOM); pic("large"); g.tap(ZOOM); pic("whole"); g.tap(ZOOM)
    g.keys("i"); pic("inventory"); g.tap(BACK)
    g.keys(";"); pic("pointing"); g.tap(DOWN); pic("creature"); g.tap(CLICK); pic("looked")
    ok(any("dog" in l or "kitten" in l or "pony" in l for l in g.screen()[0]), "look at pet")
    g.keys("s"); ok("moves=2" in g.screen()[2], "search")
    g.keys("20s"); ok("moves=22" in g.screen()[2] or "You" in " ".join(g.screen()[0]), "count")
    before = re.search(r"at=(\d+)", g.screen()[2])[1]
    g.keys("L"); after = re.search(r"at=(\d+)", g.screen()[2])[1]; ok(int(after) > int(before), "run")
    g.keys("#"); g.type("pray", enter=False); pic("typing"); g.tap(ENTER); pic("question"); g.keys("n")
    g.keys("?"); g.keys("n"); pic("help"); g.tap(BACK)
    g.keys("O"); pic("options"); g.tap(BACK)
    g.alt("x"); pic("about"); g.tap(BACK); g.tap(PREV); pic("history"); g.tap(BACK)
    g.keys("\\"); g.keys("w"); pic("wield"); g.tap(CLICK); pic("wieldlist"); g.tap(BACK); g.tap(BACK)
    ok(g.alive(), "still running")
    return g

def options(build):
    """settings with Windows line ends; the whole start.sh, in the emulator"""
    g = Game(build, "options", 5); g.p.kill(); g.p.wait()
    t = open(g.work + "/options.txt").read().replace("#OPTIONS", "OPTIONS").replace("number_pad:1", "number_pad:0")
    open(g.work + "/options.txt", "w", newline="").write(t.replace("\n", "\r\n")); open(g.work + "/log", "w").close()
    g.start(BIN[build], seed=5); m = " ".join(g.screen()[0])
    ok("Ada" in m and "Valkyrie" in m and "error" not in g.text().lower(), "options with CR LF: " + m)
    return g

def recover(g):
    """what start.sh does before the game starts"""
    for f in os.listdir(g.work):
        if f.startswith("0") and f.endswith(".0"):
            subprocess.run(["qemu-arm", "-cpu", "pxa255", "./recover", f[:-2]] if g.build == "sim" else [TOP + "/out/pc/recover", f[:-2]],
                           cwd=g.work, check=True, stderr=subprocess.DEVNULL)

def left(g): return sorted(f for f in os.listdir(g.work) + os.listdir(g.work + "/save") if f.startswith("0"))
def wait_end(g):
    try: g.p.wait(20)
    except subprocess.TimeoutExpired: ok(False, "should have ended"); g.p.kill(); g.p.wait()
def place(g): return re.search(r"(Dlvl:\d+).*at=(\d+,\d+) moves=(\d+)", g.screen()[2]).groups()

def save(build):
    """save by Back; a crash; a shutdown signal; leaving alone: the game always goes on"""
    g = begin(Game(build, "save", 3)); g.keys("ssL")
    a = place(g); g.tap(BACK); g.keys("n"); ok(g.alive() and place(g) == a, "back, no")
    g.tap(BACK); g.keys("y"); wait_end(g); ok(left(g) == ["0ada"], "files after save %s" % left(g))
    g.start(BIN[build], seed=4); ok(place(g) == a, "restored"); ok(left(g) != ["0ada"], "save file used up")
    g.p.send_signal(15); wait_end(g); ok(left(g) == ["0ada"], "files after shutdown %s" % left(g))
    g.start(BIN[build], seed=5); ok(place(g) == a, "restored after shutdown")
    g.keys("ss"); g.p.kill(); g.p.wait(); recover(g); ok(left(g) == ["0ada"], "files after crash %s" % left(g))
    os.environ["NH_IDLE"] = "2000"
    g.start(BIN[build], seed=6); b = place(g); ok(b[0] == a[0], "restored after crash")
    ok("Restoring" in g.text(), "message")
    wait_end(g); ok(left(g) == ["0ada"], "files after idle exit %s" % left(g)); os.environ.pop("NH_IDLE")
    g.start(BIN[build], seed=7); ok(place(g) == b, "restored after idle exit")
    # giving up: tombstone, scores, nothing left
    g.keys("#"); g.type("quit"); g.keys("y")
    for i in range(12):
        if g.alive(): g.tap(ENTER if i % 2 else NEXT)
    wait_end(g); ok(left(g) == [], "files after quit %s" % left(g)); ok("ada" in open(g.work + "/logfile").read(), "score list")
    return g

def debug_mode(g, seed):
    g.p.kill(); g.p.wait(); open(g.work + "/sysconf", "a").write("WIZARDS=*\n"); open(g.work + "/log", "w").close()
    g.start(BIN[g.build], ["-D"], seed)

def wizard(build):
    """debug mode: tour of special levels, every kind of terrain and screen"""
    g = Game(build, "wizard", 9, "OPTIONS=role:Valkyrie,race:human,gender:female,align:neutral")
    debug_mode(g, 9)
    def pic(name): g.keep("%s/%s.%s.pgm" % (W, name, build))
    for lev in "2 5 10 20 25 30 40".split():
        g.alt("v"); g.type(lev)
        for i in range(6):
            if "SCREEN" in g.text().rsplit("PAGE", 1)[-1] and "at=" in g.screen()[2] and "[" not in " ".join(g.screen()[0][-1:]): break
            g.tap(NEXT)
        g.alt("f"); g.tap(NEXT); g.tap(NEXT); pic("level" + lev)
    ok(g.alive(), "still running"); return g

def random_keys(build):
    """a monkey at the keyboard, in the checked build"""
    import random
    end, n, deaths = time.time() + 25, 0, 0
    for seed in range(int(PART[6:]) * 100, int(PART[6:]) * 100 + 99):
        r = random.Random(seed)
        g = Game("pc", PART, seed, "OPTIONS=role:random,race:random,gender:random,align:random")
        wiz = int(PART[6:]) > 2
        if wiz: debug_mode(g, seed)
        else: begin(g)
        while g.alive() and time.time() < end:
            keys = []
            for i in range(60):
                c = r.choice("hjklyubnhjklyubnhjklyubnHJKLYUBN" "s,ioceqrzatfwWTPRdDEZxQpF;:_<>.@/$+^[(*" "abcdefg" "123" "\1\1\1\2\2\3\3\4\5\5\6\6\7")
                if c < " ": keys += [[0], [NEXT], [ENTER], [BACK], [ZOOM], [DOWN], [UP], [CLICK]][ord(c)]
                elif c.isupper(): keys += [SHIFT] + MAP[c.lower()] [:1] if False else [SHIFT, MAP[c.lower()][0], MAP[c.lower()][0] + 128, SHIFT + 128]
                else:
                    k = MAP.get(c, (57,))
                    if len(k) == 1: keys += [k[0], k[0] + 128]
                    elif k[0] == SHIFT: keys += [SHIFT, k[1], k[1] + 128, SHIFT + 128]
                    else: keys += [k[0], k[0] + 128, k[1], k[1] + 128]
            if wiz and r.random() < .5:
                for c in "vgf": g.alt(c); g.type(str(r.randint(1, 48)) if c == "v" else "dragon" if c == "g" else "")
            g.send(*keys); g.settle(); n += 60
        t = g.text()
        for bad in ("runtime error", "AddressSanitizer", "BAD RECT", "impossible", "Program in disorder", "Suddenly, the dungeon", "panic"):
            if bad in t: ok(False, "%s (seed %d)" % (bad, seed))
        if FAILS or time.time() > end: break
        deaths += 1; g.close()
    print("%d keys, %d games ended" % (n, deaths)); return g

if __name__ == "__main__" and PART != "x":
    f = {"start": start, "save": save, "options": options, "wizard": wizard}.get(PART)
    if not f: g = random_keys("pc"); g.close()
    else:
        shots = []
        for b in ("sim", "pc"):
            g = f(b); t = g.text(); g.close()
            if "BAD RECT" in t or "runtime error" in t or "AddressSanitizer" in t: ok(False, b + ": bad log")
            shots.append(sum(l.startswith("U ") for l in t.split("\n")))
        # whole games can't be the same: compilers order the calls for random numbers differently
        for n in ("commands", "commands2", "typing", "question", "help", "options") if PART == "start" else ():
            a, c = (open("%s/%s.%s.pgm" % (W, n, b), "rb").read() for b in ("sim", "pc"))
            if n in ("typing", "question"): a, c = a[:15 + 600 * 270], c[:15 + 600 * 270]     # not the map
            ok(a == c, "ARM and PC draw %s differently" % n)
        print("%s: %d updates (ARM), %d (PC)" % (PART, *shots))
    print("FAIL %s: %s" % (PART, "; ".join(FAILS)) if FAILS else "PASS " + PART)
