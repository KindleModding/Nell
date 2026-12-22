#!/usr/bin/env python3
"""Emulated tests for the terminal. play.py WORKDIR PART BUILD   (BUILD: sim = ARM, pc = memory-checked)
Runs the Kindle's own shell and programs inside a copy of its root filesystem (WORKDIR/root)."""
import array, atexit, fcntl, os, random, shutil, subprocess, sys, termios, time
TOP = os.path.abspath(os.path.dirname(__file__) + "/../.."); sys.path.insert(0, TOP + "/../frotz/port/sim")
from session import MAP, ENTER, BKSP, SHIFT, ALT, AA, BACK, SYM, NEXT, PREV, UP, DOWN, CLICK
# This script deletes and recreates its own folders in WORKDIR, so be sure about what that is.
if len(sys.argv) != 4 or not sys.argv[1].strip() or os.path.realpath(sys.argv[1]) in ("/", os.path.expanduser("~")) or not os.path.isdir(sys.argv[1] + "/root/bin"):
    sys.exit("FAIL: usage: play.py WORKDIR PART BUILD, with a WORKDIR prepared by test.sh")
W, PART, BUILD = os.path.abspath(sys.argv[1]), sys.argv[2], sys.argv[3]
KEYS = dict(MAP)
for c, base in zip("+=#$%/_<>[]\\~^|{}`", "dfghjklzxcvbnm5678"): KEYS.setdefault(c, (SYM, MAP[base][0]))
FAILS = []
def ok(cond, what):
    if not cond: FAILS.append(what); print("FAIL", what)

class Term:
    def __init__(self, name, script=None, shell=None, settings=None):
        """script: start this instead of start.sh (sim); shell: instead of the Kindle's (pc)"""
        self.name = name; self.dir = "%s/%s.%s" % (W, name, BUILD)
        if os.path.exists(self.dir): shutil.rmtree(self.dir)
        self.app = self.dir + "/us/homebrew/Terminal"; shutil.copytree(TOP + "/kindle/Terminal", self.app); os.mkdir(self.app + "/shots")
        os.makedirs(self.dir + "/root/dev/fb"); os.makedirs(self.dir + "/root/dev/misc")
        self.fbfile = self.dir + "/root/dev/fb/0"; open(self.fbfile, "wb").write(b"\0" * 120000)
        self.kb = self.dir + "/root/dev/misc/keyboard"; os.mkfifo(self.kb); self.fd = os.open(self.kb, os.O_RDWR | os.O_NONBLOCK)
        os.mkdir(self.dir + "/root/dev/sound"); self.dsp = self.dir + "/root/dev/sound/dsp"; open(self.dsp, "w").close()
        open(self.dir + "/us/hello.txt", "w").write("".join("line %d of the file\n" % i for i in range(1, 101)))
        if settings is not None: open(self.app + "/settings", "w").write(settings)
        box = ["bwrap", "--die-with-parent", "--unshare-pid", "--unshare-user", "--uid", "0", "--gid", "0", "--ro-bind", W + "/root", "/", "--proc", "/proc", "--tmpfs", "/tmp",
               "--tmpfs", "/mnt", "--dir", "/mnt/us", "--bind", self.dir + "/us", "/mnt/us"]
        if BUILD == "sim":      # everything, start.sh included, inside the Kindle's filesystem
            shutil.copy(TOP + "/out/term.sim", self.app + "/term")
            if script: open(self.app + "/start.sh", "w").write(script)
            cmd = box + ["--dev", "/dev", "--bind", self.fbfile, "/dev/fb/0", "--bind", self.kb, "/dev/misc/keyboard", "--bind", self.dsp, "/dev/sound/dsp",
                         "--chdir", "/mnt/us/homebrew/Terminal", "/bin/sh", "./start.sh"]
        else:                   # only the shell runs there
            sh = self.dir + "/shell"
            open(sh, "w").write("#!/bin/sh\nexec " + " ".join(box) + " --dev /dev --clearenv --setenv TERM vt100 --setenv PATH /bin:/usr/bin:/usr/sbin:/sbin "
                "--setenv HOME /mnt/us --setenv PS1 '\\w \\$ ' --setenv ENV /mnt/us/homebrew/Terminal/shellrc --chdir /mnt/us /bin/sh -i\n"); os.chmod(sh, 0o755)
            cmd = [TOP + "/out/term.pc", "/", shell or sh]
        self.log = open(self.dir + "/log", "w")
        env = dict(os.environ, SIM_ROOT=self.dir + "/root", ASAN_OPTIONS="detect_leaks=0")
        self.p = subprocess.Popen(cmd, cwd=self.app, stdout=self.log, stderr=self.log, env=env); self.last = 0
        atexit.register(lambda p=self.p: p.poll() is None and p.kill())
        self.settle()
    def alive(self): return self.p.poll() is None
    def logged(self): return open(self.dir + "/log", errors="replace").read()
    def state(self):
        for i in range(100):
            try: t = open(self.app + "/state", encoding="latin-1").read()
            except FileNotFoundError: t = ""
            if t.count("\n") > 3: return t
            time.sleep(.01)
        return "0 cols"
    def settle(self, limit=25):
        """wait until the program has seen every key and has had nothing to do for a moment"""
        end = time.time() + limit
        while self.alive():
            left = array.array("i", [0]); fcntl.ioctl(self.fd, termios.FIONREAD, left); n = int(self.state().split()[0])
            if left[0] == 0 and n > self.last: self.last = n; return
            if time.time() > end: raise SystemExit("FAIL %s: still busy" % self.name)
            time.sleep(.02)
    def until(self, what, limit=20):
        end = time.time() + limit
        while what not in self.screen() and time.time() < end: time.sleep(.1)
    def send(self, *codes, settle=True):
        if settle: self.last = int(self.state().split()[0])
        os.write(self.fd, bytes(codes))
        if settle: self.settle()
    def tap(self, *codes):
        for c in codes: self.send(c, c + 128)
    def text(self, s, enter=False, settle=True):
        out = []
        for c in s:
            k = KEYS[c.lower()]
            if c.isupper(): k = (SHIFT, k[0])
            if len(k) == 1: out += [k[0], k[0] + 128]
            elif k[0] == SHIFT: out += [SHIFT, k[1], k[1] + 128, SHIFT + 128]
            else: out += [k[0], k[0] + 128, k[1], k[1] + 128]
        if enter: out += [ENTER, ENTER + 128]
        self.send(*out, settle=settle)
    def run(self, s): self.text(s, enter=True)
    def alt(self, code): k = KEYS[code][0] if isinstance(code, str) else code; self.send(ALT, k, k + 128, ALT + 128)
    def shift(self, code): self.send(SHIFT, code, code + 128, SHIFT + 128)
    def rows(self): return self.state().split("\n")[1:]
    def screen(self): return "\n".join(self.rows())
    def last_line(self): return self.screen().rstrip().split("\n")[-1]
    def info(self): h = self.state().split("\n")[0].split(); return {k: int(h[h.index(k) + 1]) for k in ("cols", "rows", "cursor", "view", "top", "end")}
    def shots(self): return sorted(os.listdir(self.app + "/shots"))
    def keep(self, name): shutil.copy(self.app + "/shots/" + self.shots()[-1], "%s/%s.%s.pgm" % (W, name, BUILD))
    def updates(self): return [l for l in self.logged().split("\n") if l.startswith("U ")]
    def full(self, since): return sum("full=1" in x for x in self.updates()[since:])
    def panel_true(self):
        """the e-ink shows exactly what is in memory, so nothing drawn was left unsent"""
        a = open(self.fbfile, "rb").read(); b = open(self.app + "/shots/" + self.shots()[-1], "rb").read()[15:]
        return b == bytes(255 - 85 * (v >> s & 3) for v in a for s in (6, 4, 2, 0))
    def settle_after(self): time.sleep(.6)
    def leave(self):
        """Back; the PC build asks even at the prompt, because its shell runs inside bwrap"""
        self.send(BACK, BACK + 128, settle=False); time.sleep(.5)
        if BUILD == "pc": self.text("y", settle=False)
        self.close(0)
    def close(self, ret=None):
        if ret is not None:
            try: self.p.wait(8)
            except subprocess.TimeoutExpired: pass
            ok(self.p.returncode == ret, "%s: exit status %s" % (self.name, self.p.returncode))
        log = self.logged()
        for bad in ("BAD RECT", "ERROR: Addr", "runtime error", "FAULT"): ok(bad not in log, self.name + ": " + bad)
        if self.alive(): self.p.kill()
        self.p.wait(); os.close(self.fd)

def shell():
    """the shell: root, editing, history, stopping programs, exit"""
    t = Term("shell"); ok(t.last_line() == "/mnt/us #", "prompt with # in /mnt/us"); t.keep("start")
    t.run("id"); ok("uid=0" in t.screen(), "root")
    t.run("ll hello.txt"); ok("-rw" in t.screen(), "shellrc is read")
    t.text("cat hel"); t.alt(" "); ok("cat hello.txt" in t.screen(), "Tab completes"); t.shift(BKSP); ok("cat hello.txt" not in t.screen(), "erase the line")
    t.run("echo one two"); t.tap(UP, UP); ok(t.last_line().endswith("ll hello.txt"), "wheel: earlier command"); t.tap(DOWN)
    ok(t.last_line().endswith("# echo one two"), "wheel down"); t.send(ALT, UP, UP + 128, UP, UP + 128, ALT + 128); t.text("X"); t.tap(CLICK)
    ok("one tXwo" in t.screen(), "move sideways and insert")
    t.run("echo 'a|b' \"c\" $((6*7)) {x} [y] ~ `echo hi` | sed s/a/Q/"); ok("Q|b c 42 {x} [y] /mnt/us hi" in t.screen(), "symbols")
    t.run("sleep 50"); t.alt("c"); ok(t.last_line().endswith("#"), "Ctrl+C")
    t.run("cat"); t.run("echoed"); t.alt("d"); t.alt("d");       # the Kindle's cat needs it twice
    ok(t.screen().count("echoed") == 2 and t.last_line().endswith("#"), "Ctrl+D")
    t.alt("."); t.alt("/"); t.alt("@"); ok(t.last_line().endswith("# -|'"), "Alt symbols"); t.shift(BKSP)
    t.run("sleep 60"); t.tap(BACK); ok("Still running: " in t.screen(), "Back asks"); t.keep("question"); t.text("n"); ok(t.alive() and "Still" not in t.screen(), "stay")
    ok(t.panel_true(), "all drawn is shown"); t.alt("c"); t.text("exit", enter=True, settle=False); t.close(0)
    t = Term("back"); t.leave()
    t = Term("stop"); t.run("sleep 77 | cat"); t.tap(BACK); t.text("y", settle=False); t.close(0)

def view():
    """long output, looking back, letter sizes, few updates"""
    t = Term("view", settings="2"); n = len(t.updates()); t.run("cat hello.txt"); u = len(t.updates()) - n
    ok(u <= 4, "100 lines in few updates: %d" % u); ok("line 100 of" in t.screen() and "line 75 of" in t.screen(), "a full page of long output")
    n = len(t.updates()); t.run("echo hi"); ok(t.full(n) == 1, "one jump: %d" % t.full(n))
    i = t.info(); ok(i["end"] - i["view"] < i["rows"] * .7, "leaves room"); t.keep("jump")
    n = len(t.updates())
    for k in range(4): t.run("echo %d" % k)
    ok(t.full(n) == 0, "no flash while there is room: %d" % t.full(n))
    n = len(t.updates()); t.run("for i in 1 2 3 4 5 6 7 8 9 10; do echo n$i; sleep 1; done"); t.until("n10"); time.sleep(1.5)
    ok(t.full(n) <= 2, "slow output doesn't flash at each line: %d" % t.full(n))
    t.tap(PREV); ok("Earlier text" in t.screen(), "look back"); t.keep("back")
    for i in range(20): t.tap(PREV)
    ok("(the start)" in t.screen() and "Sym: symbols" in t.screen(), "back to the start"); t.tap(NEXT); ok("(the start)" not in t.screen(), "forward")
    t.text("e"); ok("Earlier" not in t.screen() and t.last_line().endswith("# e"), "typing goes back to the end"); t.tap(BKSP)
    t.run("clear"); ok(t.rows()[0].startswith("/mnt/us #") and not t.rows()[1], "clear")
    t.run("echo " + "0123456789" * 10 + "END"); seen = set()
    for i in range(4):
        t.tap(AA); s = t.screen(); seen.add(t.info()["cols"]); t.keep("size%d" % i)
        ok("0123456789" * 10 + "END" in s.replace("\n", ""), "lines wrapped again at %s" % t.info()["cols"]); ok(t.panel_true(), "shown size")
        t.run("stty size"); c = t.info(); ok("%s %s" % (c["rows"], c["cols"]) in t.screen(), "stty size")
    ok(len(seen) == 4, "four sizes"); ok(open(t.app + "/settings").read().strip() == "2", "size kept")
    n = len(t.updates()); t.shift(AA); ok("full=1" in t.updates()[-1] and len(t.updates()) == n + 1, "clean the screen")
    t.text("i=0; while true; do i=$((i+1)); echo number $i; done", enter=True, settle=False); time.sleep(3); n = len(t.updates()); time.sleep(3); more = len(t.updates()) - n; ok(1 <= more <= 5, "endless output: %d updates in 3 s" % more)
    t.alt("c"); t.run("echo done$((1+1))"); ok("done2" in t.screen(), "Ctrl+C stops endless output"); t.leave()

def programs():
    """vi, more, top, the symbol panel, styles"""
    t = Term("programs"); t.run("vi hello.txt"); ok(t.rows()[0] == "line 1 of the file", "vi shows the file"); t.keep("vi")
    n = len(t.updates()); t.text("jjj"); t.text("x"); ok(t.rows()[3] == "ine 4 of the file", "vi: delete"); ok(t.full(n) == 0, "vi: no flash")
    t.text("i"); t.text("Hello "); t.alt("1"); t.keep("vi2"); t.alt("f"); ok("line 30 of" in t.screen(), "vi: next page")
    t.text(":"); t.text("wq", enter=True); ok("Hello ine 4 of the file" in open(t.dir + "/us/hello.txt").read(), "vi saves")
    t.run("echo back"); ok("back" in t.screen(), "after vi")
    n = len(t.updates()); [t.run("echo %d" % i) for i in range(4)]; ok(t.full(n) <= 1, "after vi, scrolling is by jumps: %d" % t.full(n))
    t.run("more hello.txt"); ok("--More--" in t.screen() and "line 1 of" in t.screen(), "more: whole first page")
    t.text(" "); ok("--More--" in t.screen() and "line 30 of" in t.screen(), "more: next"); t.keep("more"); t.text("q")
    n = len(t.updates()); t.run("vi"); t.text("iabc"); t.alt("1"); ok("beep" not in t.screen(), "vi: Esc"); n = len(t.updates()); t.alt("1"); time.sleep(.5)
    ok(t.rows()[0].endswith(" beep") and t.rows()[0].startswith("abc"), "vi: second Esc shows a note"); u = t.updates()[n:]; ok(len(u) == 1 and "part" in u[0], "and nothing else: %s" % u); t.keep("beep")
    t.text(":q!", enter=True); ok("beep" not in t.screen() and t.last_line().endswith("#"), "vi without a name: left with :q!")
    open(t.dir + "/us/inv", "w").write("\033[H\033[7m" + "0" * 59 * 30 + "\033[0m"); t.run("cat inv; sleep 3"); t.until("000"); ok(open(t.fbfile, "rb").read().count(255) > 60000, "a screen that stays inverted is shown"); time.sleep(3); t.run("clear")
    t.run("top"); t.until("PID"); t.settle_after(); ok("PID" in t.screen().upper(), "top"); t.keep("top"); t.alt("c")
    t.tap(SYM); ok("Alt + letter" in t.screen(), "panel"); t.keep("panel"); t.text("j"); ok("Alt + letter" not in t.screen() and t.last_line().endswith("%"), "symbol typed"); t.shift(BKSP)
    t.tap(SYM); t.tap(BACK); ok(t.alive() and "Alt + letter" not in t.screen(), "Back closes the panel")
    open(t.dir + "/us/styles", "w", encoding="utf-8").write("\033(0lqqk\nx  x\nmqqj\033(B\n\033[7mreverse\033[0m \033[1mbold\033[0m \033[4munder\033[0m caf\u00e9 \u2502\n")
    t.run("cat styles"); ok("caf\u00e9 #" in t.screen(), "UTF-8"); t.keep("styles")
    ok(t.panel_true(), "all shown"); t.leave()

def cursor():
    """no cursor while typing; it comes back; small updates while typing"""
    t = Term("cursor"); ok(t.info()["cursor"] >= 0, "cursor at the prompt"); n = len(t.updates())
    t.text("echo hi"); ok(t.info()["cursor"] == -1, "hidden while typing"); u = t.updates()[n:]; ok(1 <= len(u) <= 3 and all("part" in x for x in u), "typing: %d updates" % len(u))
    for x in u: a = list(map(int, x.split()[-4:])); ok(a[3] - a[1] <= 56 and a[3] >= a[1] + 24, "typing area %s" % a)
    n = len(t.updates()); time.sleep(3); ok(len(t.updates()) == n + 1 and "part" in t.updates()[-1], "back after a pause"); ok(t.panel_true(), "all shown"); t.close()

def broken():
    """a shell that can't start; settings out of range"""
    t = Term("noshell", script="exec ./term /mnt/us /nonexistent\n", shell="/nonexistent", settings="99")
    t.until("ended by itself"); s = open(t.fbfile, "rb").read(); ok(any(s), "says something"); t.keep("noshell")
    ok("shell ended after" in t.logged(), "log says why"); t.send(ENTER, ENTER + 128, settle=False); t.close(1)

def beep():
    """a beep is heard and noted, once; the terminal goes on meanwhile; BEEP=off"""
    t = Term("beep"); t.alt(" "); t.text("nosuchthing"); t.alt(" "); time.sleep(.6); ok(t.rows()[0].endswith(" beep"), "note")
    a = array.array("h", open(t.dsp, "rb").read()); left = a[::2]; tone = left[:5292]
    ok(len(a) == 2 * 7497 and left == a[1::2], "length %d" % len(a)); ok(max(tone) in range(11000, 13000) and min(tone) in range(-13000, -11000), "loudness %d" % max(tone))
    ok(sum(x < 0 <= y for x, y in zip(tone, tone[1:])) in range(118, 122), "1 kHz"); ok(not any(left[5292:]), "silence at the end")
    ok("SOUND c0045005 16" in t.logged() and "SOUND c0045003 1" in t.logged() and "SOUND c0045002 44100" in t.logged(), "sound settings")
    t.text("x"); ok("beep" not in t.rows()[0], "note goes away"); t.leave()
    if BUILD == "sim":
        t = Term("quiet", script=open(TOP + "/kindle/Terminal/start.sh").read().replace("BEEP=on", "BEEP=off")); t.text("nosuchthing"); t.alt(" "); time.sleep(.5)
        ok(t.rows()[0].endswith(" beep") and os.path.getsize(t.dsp) == 0, "BEEP=off"); t.leave()

def native():
    """the question names the command; with the PC's own shell, because under qemu the process list shows the emulator"""
    if BUILD == "sim": return
    for cmd, want in (("sleep 60", "sleep 60"), ("sleep 60 60 60 60 60 60 60 60 60 60 60", "sleep 60 60 60 60 60 60 60 60...")):
        t = Term("native", shell="/bin/sh"); t.run(cmd); t.tap(BACK); q = [l for l in t.rows() if "Still" in l]; ok(q == [" Still running: " + want], "names the command: %s" % q)
        t.text("y", settle=False); t.close(0)

def rand():
    """random keys, with output running"""
    names = [k[0] for k in MAP.values()] + [ENTER, BKSP, SHIFT, ALT, AA, SYM, NEXT, PREV, UP, DOWN, CLICK, AA, SYM, PREV, PREV, ENTER, 114, 0, 127]
    for seed in range(3):
        r = random.Random(seed); t = Term("rand%d" % seed); t.text("while true; do cat hello.txt; sleep 1; done &", enter=True, settle=False)
        end = time.time() + 12
        while time.time() < end and t.alive():
            try: os.write(t.fd, bytes(x for _ in range(r.randint(1, 12)) for c in [r.choice(names)] for x in (c, c + 128)))
            except BlockingIOError: pass
            time.sleep(.05)
        ok(t.alive() or t.p.returncode == 0, "random keys %d: %s" % (seed, t.p.returncode)); t.close()

globals()[PART]()
print("%s %s %s" % ("FAIL" if FAILS else "PASS", PART, BUILD), "; ".join(FAILS)[:300]); sys.exit(bool(FAILS))
