# run.py QEMU_ROOT KERNEL INITRD LOG SECONDS SERIAL [CMDLINE]: boot the Kindle's kernel on an emulated PXA255.
# The console (third serial port) goes to LOG; SERIAL is QEMU's name for the other end of the first one (/dev/tts/0).
# Stops when the log says K1SIM-END.
import sys, struct, subprocess, os, time
q, k, i, log, sec, ser = sys.argv[1:7]; extra = sys.argv[7] if len(sys.argv) > 7 else ''
sz = os.path.getsize(i); RD = 0xa0800000
cmd = ('console=ttyS2,115200n8 root=/dev/ram0 rw init=/linuxrc ramdisk_size=16384 ' + extra).encode() + b'\0'
cmd += b'\0' * (-len(cmd) % 4)
tag = lambda t, b: struct.pack('<II', 2 + len(b) // 4, t) + b
open(log + '.tags', 'wb').write(
    tag(0x54410001, struct.pack('<III', 1, 4096, 0)) + tag(0x54410002, struct.pack('<II', 0x4000000, 0xa0000000)) +
    tag(0x54420005, struct.pack('<II', RD, sz)) + tag(0x54410009, cmd) + struct.pack('<II', 0, 0))
# reset code: r0 = 0, r1 = 627 (the machine number), r2 = the tags, then jump to the kernel
fl = struct.pack('<7I', 0xe3a00000, 0xe59f1004, 0xe59f2004, 0xe59ff004, 627, 0xa0000100, 0xa0008000)
open(log + '.flash', 'wb').write(fl.ljust(16 << 20, b'\xff'))
env = dict(os.environ, LD_LIBRARY_PATH=f'{q}/usr/lib/x86_64-linux-gnu:{q}/lib/x86_64-linux-gnu')
args = [q + '/usr/bin/qemu-system-arm', '-M', 'connex', '-display', 'none', '-monitor', 'none', '-L', q + '/usr/share/qemu',
        '-drive', f'if=pflash,format=raw,file={log}.flash']
for f, a in (k, 0xa0008000), (log + '.tags', 0xa0000100), (i, RD): args += ['-device', f'loader,file={f},addr={a:#x},force-raw=on']
args += ['-serial', ser, '-serial', 'null', '-serial', 'file:' + log, '-serial', 'null', '-no-reboot']
open(log, 'w').close()
p = subprocess.Popen(args, env=env, stdin=subprocess.DEVNULL, stderr=open(log + '.err', 'w'))
end = time.time() + float(sec)
while time.time() < end and p.poll() is None and b'K1SIM-END' not in open(log, 'rb').read(): time.sleep(.2)
p.kill(); p.wait()
