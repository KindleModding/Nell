#!/bin/sh
# Build Doom for the Kindle 1 (out/doom), and with "test" as the first argument
# also headless builds for the PC and ARM whose frames can be compared.
set -eu
HERE="$(cd "$(dirname "$0")" && pwd)"
ROOT="$(cd "$HERE/../.." && pwd)"
SRC="$HERE/src/doomgeneric"
FB="$ROOT/lib"
P="$ROOT/toolchain/uclibc-install/usr/arm-linux-uclibc/usr"
mkdir -p "$HERE/out"

LIST="$(sed -n 's/^SRC_DOOM = //p' "$SRC/Makefile" | tr ' ' '\n' | sed 's/\.o$//' | grep -v doomgeneric_xlib)"
DEFS="-DNORMALUNIX -DLINUX -D_DEFAULT_SOURCE -DCMAP256 -DDOOMGENERIC_RESX=320 -DDOOMGENERIC_RESY=200 -DNO_WIPE"
SAFE="-fmacro-prefix-map=$HERE/= -fsigned-char -fno-strict-aliasing -fwrapv -std=gnu99 -w"
ARM="arm-linux-gnueabi-gcc -mabi=apcs-gnu -mcpu=xscale -O2 -g -fno-builtin -nostdlib -I$P/include $SAFE $DEFS -I$SRC"

compile() {     # objdir, compiler...
    dir=$1; shift; mkdir -p "$dir"
    for f in $LIST; do echo "$f"; done |
        xargs -P 8 -I@ "$@" -c "$SRC/@.c" -o "$dir/@.o"
}
link_arm() {    # output, objdir, files...
    out=$1; objs=$2; shift 2
    arm-linux-gnueabi-gcc -mabi=apcs-gnu -mcpu=xscale -O2 -g -fno-builtin -nostdlib -static \
        -fsigned-char -I "$P/include" $DEFS -I "$SRC" -I "$FB" "$P/lib/crt1.o" "$P/lib/crti.o" "$@" \
        "$objs"/*.o "$ROOT/toolchain/libgcc_compat.c" "$ROOT/toolchain/signbit.c" \
        "$P/lib/libc.a" "$P/lib/crtn.o" \
        "$ROOT/toolchain/gcc-softfloat/libgcc_softfloat_oabi.a" -o "$out"
}
check() {       # refuse binaries the device can't run
    if arm-linux-gnueabi-objdump -d "$1" | grep -E '(svc|swi)[[:space:]]+0x0+$'; then
        echo "FAIL: EABI syscalls" >&2; exit 1
    fi
    for n in $(arm-linux-gnueabi-objdump -d "$1" | sed -nE 's/.*(svc|swi)[[:space:]]+0x0*90([0-9a-f]{4})$/\2/p' | sort -u); do
        if [ $((0x$n)) -gt 285 ]; then
            echo "FAIL: syscall $((0x$n)) is too new for the device" >&2; exit 1
        fi
    done
}

compile "$HERE/out/arm" $ARM -DKINDLE1
link_arm "$HERE/out/doom.debug" "$HERE/out/arm" "$HERE/port/doomgeneric_kindle1.c" "$HERE/port/ink.c" "$HERE/port/kernel.c" "$FB/k1fb.c" "$FB/fault.c"
check "$HERE/out/doom.debug"
arm-linux-gnueabi-strip -o "$HERE/out/doom" "$HERE/out/doom.debug"
echo "built $HERE/out/doom"

if [ "${1:-}" = test ]; then
    compile "$HERE/out/arm_test" $ARM -DZONE_PAD
    link_arm "$HERE/out/test_arm" "$HERE/out/arm_test" "$HERE/port/dg_test.c" "$HERE/port/kernel.c"
    compile "$HERE/out/pc" gcc -O1 -g -fsanitize=alignment -fsanitize-undefined-trap-on-error $SAFE $DEFS -DZONE_PAD -I"$SRC"
    gcc -g -fsanitize=alignment -fsanitize-undefined-trap-on-error $DEFS -I "$SRC" "$HERE/port/dg_test.c" "$HERE"/out/pc/*.o -lm -o "$HERE/out/test_pc"
    compile "$HERE/out/pc_preview" gcc -O1 -g $SAFE $DEFS -DKINDLE1 -DZONE_PAD -I"$SRC"
    gcc -g -O1 -Wall $DEFS -I "$SRC" "$HERE/port/dg_preview.c" "$HERE/port/ink.c" "$HERE"/out/pc_preview/*.o -lm -o "$HERE/out/preview_pc"
    echo "built test_arm, test_pc and preview_pc"
fi

if [ "${1:-}" = test ]; then
    link_arm "$HERE/out/doom_sim" "$HERE/out/arm" -Wl,--wrap=ioctl "$HERE/port/sim/simwrap.c" \
        "$HERE/port/doomgeneric_kindle1.c" "$HERE/port/ink.c" "$HERE/port/kernel.c" "$FB/k1fb.c" "$FB/fault.c"
    echo "built doom_sim"
fi
