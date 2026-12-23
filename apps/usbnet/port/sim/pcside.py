# pcside.py SOCKET CMD...: in a private network namespace (unshare -rn), make the PC's end of the simulated
# cable: a "k1usb" interface joined to the emulator's serial port. Then run CMD and return its status.
import fcntl, os, select, socket, struct, subprocess, sys, threading, time
tap = os.open('/dev/net/tun', os.O_RDWR)
fcntl.ioctl(tap, 0x400454ca, struct.pack('16sH22x', b'k1usb', 0x1002))
subprocess.run('ip link set lo up; ip link set k1usb address 02:4b:31:00:00:02; sysctl -qw net.ipv6.conf.k1usb.disable_ipv6=1; ip link set k1usb up', shell=True, check=True)
s = socket.socket(socket.AF_UNIX)
for _ in range(100):
    try: s.connect(sys.argv[1]); break
    except OSError: time.sleep(.1)
ck = lambda b: struct.pack('>H', sum(c * (i % 7 + 1) for i, c in enumerate(b)) & 0xffff)
stat = dict(tx=0, rx=0, bad=0)
def pump():
    buf = b''
    while True:
        r, _, _ = select.select([tap, s], [], [])
        if tap in r:
            f = os.read(tap, 2000); f += ck(f); stat['tx'] += 1
            f = b'\xc0' + f.replace(b'\xdb', b'\xdb\xdd').replace(b'\xc0', b'\xdb\xdc') + b'\xc0'
            for i in range(0, len(f), 256):     # the kernel's serial buffer takes 512 bytes per 10 ms
                s.sendall(f[i:i + 256]); time.sleep(.006)
        if s in r:
            d = s.recv(65536)
            if not d: return
            buf += d; *fs, buf = buf.split(b'\xc0')
            for f in fs:
                f = f.replace(b'\xdb\xdc', b'\xc0').replace(b'\xdb\xdd', b'\xdb')
                if len(f) < 16: continue
                if ck(f[:-2]) == f[-2:]: os.write(tap, f[:-2]); stat['rx'] += 1
                else: stat['bad'] += 1
threading.Thread(target=pump, daemon=True).start()
ret = subprocess.run(sys.argv[2:]).returncode
print('frames', stat); os._exit(ret)
