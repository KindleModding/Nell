#!/bin/bash
# ui.sh WORKDIR TAG SCRIPT - run the Kindle interface and play SCRIPT into it (see Drv.java).
# Screenshots go to WORKDIR/run, the log to WORKDIR/run/TAG.log. ROOT=name uses WORKDIR/name
# instead of WORKDIR/root; NOEXEC=1 leaves execserver out. Separate runs can go in parallel.
# Codes: wheel up 33, down 34, click 61451; Symbol 61443, Search 61444, text size 61447;
# others are as in java.awt.event.KeyEvent, with the character after a slash: 49/49 is "1".
W=$(cd "$1" && pwd); T=$2; export W T SCRIPT=$3 NOEXEC
if [ -z "${INSIDE:-}" ]; then
  exec bwrap --dev-bind / / --unshare-pid --unshare-net --tmpfs /mnt --bind "$W/${ROOT:-root}/opt" /opt --bind "$W/mnt" /mnt \
    --bind "$W/varlog" /var/log --tmpfs /tmp --bind "$W" "$W" --ro-bind "$(dirname "$(readlink -f "$0")")/../.." "$(cd "$(dirname "$0")/../.." && pwd)" \
    --proc /proc --die-with-parent --setenv INSIDE 1 timeout ${LIMIT:-50} bash "$(readlink -f "$0")" "$@"
fi
X=$W/xv/usr E=/opt/amazon/ebook; export LD_LIBRARY_PATH=$X/lib/x86_64-linux-gnu DISPLAY=:77 K1_UI=java
mkdir -p /tmp/.X11-unix /tmp/xkb; cp $X/bin/xkbcomp /tmp/xkb/
$X/bin/Xvfb :77 -screen 0 600x800x24 -nolisten tcp >/dev/null 2>&1 &
for i in 1 2 3 4 5 6 7 8 9 10; do [ -e /tmp/.X11-unix/X77 ] && break; sleep 0.3; done
[ -n "$NOEXEC" ] || qemu-arm -cpu pxa255 -L $W/root $W/root/opt/usr/sbin/execserver >/dev/null 2>&1 &
CP=$(ls $E/lib/*.jar $E/booklet/*.jar | tr '\n' ':')/opt/usr/java/lib/libjnisystem.jar
java -XX:+UnlockDiagnosticVMOptions -XX:-BytecodeVerificationRemote -XX:+RelaxAccessControlCheck -Djava.library.path=$W/jl -Xmx256m \
  -Ddrv.out=$W/run -Ddrv.script=$SCRIPT -cp $W/drv:$CP -Ddebug=1 -Dcheck_comm_stack=true -Dallow_demo=false -Dawt_fb_enable=0 \
  -Dextkeyboard=false -Dconfig=$E/config/framework-unix.conf -DENABLE_SEARCH_INDEXING_THREAD=false Drv > $W/run/$T.log 2>&1
[ ! -f /tmp/.framework_update ] || cp /tmp/.framework_update $W/run/$T.update
