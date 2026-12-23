"""Play the real Kindle Doom binary in qemu with scripted keys and a fake screen.

usage: play.py WORKDIR DOOM_SIM DOOM1.WAD play|save
Every displayed screen is saved in WORKDIR/play_PART/shots/. Exits nonzero if
the game dies, draws while time should be frozen, fails to save, or won't quit.
"""
import os,sys,time,subprocess,threading
S,sim,wad=map(os.path.abspath,sys.argv[1:4]); part=sys.argv[4]; bad=[]; root=S+"/root_"+part; run=S+"/play_"+part
subprocess.run(["rm","-rf",run]); os.makedirs(run+"/shots")
os.makedirs(root+"/dev/fb",exist_ok=True); os.makedirs(root+"/dev/misc",exist_ok=True)
open(root+"/dev/fb/0","wb").write(b"\0"*120000)
k=root+"/dev/misc/keyboard"
if os.path.lexists(k): os.remove(k)
os.mkfifo(k); fd=os.open(k,os.O_RDWR|os.O_NONBLOCK)
os.symlink(wad,run+"/doom1.wad")
log=open(run+"/log","w")
p=subprocess.Popen(["qemu-arm","-cpu","pxa255","-L",root,sim],cwd=run,stdout=log,stderr=log)
t0=time.time()
def note(s):
    if p.poll() is not None and s!="end": log.flush(); sys.exit("DIED early at %s: exit %s\n%s"%(s,p.poll(),open(run+"/log").read()[-1500:]))
    log.flush(); print("%.1f %s [shot %d]"%(time.time()-t0,s,len(os.listdir(run+"/shots"))),flush=True)
def tap(c,wait=1.4): os.write(fd,bytes([c])); time.sleep(.1); os.write(fd,bytes([c+128])); time.sleep(wait)
def hold(c,s): os.write(fd,bytes([c])); time.sleep(s); os.write(fd,bytes([c+128])); time.sleep(.8)

def shots(): return len(os.listdir(run+"/shots"))
def frozen(what):       # nothing may be drawn while time is stopped
    time.sleep(2.6); a=shots(); time.sleep(1.5); b=shots(); a==b or bad.append(what); note(what+(": frozen ok" if a==b else ": NOT FROZEN %d->%d"%(a,b)))
time.sleep(3); frozen("title")
tap(91,2); note("menu"); tap(28,2); tap(28,2); note("skill"); tap(28,3); frozen("in level")
if part=="play":
    hold(17,3); note("walked"); frozen("after walk"); tap(30,.2); frozen("small turn"); tap(57); frozen("fired")
    tap(50,2); note("map"); tap(50,2); tap(90,3); note("AA")
    tap(20,3); a=shots(); time.sleep(1.5); note("T realtime, updates %d"%(shots()-a)); tap(25,3); note("P dots"); tap(25,3); tap(20,3); tap(19,3); note("R")
    tap(91,2); downs=5
else:
    tap(91,2); tap(31); tap(31); tap(31); note("menu on save"); tap(28,2); note("save slots"); tap(28)
    for c in (17,18,30,25,20): tap(c,.9)
    note("typed weapt"); tap(28,3); note("saved"); hold(32,2); note("moved after save")
    tap(91,2); tap(17); note("menu load"); tap(28,2); note("load slots"); tap(28,3); note("loaded")
    tap(91,2); downs=3
for i in range(downs): tap(31,1)
note("menu quit"); tap(28,2.5); note("quit prompt"); tap(21,3)
try:
    code=p.wait(5); print("exit",code)
    if code: bad.append("exit code")
except subprocess.TimeoutExpired: print("STILL RUNNING"); p.kill(); p.wait(); bad.append("quit")
text=open(run+"/log",errors="replace").read()
if "BAD RECT" in text or "FAULT" in text: bad.append("log")
if part=="save" and not os.path.exists(run+"/.savegame/doomsav0.dsg"): bad.append("no save file")
print("FAIL: "+", ".join(bad) if bad else "PASS")
sys.exit(1 if bad else 0)
