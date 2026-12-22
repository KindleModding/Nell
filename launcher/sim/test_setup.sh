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
J="Only in /opt/amazon/ebook/booklet: K1Launcher.jar;"
a() { fresh a
  want check "$(kindle a "$s check" | tail -1)" "All good. Nothing was changed."; want "check changes nothing" "$(delta a)" ""
  want "uninstall when not installed refused" "$(kindle a "$s uninstall" | cut -c1-8)" "STOPPED:"
  want install "$(kindle a "$s install" | tail -1)" "Installed. Reboot to use it."; want "only adds one file" "$(delta a)" "$J"
  want "install again (upgrade)" "$(kindle a "$s install" | tail -1)" "Installed. Reboot to use it."
  want uninstall "$(kindle a "$s uninstall" | tail -1)" "Uninstalled. Reboot to finish."; want "stock again" "$(delta a)" ""; }
b() { fresh b; echo x >> "$W/b/opt/amazon/ebook/booklet/Home.jar"; B=$(delta b)
  want "other firmware refused" "$(kindle b "$s install" | tail -1 | cut -c1-8)" "STOPPED:"; want "and untouched" "$(delta b)" "$B"; }
c() { fresh c; O=$(kindle c "$s try; ls /opt/amazon/ebook/booklet; $s install")
  want "try restarts the interface" "$(echo "$O" | grep -c 'cvm: no process killed')" 1; want "try adds the launcher" "$(echo "$O" | grep -cE '^(K1Launcher|Experimental).jar$')" 2
  want "install during try refused" "$(echo "$O" | tail -1 | cut -c1-8)" "STOPPED:"; want "stock again after reboot" "$(delta c)" ""; }
d() { # the first version (commit 132a597), which replaced Experimental.jar and a menu label
  mkdir -p "$W/us/v1"; for f in setup.sh K1Launcher.jar; do git -C "$L" show 132a597:./kindle/$f > "$W/us/v1/$f"; done
  v1="K1_SRC=/mnt/us/v1 sh /mnt/us/v1/setup.sh install"; fresh d
  want "old version installs" "$(kindle d "$v1" | tail -1)" "Installed. Reboot to use it."
  want "check notices it" "$(kindle d "$s check" | cut -c1-8)" "STOPPED:"
  want "install replaces it" "$(kindle d "$s install" | tail -1)" "Installed. Reboot to use it."; want "Amazon's files are back" "$(delta d)" "$J"
  kindle d "$s uninstall; $v1" > /dev/null
  want "uninstall removes it" "$(kindle d "$s uninstall" | tail -1)" "Uninstalled. Reboot to finish."; want "stock again" "$(delta d)" ""; }
for t in a b c d; do $t > "$W/$t.log" 2>&1 & done; wait
cat "$W"/[abcd].log; ! grep -q '^FAIL' "$W"/[abcd].log && echo "ALL PASS"
