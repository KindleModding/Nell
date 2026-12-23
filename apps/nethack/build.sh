#!/bin/sh
# Build NetHack for the Kindle 1 into kindle/NetHack/. "build.sh test" also builds what test.sh needs.
set -eu
HERE="$(cd "$(dirname "$0")" && pwd)"; ROOT="$(cd "$HERE/../.." && pwd)"; FB="$ROOT/lib"; OUT="$HERE/out"
P="$ROOT/toolchain/uclibc-install/usr/arm-linux-uclibc/usr"; J=$(nproc)
if [ ! -d "$HERE/src" ]; then           # NetHack itself: the stored release plus our patch
    mkdir -p "$OUT/unpack"
    tar xzf "$HERE/upstream/nethack-367-src.tgz" -C "$OUT/unpack"
    (cd "$OUT/unpack/NetHack-3.6.7" && patch -s -p1 < "$HERE/port/kindle1.patch")
    mv "$OUT/unpack/NetHack-3.6.7" "$HERE/src"
fi
DEFS="-DK1_GRAPHICS -DNOTTYGRAPHICS -DDEFAULT_WINDOW_SYS=\\\"k1\\\" -DNOMAIL -DNOSHELL -DDLB -DHACKDIR=\\\".\\\" \
 -DPORT_HELP=\\\"Kindle\\\" -DCONFIG_ERROR_SECURE=FALSE"
COMMON="-Iinclude -I$FB -I$HERE/port -std=gnu99 -fsigned-char -fno-strict-aliasing -fwrapv -fcommon $DEFS"
PORTFLAGS="-Wall -Wno-missing-braces"
PORTSRC="$HERE/port/wink1.c $HERE/port/k1main.c $HERE/port/smallfont.c $FB/k1fb.c $FB/k1key.c $FB/k1text.c $FB/fonts.c $FB/k1dir.c $FB/fault.c"
SIMWRAP="-Wl,--gc-sections,--wrap=getuid,--wrap=ioctl,--wrap=time,--wrap=rename,--wrap=sleep,--wrap=localtime,--wrap=mktime"

tree() { mkdir -p "$OUT/$1"; for d in src include util dat sys; do rsync -a "$HERE/src/$d" "$OUT/$1/"; done; }
arm() {         # folder, extra flags, extra sources, extra link flags
    tree "$1"
    make -s -C "$OUT/$1" -f "$HERE/port/Makefile" -j"$J" CC=arm-linux-gnueabi-gcc RUN="qemu-arm -cpu pxa255" \
        FLAGS="-mabi=apcs-gnu -mcpu=xscale -O2 -g -fno-builtin -nostdlib -static -I$P/include $COMMON $2" \
        PORTFLAGS="$PORTFLAGS" PORTSRC="$PORTSRC $3" NHLINK="$4" \
        LINK="$P/lib/crt1.o $P/lib/crti.o $ROOT/toolchain/libgcc_compat.c $ROOT/toolchain/signbit.c $P/lib/libc.a $P/lib/crtn.o $ROOT/toolchain/gcc-softfloat/libgcc_softfloat_oabi.a"
}
pc() {          # with memory and arithmetic checks
    tree pc
    make -s -C "$OUT/pc" -f "$HERE/port/Makefile" -j"$J" CC=gcc RUN="env ASAN_OPTIONS=detect_leaks=0" \
        FLAGS="-g -O1 -fsanitize=address,undefined -DPC -DSIM $COMMON" PORTFLAGS="$PORTFLAGS" \
        PORTSRC="$PORTSRC $HERE/port/sim/simwrap.c" LINK= NHLINK="$SIMWRAP,--wrap=open"
}
check() {       # refuse binaries the device can't run
    arm-linux-gnueabi-objdump -d "$1" > "$1.dis"
    if grep -E '(svc|swi)[[:space:]]+0x0+$' "$1.dis"; then echo "FAIL: EABI syscalls" >&2; exit 1; fi
    for n in $(sed -nE 's/.*(svc|swi)[[:space:]]+0x0*90([0-9a-f]{4})$/\2/p' "$1.dis" | sort -u); do
        [ $((0x$n)) -le 285 ] || { echo "FAIL: $1: syscall $((0x$n)) is too new for the device" >&2; exit 1; }
    done
}
T="${1:-}"; [ "$T" = test ] && J=$((J / 3 + 1))     # three builds at once share the processors
arm arm "" "" "-Wl,--gc-sections,--wrap=time,--wrap=rename,--wrap=sleep,--wrap=localtime,--wrap=mktime" & a=$!
if [ "$T" = test ]; then
    arm sim -DSIM "$HERE/port/sim/simwrap.c" "$SIMWRAP" & b=$!
    pc & c=$!
    wait $b; wait $c; echo "built the test programs"
fi
wait $a
check "$OUT/arm/nethack"; check "$OUT/arm/recover"
K="$HERE/kindle/NetHack"; mkdir -p "$K/save"
arm-linux-gnueabi-strip -o "$K/nethack" "$OUT/arm/nethack"
arm-linux-gnueabi-strip -o "$K/recover" "$OUT/arm/recover"
cp "$OUT/arm/nhdat" "$HERE/src/dat/license" "$K/"
ls -l "$K"
