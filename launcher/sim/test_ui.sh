#!/bin/bash
# test_ui.sh WORKDIR - open the launcher from the Kindle's own Home menu and start programs from it.
# Everything but the Java VM, drivers and screen is Amazon's real code. About 30 s after setup.
set -u
W=$1; L="$(cd "$(dirname "$0")/.." && pwd)"; mkdir -p "$W"; W=$(cd "$W" && pwd)
[ -d "$W/drv" ] || bash "$L/sim/setup_ui.sh" "$W" || exit 1
javac -nowarn -d "$W/drv" "$L/sim/Drv.java" 2>/dev/null
rm -rf "$W/mnt/us/homebrew" "$W"/run/*; H=$W/mnt/us/homebrew; mkdir -p "$H"/{Broken,Good,"Two Words",empty,"bad;name"}; cp "$L/kindle/homebrew/launch.sh" "$H/"
printf '#!/bin/sh\nqemu-arm -cpu pxa255 -L %s %s "$@" >> %s/run/k1screen.log 2>&1\n' "$W/simroot" "$L/out/k1screen.sim" "$W" > "$H/k1screen"; chmod +x "$H/k1screen"
head -c 120000 /dev/zero > "$W/simroot/dev/fb/0"; : > "$W/simroot/dev/misc/keyboard"
echo 'echo "good $(pwd) $(for p in $(pidof java); do sed -n "s/^State:.//p" /proc/$p/status; done)" >> /mnt/us/homebrew/ran; sleep 1' | tee "$H/Good/start.sh" > "$H/Two Words/start.sh"
echo 'echo broken >> /mnt/us/homebrew/ran; exit 3' > "$H/Broken/start.sh"; echo 'echo injected >> /mnt/us/homebrew/ran' > "$H/bad;name/start.sh"
EB=opt/amazon/ebook; rm -rf "$W/root/opt"; cp -a "$L/../extracted/fw/opt" "$W/root/opt"
mkdir -p "$W/root/opt/usr/etc"; cp "$L"/../extracted/fw/rootfs/usr/etc/*version.txt "$W/root/opt/usr/etc/"; cp "$L/kindle/Update_homebrew_install.bin" "$W/mnt/us/"
cp "$L/kindle/K1Launcher.jar" "$W/root/$EB/booklet/"
rm -rf "$W/bad"; mkdir "$W/bad"; cp -a "$W/root/opt" "$W/bad/"; echo junk > "$W/bad/$EB/booklet/K1Launcher.jar"
rm -rf "$W/first"; mkdir "$W/first"; cp -a "$W/root/opt" "$W/first/"; mv "$W/first/$EB/booklet/K1Launcher.jar" "$W/first/$EB/booklet/A.jar"    # loads before Home
rm -rf "$W/off"; mkdir "$W/off"; cp -a "$W/root/opt" "$W/off/"; printf ... > "$W/off/$EB/homebrew-starts"      # 3 startups failed
OPEN=61451,w400,34,34,34,34,34,34,61451,w900
bash "$L/sim/ui.sh" "$W" wheel "61451,w400,menu.png,34,34,34,34,34,34,61451,w900,list.png,34,34,61451,w1000,starting.png,w8000,back.png,34,61451,w900,after.png" &
(sleep 1; NOEXEC=1 bash "$L/sim/ui.sh" "$W" noexec "$OPEN,49/49,w1500,noexec.png") &
(sleep 1; ROOT=bad bash "$L/sim/ui.sh" "$W" bad "61451,w400,bad.png") &
(sleep 1; ROOT=off bash "$L/sim/ui.sh" "$W" off "61451,w400,off.png,34,34,34,34,34,61451,w900") & wait
bash "$L/sim/ui.sh" "$W" key "$OPEN,49/49,w7000,error.png,49/49,w100" &
(sleep 1; bash "$L/sim/ui.sh" "$W" stock "61451,w400,34,34,34,34,34,61451,w900,experimental.png") &
(sleep 1; bash "$L/sim/ui.sh" "$W" exit "$OPEN,34,34,34,61451,w900,popup.png,34,61451,w1500,exit.png") &
(sleep 1; bash "$L/sim/ui.sh" "$W" update "k1,61451,w400,34,34,34,61451,w1200,34,34,34,34,34,34,34,34,61451,w900,settings.png,34,34,34,w200,61451,w900,34,w200,61451,w3000") &
(sleep 1; ROOT=first bash "$L/sim/ui.sh" "$W" first "$OPEN,first.png") & wait
F=0; LOGGED=$(cat "$H/launcher.log"); ok() { if eval "$2"; then echo "PASS $1"; else echo "FAIL $1"; F=1; fi; }; cd "$W/run"
ok "launcher opens from the Home menu" "grep -q 'Switched to Booklet: Homebrew' wheel.log"
ok "Experimental still opens" "grep -q 'Switched to Booklet: Experiments' stock.log && ! grep -q 'Booklet: Homebrew' stock.log"
ok "works when loaded before Home" "grep -q 'Switched to Booklet: Homebrew' first.log"
ok "no errors from the launcher" "! grep -hE 'k1\.launcher|HomeMenu|NoSuchMessage|no menu entry' wheel.log key.log stock.log first.log"
ok "wheel reaches the Menu button, and Home from there" "[ \"\$(grep -o 'Booklet: .*' exit.log | tr '\n' ' ')\" = 'Booklet: Home Booklet: Homebrew Booklet: Home ' ]"
ok "wheel stays on the last program afterwards" "python3 -c \"import sys;from PIL import Image as I;a,b=[I.open(f).crop((300,580,580,760)).tobytes() for f in ('after.png','popup.png')];sys.exit(a!=b)\""
ok "startup log is written" '[ "$LOGGED" = "menu entry added" ]'
ok "wheel starts a program while the interface is stopped" "grep -q '^good /mnt/us/homebrew/Two Words T (stopped)' $H/ran"
ok "number key starts a program that fails" "grep -q '^broken' $H/ran"
ok "nothing else ran" "[ \$(sort -u $H/ran | wc -l) = 2 ] && ! grep -q injected $H/ran"
ok "list is redrawn identically afterwards" "cmp -s <(tail -c +1 list.png) back.png || python3 -c \"import sys;from PIL import Image as I;a,b=[I.open(f).crop((0,0,580,760)).tobytes() for f in ('list.png','back.png')];sys.exit(a!=b)\""
ok "failures are shown" "! cmp -s list.png error.png && ! cmp -s error.png noexec.png"
ok "turns itself off after 3 failed startups" "grep -q 'turned off' off.log && ! grep -q 'menu entry added' off.log && grep -q 'Booklet: Experiments' off.log"
ok "a good startup resets the count" "[ ! -e $W/root/$EB/homebrew-starts ] && [ ! -e $W/first/$EB/homebrew-starts ]"
ok "Settings accepts the update package" "[ \"\$(cat update.update)\" = /mnt/us/Update_homebrew_install.bin ]"
ok "a corrupt launcher does not stop the interface" "grep -q 'failed to load: K1Launcher.jar' bad.log && grep -q 'Switched to Booklet: Home' bad.log"
echo "screenshots: $W/run"; [ $F = 0 ] && echo "ALL PASS"; exit $F
