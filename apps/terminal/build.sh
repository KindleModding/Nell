#!/bin/sh
# Build the terminal for the Kindle 1 into kindle/Terminal/. "build.sh test" also builds what test.sh needs.
set -eu
HERE="$(cd "$(dirname "$0")" && pwd)"; ROOT="$(cd "$HERE/../.." && pwd)"; FB="$ROOT/lib"; OUT="$HERE/out"
P="$ROOT/toolchain/uclibc-install/usr/arm-linux-uclibc/usr"
SRC="$HERE/port/term.c $HERE/port/vt.c $ROOT/apps/nethack/port/smallfont.c $FB/k1fb.c $FB/k1key.c $FB/k1text.c $FB/fonts.c $FB/fault.c"
FLAGS="-I$HERE/port -I$FB -std=gnu99 -fsigned-char -fno-strict-aliasing -fwrapv -Wall"

arm() {         # output, extra...
    o=$1; shift
    arm-linux-gnueabi-gcc -mabi=apcs-gnu -mcpu=xscale -O2 -g -fno-builtin -nostdlib -static \
        -I"$P/include" $FLAGS "$P/lib/crt1.o" "$P/lib/crti.o" "$@" $SRC \
        "$ROOT/toolchain/libgcc_compat.c" "$ROOT/toolchain/signbit.c" "$P/lib/libc.a" "$P/lib/crtn.o" \
        "$ROOT/toolchain/gcc-softfloat/libgcc_softfloat_oabi.a" -o "$o"
}
check() {       # refuse binaries the device can't run
    if arm-linux-gnueabi-objdump -d "$1" | grep -E '(svc|swi)[[:space:]]+0x0+$'; then
        echo "FAIL: EABI syscalls" >&2; exit 1
    fi
    for n in $(arm-linux-gnueabi-objdump -d "$1" | sed -nE 's/.*(svc|swi)[[:space:]]+0x0*90([0-9a-f]{4})$/\2/p' | sort -u); do
        [ $((0x$n)) -le 285 ] || { echo "FAIL: syscall $((0x$n)) is too new for the device" >&2; exit 1; }
    done
}
mkdir -p "$OUT"
arm "$OUT/term.debug"
check "$OUT/term.debug"
arm-linux-gnueabi-strip -o "$HERE/kindle/Terminal/term" "$OUT/term.debug"
ls -l "$HERE/kindle/Terminal/term"
if [ "${1:-}" = test ]; then
    SAN="-g -O1 -fsanitize=address,undefined -fno-sanitize-recover=undefined"
    arm "$OUT/term.sim" -DSIM -Wl,--wrap=ioctl "$HERE/port/sim/simwrap.c" & a=$!
    gcc $SAN -DPC -DSIM $FLAGS -Wl,--wrap=ioctl,--wrap=open "$HERE/port/sim/simwrap.c" $SRC -o "$OUT/term.pc" & b=$!
    gcc $SAN $FLAGS "$HERE/port/sim/vtcheck.c" "$HERE/port/vt.c" -o "$OUT/vtcheck" & c=$!
    wait $a; wait $b; wait $c
    echo "built the test programs"
fi
