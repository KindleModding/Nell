"""Run the Kindle Frotz (ARM under qemu, or the PC build) with a scripted keyboard and a fake screen."""
import array, fcntl, os, shutil, subprocess, termios, time
ENTER, BKSP, SHIFT, ALT, AA, BACK, SYM, NEXT, PREV, UP, DOWN, CLICK = 28, 14, 42, 56, 90, 91, 95, 124, 109, 122, 123, 92
MAP = {}
for start, row in ((2, "1234567890"), (16, "qwertyuiop"), (30, "asdfghjkl"), (44, "zxcvbnm"), (52, "./"), (57, " "), (94, "@")):
    for i, c in enumerate(row): MAP[c] = (start + i,)
for c, base in zip("!@#$%^&*(),?\"", "1234567890./@"): MAP.setdefault(c, (SHIFT, MAP[base][0]))
for c, base in (("'", "e"), (":", "u"), (";", "y"), ("-", "i")): MAP[c] = (SYM, MAP[base][0])

class Session:
    def __init__(self, binary, work, app, args=(), seed=1234):
        """work: new folder for this run; app: folder with games/ to copy into it"""
        self.work = os.path.abspath(work); shutil.rmtree(self.work, ignore_errors=True)
        shutil.copytree(app, self.work)
        for d in ("shots", "root/dev/fb", "root/dev/misc"): os.makedirs(self.work + "/" + d, exist_ok=True)
        open(self.work + "/root/dev/fb/0", "wb").write(b"\0" * 120000)
        k = self.work + "/root/dev/misc/keyboard"; os.mkfifo(k); self.fd = os.open(k, os.O_RDWR | os.O_NONBLOCK)
        self.start(binary, args, seed)
    def start(self, binary, args=(), seed=1234):
        binary = os.path.abspath(binary); root = self.work + "/root"
        cmd = [binary] if binary.endswith(".pc") else ["qemu-arm", binary]
        env = dict(os.environ, FROTZ_SEED=str(seed), SIM_ROOT=root, QEMU_LD_PREFIX=root, QEMU_CPU="pxa255", ASAN_OPTIONS="detect_leaks=0")
        self.log = open(self.work + "/log", "a")
        self.p = subprocess.Popen(cmd + list(args), cwd=self.work, stdout=self.log, stderr=self.log, env=env)
        time.sleep(.3); self.settle()
    def text(self): return open(self.work + "/log", errors="replace").read()
    def settle(self, limit=30):
        """wait until every key is read and the program sleeps"""
        same, last, end = 0, None, time.time() + limit
        while same < 3:
            if self.p.poll() is not None: return
            if time.time() > end: raise SystemExit("still busy: " + self.work)
            left = array.array("i", [0]); fcntl.ioctl(self.fd, termios.FIONREAD, left)
            st = open("/proc/%d/stat" % self.p.pid).read().rsplit(")", 1)[1].split()
            now = (st[11], st[12], left[0])
            same = same + 1 if now == last and left[0] == 0 and st[0] == "S" else 0
            last = now; time.sleep(.02)
    def send(self, *codes): os.write(self.fd, bytes(codes))
    def tap(self, code, settle=True):
        self.send(code, code + 128)
        if settle: self.settle()
    def type(self, s, enter=True):
        """all keys in one write, so that how much shows per update doesn't depend on timing"""
        out = []
        for c in s:
            k = MAP[c.lower()]
            if len(k) == 1: out += [k[0], k[0] + 128]
            elif k[0] == SHIFT: out += [SHIFT, k[1], k[1] + 128, SHIFT + 128]
            else: out += [k[0], k[0] + 128, k[1], k[1] + 128]
        if enter: out += [ENTER, ENTER + 128]
        self.send(*out); self.settle()
    def alt(self, c): k = MAP[c][0]; self.send(ALT, k, k + 128, ALT + 128); self.settle()
    def shot(self): return sorted(os.listdir(self.work + "/shots"))[-1]
    def pixels(self): return open(self.work + "/shots/" + self.shot(), "rb").read()[15:]
    def keep(self, name): shutil.copy(self.work + "/shots/" + self.shot(), name)
    def alive(self): return self.p.poll() is None
    def close(self):
        if self.alive(): self.p.kill()
        self.p.wait(); os.close(self.fd); self.log.close()
