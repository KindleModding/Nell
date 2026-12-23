#!/bin/bash
# test_setup.sh WORKDIR - run kindle/setup.sh, and the update packages with Amazon's updater, inside the Kindle's own root filesystem
# (firmware 1.2, ARM BusyBox through qemu). Needs bwrap and binfmt support for ARM.
set -u
W=$1; L="$(cd "$(dirname "$0")/.." && pwd)"; FW="$L/../extracted/fw"; FAIL=0
mkdir -p "$W/us"; cp -r "$L/kindle/homebrew" "$W/us/"; mkdir -p "$W/us/launcher"; cp "$L"/kindle/{setup.sh,K1Launcher.jar} "$W/us/launcher/"
fresh() { rm -rf "$W/$1"; mkdir "$W/$1"; cp -a "$FW/rootfs/." "$W/$1/"; rm -rf "$W/$1/opt"; cp -a "$FW/opt" "$W/$1/opt"; }
kindle() { # ROOT COMMANDS
  bwrap --bind "$W/$1" / --dev /dev --proc /proc --tmpfs /tmp --dir /mnt/us --bind "$W/${US:-us}" /mnt/us --unshare-user --uid 0 --gid 0 \
    --cap-add CAP_SYS_ADMIN --setenv PATH /bin:/usr/bin:/sbin:/usr/sbin /bin/busybox sh -c "$2" 2>&1 | grep -v ld.so.cache; }
want() { if [ "$2" = "$3" ]; then echo "PASS $1"; else echo "FAIL $1"; echo "  got: $2"; FAIL=1; fi; }
delta() { diff -rq "$FW/opt/amazon/ebook" "$W/$1/opt/amazon/ebook" | sed "s|$W/$1||g; s|$FW||g" | sort | tr '\n' ';'; }
s="sh /mnt/us/launcher/setup.sh"
J="Only in /opt/amazon/ebook/booklet: K1Launcher.jar;"
FIONA='$1$$QX/yqQDz/agb5VpB/24HY.'   # md5 crypt of "fiona"
rootpw() { grep '^root:' "$W/$1/opt/etc/shadow" 2>/dev/null | cut -d: -f2; }
a() { fresh a
  want check "$(kindle a "$s check" | tail -1)" "All good. Nothing was changed."; want "check changes nothing" "$(delta a)" ""
  want "uninstall when not installed refused" "$(kindle a "$s uninstall" | cut -c1-8)" "STOPPED:"
  want install "$(kindle a "$s install" | tail -1)" "Installed. Reboot to use it."; want "only adds one file" "$(delta a)" "$J"
  want "install sets the fiona password" "$(rootpw a)" "$FIONA"
  want "install again (upgrade)" "$(kindle a "$s install" | tail -1)" "Installed. Reboot to use it."
  want "upgrade keeps the fiona password" "$(rootpw a)" "$FIONA"
  want uninstall "$(kindle a "$s uninstall" | tail -1)" "Uninstalled. Reboot to finish."; want "stock again" "$(delta a)" ""
  want "uninstall clears the password" "$(rootpw a)" ""; }
b() { fresh b; echo x >> "$W/b/opt/amazon/ebook/booklet/Home.jar"; B=$(delta b)
  want "other firmware refused" "$(kindle b "$s install" | tail -1 | cut -c1-8)" "STOPPED:"; want "and untouched" "$(delta b)" "$B"; }
c() { fresh c; O=$(kindle c "$s try; ls /opt/amazon/ebook/booklet; $s install")
  want "try restarts the interface" "$(echo "$O" | grep -c 'cvm: no process killed')" 1; want "try adds the launcher" "$(echo "$O" | grep -cE '^(K1Launcher|Experimental).jar$')" 2
  want "install during try refused" "$(echo "$O" | tail -1 | cut -c1-8)" "STOPPED:"; want "stock again after reboot" "$(delta c)" ""; }
d() { # the first version, which replaced Experimental.jar and a menu label
  mkdir -p "$W/us/v1"; for f in setup.sh K1Launcher.jar; do git -C "$L" show "$(git -C "$L" log --reverse --format=%h -- kindle/setup.sh | head -1):./kindle/$f" > "$W/us/v1/$f"; done
  v1="K1_SRC=/mnt/us/v1 sh /mnt/us/v1/setup.sh install"; fresh d
  want "old version installs" "$(kindle d "$v1" | tail -1)" "Installed. Reboot to use it."
  want "check notices it" "$(kindle d "$s check" | cut -c1-8)" "STOPPED:"
  want "install replaces it" "$(kindle d "$s install" | tail -1)" "Installed. Reboot to use it."; want "Amazon's files are back" "$(delta d)" "$J"
  kindle d "$s uninstall; $v1" > /dev/null
  want "uninstall removes it" "$(kindle d "$s uninstall" | tail -1)" "Uninstalled. Reboot to finish."; want "stock again" "$(delta d)" ""; }
# otaup is what "Update Your Kindle" runs. It can't draw here, so its screen errors are dropped.
up="cd /; sh /usr/sbin/otaup /mnt/us/Update_homebrew"; q=">/tmp/o 2>&1; echo \$?"
usb() { US=us_$1; rm -rf "$W/$US"; mkdir "$W/$US"; cp "$L"/kindle/Update_*.bin "$W/$US/"; }
files() { (cd "$W/$US"; find . -type f | sort | tr '\n' ' '); }
e() { fresh e; usb e; mkdir -p "$W/$US/homebrew/Mine"; echo mine > "$W/$US/homebrew/Mine/start.sh"; head -c 3 /dev/zero > "$W/e/opt/amazon/ebook/homebrew-starts"
  want "package installs" "$(kindle e "${up}_install.bin $q")" 0; want "package adds one file to the system" "$(delta e)" "$J"
  want "package sets the fiona password" "$(rootpw e)" "$FIONA"
  want "and these to the drive" "$(files)" "./Update_homebrew_uninstall.bin ./homebrew-install.txt ./homebrew/Mine/start.sh ./homebrew/k1screen ./homebrew/launch.sh "
  want "drive files are right" "$(cmp "$L/kindle/homebrew/launch.sh" "$W/$US/homebrew/launch.sh" 2>&1; cmp "$L/kindle/homebrew/k1screen" "$W/$US/homebrew/k1screen" 2>&1)" ""
  want "the user is told" "$(tail -1 "$W/$US/homebrew-install.txt")" "The homebrew launcher is installed: Home > Menu > Homebrew."
  want "package uninstalls" "$(kindle e "${up}_uninstall.bin $q")" 0; want "stock again" "$(delta e)" ""
  want "uninstall clears the password" "$(rootpw e)" ""
  want "programs are kept" "$(files)" "./homebrew-install.txt ./homebrew/Mine/start.sh ./homebrew/k1screen ./homebrew/launch.sh "; }
f() { fresh f; usb f; echo x >> "$W/f/opt/amazon/ebook/booklet/Home.jar"; B=$(delta f)
  want "package refuses other firmware" "$(kindle f "${up}_install.bin $q")" 1; want "and leaves it untouched" "$(delta f)" "$B"
  want "no homebrew folder made" "$(files)" "./Update_homebrew_uninstall.bin ./homebrew-install.txt "; want "the user is told why" "$(grep -c STOPPED "$W/$US/homebrew-install.txt")" 1; }
g() { fresh g; usb g; printf X | dd of="$W/$US/Update_homebrew_install.bin" bs=1 seek=20000 conv=notrunc 2>/dev/null
  want "damaged package refused" "$(kindle g "${up}_install.bin $q")" 1; want "and nothing changed" "$(delta g)" ""; }
for t in a b c d e f g; do $t > "$W/$t.log" 2>&1 & done; wait
cat "$W"/[a-g].log; ! grep -q '^FAIL' "$W"/[a-g].log && echo "ALL PASS"
