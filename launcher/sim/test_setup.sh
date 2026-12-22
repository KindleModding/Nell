#!/bin/bash
# test_setup.sh WORKDIR - run kindle/setup.sh inside the Kindle's own root filesystem
# (firmware 1.2, ARM BusyBox through qemu). Needs bwrap and binfmt support for ARM.
set -u
W=$1; L="$(cd "$(dirname "$0")/.." && pwd)"; FW="$L/../extracted/fw"; FAIL=0
mkdir -p "$W/us"; cp -r "$L/kindle/homebrew" "$W/us/"; mkdir -p "$W/us/launcher"; cp "$L"/kindle/{setup.sh,K1Launcher.jar} "$W/us/launcher/"
fresh() { rm -rf "$W/$1"; mkdir "$W/$1"; cp -a "$FW/rootfs/." "$W/$1/"; rm -rf "$W/$1/opt"; cp -a "$FW/opt" "$W/$1/opt"; }
kindle() { # ROOT COMMANDS
  bwrap --bind "$W/$1" / --dev /dev --proc /proc --tmpfs /tmp --dir /mnt/us --bind "$W/us" /mnt/us --unshare-user --uid 0 --gid 0 \
    --cap-add CAP_SYS_ADMIN --setenv PATH /bin:/usr/bin:/sbin:/usr/sbin /bin/busybox sh -c "$2" 2>&1 | grep -v ld.so.cache; }
want() { if [ "$2" = "$3" ]; then echo "PASS $1"; else echo "FAIL $1"; echo "  got: $2"; FAIL=1; fi; }
delta() { diff -rq "$FW/opt/amazon/ebook" "$W/$1/opt/amazon/ebook" | sed "s|$W/$1||g; s|$FW||g" | sort | tr '\n' ';'; }
s="sh /mnt/us/launcher/setup.sh"
a() { fresh a
  want check "$(kindle a "$s check" | tail -1)" "All good. Nothing was changed."; want "check changes nothing" "$(delta a)" ""
  want install "$(kindle a "$s install" | tail -1)" "Installed. Reboot to use it."; delta a
  want "label" "$(grep -c '^gui.app.menu.label.amazon_experimental.en = Homebrew$' "$W"/a/opt/amazon/ebook/prefs/com.amazon.ebook.booklet.home/*default)" 1
  want "install twice refused" "$(kindle a "$s install" | tail -1 | cut -c1-8)" "STOPPED:"
  want uninstall "$(kindle a "$s uninstall" | tail -1)" "Uninstalled. Reboot to finish."
  want "stock again except backup" "$(delta a)" "Only in /opt/amazon/ebook: homebrew-backup;"
  want reinstall "$(kindle a "$s install" | tail -1)" "Installed. Reboot to use it."; }
b() { fresh b; echo x >> "$W/b/opt/amazon/ebook/booklet/Home.jar"; B=$(delta b)
  want "other firmware refused" "$(kindle b "$s install" | tail -1 | cut -c1-8)" "STOPPED:"; want "and untouched" "$(delta b)" "$B"
  want "uninstall without backup refused" "$(kindle b "$s uninstall" | cut -c1-8)" "STOPPED:"; }
c() { fresh c; O=$(kindle c "$s try; ls /opt/amazon/ebook/booklet; grep l.en /dev/null; sed -n 's/^gui.app.menu.label.amazon_experimental.en = //p' /opt/amazon/ebook/prefs/com.amazon.ebook.booklet.home/*default")
  want "try restarts the interface" "$(echo "$O" | grep -c 'cvm: no process killed')" 1; want "try shows the launcher" "$(echo "$O" | grep -c '^K1Launcher.jar$')$(echo "$O" | grep -c '^Experimental.jar$')$(echo "$O" | tail -1)" "10Homebrew"
  want "stock again after reboot" "$(delta c)" ""; echo "$O" | grep -iE 'mount|fail|STOPPED'; }
for t in a b c; do $t > "$W/$t.log" 2>&1 & done; wait
cat "$W"/[abc].log; ! grep -q '^FAIL' "$W"/[abc].log && echo "ALL PASS"
