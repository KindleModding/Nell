#!/bin/sh
# Build Frotz for the Kindle 1 into kindle/Frotz/. "build.sh test" also builds what test.sh needs.
set -eu
HERE="$(cd "$(dirname "$0")" && pwd)"; ROOT="$(cd "$HERE/../.." && pwd)"; FB="$ROOT/lib"; OUT="$HERE/out"
P="$ROOT/toolchain/uclibc-install/usr/arm-linux-uclibc/usr"
if [ ! -d "$HERE/src" ]; then           # Frotz itself: the stored release plus our patch
    mkdir -p "$OUT/unpack"
    tar xzf "$HERE/upstream/frotz-2.55.tar.gz" -C "$OUT/unpack"
    (cd "$OUT/unpack/frotz" && patch -s -p1 < "$HERE/port/kindle1.patch")
    mv "$OUT/unpack/frotz/src" "$HERE/src"
fi
CORE="$(ls "$HERE"/src/common/*.c)"
PORT="$HERE/port/kindle.c $FB/k1fb.c $FB/k1key.c $FB/k1text.c $FB/fonts.c $FB/k1dir.c $FB/fault.c"
FLAGS="-I$HERE/port -I$HERE/src/common -I$FB -std=gnu99 -fsigned-char -fno-strict-aliasing -fwrapv -Wall -Wno-unused-function -Wno-char-subscripts"

arm() {         # output, extra...
    o=$1; shift
    arm-linux-gnueabi-gcc -mabi=apcs-gnu -mcpu=xscale -O2 -g -fno-builtin -nostdlib -static \
        -I"$P/include" $FLAGS "$P/lib/crt1.o" "$P/lib/crti.o" "$@" $CORE $PORT \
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
arm "$OUT/frotz.debug"
check "$OUT/frotz.debug"
arm-linux-gnueabi-strip -o "$HERE/kindle/Frotz/frotz" "$OUT/frotz.debug"
ls -l "$HERE/kindle/Frotz/frotz"
if [ "${1:-}" = test ]; then
    arm "$OUT/frotz.sim" -DSIM -Wl,--wrap=ioctl "$HERE/port/sim/simwrap.c" & a=$!
    gcc -g -O1 -fsanitize=address,undefined -fno-sanitize-recover=undefined -DPC -DSIM $FLAGS \
        -Wl,--wrap=ioctl,--wrap=open "$HERE/port/sim/simwrap.c" $CORE $PORT -o "$OUT/frotz.pc" & b=$!
    # Frotz's own plain-terminal version, to compare game text with
    gcc -O1 -w $FLAGS $CORE "$HERE"/src/dumb/*.c -o "$OUT/dfrotz" & c=$!
    wait $a; wait $b; wait $c
    echo "built the test programs"
fi
