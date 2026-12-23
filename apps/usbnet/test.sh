#!/bin/bash
# Build and test without the Kindle, in about a minute and a half. test.sh [WORKDIR]. Needs ../../extracted and module/setup.sh.
# The Kindle's real kernel runs in QEMU with a simulated USB chip and PC port, and a real ssh client logs in through it.
set -eu
cd "$(dirname "$0")"; HERE="$PWD"; FW="$(cd ../../extracted/fw && pwd)"; S="$HERE/port/sim"; Q="$HERE/out/tc/qemu/root"; FB=../../lib
W="${1:-$HERE/out/test}"; mkdir -p "${W:?}"; W="$(cd "$W" && pwd)"
if [ "$W" = / ] || [ "$W" = "$HOME" ]; then echo "refusing to use $W as the test folder" >&2; exit 1; fi
rm -f "${W:?}"/{dhcp,ui,real,high,full,high.pc,full.pc}.log "${W:?}/high/ser" "${W:?}/full/ser"; mkdir -p "$W"/{app,ui,high,full}
./build.sh test > "$W/build.txt"; module/build.sh test >> "$W/build.txt"
gcc -g -O1 -fsanitize=address,undefined "-DVBUS=\"$W/ui/vbus\"" -DPC -DSIM -I$FB -std=gnu99 -fsigned-char -fno-strict-aliasing -fwrapv -w \
    -Wl,--wrap=ioctl,--wrap=open ../terminal/port/sim/simwrap.c port/usbnet.c $FB/{k1fb,k1key,k1text,fonts,fault}.c -o out/usbnet.pc
python3 -I "$S/patchk.py" "$FW/kernel" "$W/kern" > /dev/null
# The program as on the Kindle, but with the simulated module and a stand-in for the screen
sed 's/k1ether/simether/g' "kindle/USB Network/start.sh" > "$W/app/start.sh"; cp "kindle/USB Network/dropbear" out/ko/simether.ko "$W/app/"
cp "$S/usbnet.stub" "$W/app/usbnet"; cp "kindle/USB Network/usbnet" "$W/usbnet.real"; chmod 755 "$W"/app/* "$W/usbnet.real"
sed 's|modprobe g_file_storage|insmod /t/g_file_storage.ko|' "$FW/opt/etc/rc.d/init.d/usb" > "$W/usb"
echo "root:$(openssl passwd -1 -salt k1simulx fiona):10933:0:99999:7:::" > "$W/shadow"
KO="$FW/opt/lib/modules/2.6.10-lab126/kernel/drivers/usb/gadget"
"$S/mkroot.sh" "$FW" "$W/ssh.ext2" "$S/init.ssh" out/ko/{k1simhc,simpdc,hostnet}.ko "$KO/g_file_storage.ko" out/pump "$W"/{usbnet.real,shadow,usb,app} \
    "$FW/opt/usr/sbin/netwatchd" "$(find -L "$FW/opt" -name libexecclient.so -type f | head -1)"
"$S/mkroot.sh" "$FW" "$W/real.ext2" "$S/init.real" "kindle/USB Network/k1ether.ko" "$KO"/{pdc,g_file_storage}.ko
timeout 100 out/dhcpcheck > "$W/dhcp.log" 2>&1 &
timeout 30 unshare -rn bash "$S/ui.sh" "$W/ui" "$HERE/out/usbnet.pc" > "$W/ui.log" 2>&1 &
python3 "$S/run.py" "$Q" "$W/kern" "$W/real.ext2" "$W/real.log" 40 null 2>/dev/null &
for s in high full; do
    python3 "$S/run.py" "$Q" "$W/kern" "$W/ssh.ext2" "$W/$s.log" 115 "unix:$W/$s/ser,server=on,wait=off" ${s}speed 2>/dev/null &
    (sleep 1; timeout 105 unshare -rn python3 "$S/pcside.py" "$W/$s/ser" bash "$S/pc.sh" "$W/$s" > "$W/$s.pc.log" 2>&1) &
done
wait
for f in real high full; do grep -q K1SIM-END "$W/$f.log" || echo "FAIL: did not finish" >> "$W/$f.log"; done
for f in high.pc full.pc; do grep -q 'session survives sleep' "$W/$f.log" || echo "FAIL: did not finish" >> "$W/$f.log"; done
for f in "$W"/*.log; do echo "$(basename "$f"): $(grep -ac PASS "$f") passed"; grep -aE 'FAIL|Oops|SIM-BUG|Sanitizer|runtime error' "$f" || true; done
if grep -qaE 'FAIL|Oops|SIM-BUG|Sanitizer|runtime error' "$W"/*.log; then echo "SOME TESTS FAILED"; exit 1; fi
echo "ALL PASS"
