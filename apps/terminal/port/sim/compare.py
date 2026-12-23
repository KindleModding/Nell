#!/usr/bin/env python3
"""Compare vt.c with tmux: both get the same random text and commands, and must show the same screen.
compare.py VTCHECK WORKDIR [SEEDS]"""
import os, random, subprocess, sys, time
from concurrent.futures import ThreadPoolExecutor
VT, W, SEEDS = os.path.abspath(sys.argv[1]), os.path.abspath(sys.argv[2]), int(sys.argv[3]) if len(sys.argv) > 3 else 150
os.makedirs(W, exist_ok=True); COLS, ROWS = 59, 24
TM = ["tmux", "-L", "k1vt%d" % os.getpid(), "-f", "/dev/null"]

def stream(r):
    out, n = [], lambda m: str(r.randint(1, m))
    # With the last column just filled, tmux erases and steps back differently from xterm and the Linux console, so
    # those commands get a cursor move first. The same goes for insert mode at the right edge.
    col = lambda: "\033[" + str(r.randint(6, COLS - 12)) + "G"
    for _ in range(r.randint(20, 400)):
        out.append(r.choice([
            lambda: "".join(r.choice("abcdefgh XYZ.") for _ in range(r.randint(1, 30))), lambda: "word " * r.randint(1, 16),
            lambda: "\r\n", lambda: "\r\n", lambda: "\n", lambda: "\r", lambda: col() + "\b" * r.randint(1, 5), lambda: "\t",
            lambda: "\033[" + n(ROWS + 3) + ";" + n(COLS + 3) + "H", lambda: "\033[" + n(9) + r.choice("ABCDEFG"), lambda: "\033[" + n(26) + "d",
            lambda: col() + "\033[" + r.choice(["", "1", "2"]) + "K", lambda: col() + "\033[" + r.choice(["", "", "1"]) + "J",
            lambda: col() + "\033[" + n(5) + r.choice("P@X"), lambda: "\033M",
            # Inserting and deleting lines: only inside the region and followed by \r. Elsewhere tmux differs from the VT102 rules.
            lambda: r.choice(["\033[r\033[" + n(24), "\033[3;15r\033[" + str(r.randint(3, 15))]) + "H\033[" + n(5) + r.choice("LM") + "\r", lambda: "\033D", lambda: "\033E",
            lambda: "\0337", lambda: "\0338", lambda: "\033[" + r.choice(["", "1", "7", "0;4"]) + "m",
            lambda: r.choice(["\033[3;15r", "\033[r", "\033[10;24r", "\033[1;9r"]), lambda: col() + "\033[4h" + "insert"[:r.randint(1, 6)] + "\033[4l",
            lambda: r.choice(["\033[?7l", "\033[?7h", "\033[?7h"]), lambda: "\033[" + n(3) + "S", lambda: "\033]0;title\007", lambda: "\033[?25l",
        ])())
    return "".join(out)

def one(seed):
    f = "%s/%d.vt" % (W, seed); data = stream(random.Random(seed))
    open(f, "w", newline="").write(data)
    mine = subprocess.run([VT, str(COLS), str(ROWS)], stdin=open(f), capture_output=True, text=True)
    s = "s%d" % seed
    # start only once the window has its size and no newline conversion
    subprocess.run(TM + ["new", "-d", "-s", s, "-x", str(COLS), "-y", str(ROWS), "stty raw -echo; cat '%s'; tmux wait-for -S %s; sleep 99" % (f, s)], check=True)
    subprocess.run(TM + ["wait-for", s], check=True, timeout=20); time.sleep(.15)
    ref = subprocess.run(TM + ["capture-pane", "-p", "-t", s], capture_output=True, text=True).stdout
    cur = subprocess.run(TM + ["display", "-p", "-t", s, "cursor #{cursor_x} #{cursor_y}"], capture_output=True, text=True).stdout
    subprocess.run(TM + ["kill-session", "-t", s])
    a = [l.rstrip() for l in mine.stdout.split("\n")[:-1]]; b = [l.rstrip() for l in ref.split("\n")[:ROWS]] + [cur.strip()]
    # tmux counts the cursor one further when the last column is filled
    a[-1] = a[-1].replace("cursor %d " % (COLS - 1), "cursor %d " % COLS); b[-1] = b[-1].replace("cursor %d " % (COLS - 1), "cursor %d " % COLS)
    if mine.returncode or a != b:
        open("%s/%d.diff" % (W, seed), "w").write("\n".join("%s|%-60s|%s" % (" " if x == y else "*", x, y) for x, y in zip(a, b)) + mine.stderr)
        return seed

try:
    subprocess.run(TM + ["new", "-d", "-s", "keep", "sleep 300"], check=True)
    with ThreadPoolExecutor(6) as ex: bad = [x for x in ex.map(one, range(SEEDS)) if x is not None]
finally: subprocess.run(TM + ["kill-server"])
print("%s compare: %d of %d screens differ from tmux %s" % ("FAIL" if bad else "PASS", len(bad), SEEDS, bad[:12]))
