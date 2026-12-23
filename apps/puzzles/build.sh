#!/bin/sh
# Build Simon Tatham's Puzzles for the Kindle 1 into kindle/Puzzles/. "build.sh test" also builds what test.sh needs.
set -eu
HERE="$(cd "$(dirname "$0")" && pwd)"; ROOT="$(cd "$HERE/../.." && pwd)"; FB="$ROOT/lib"; OUT="$HERE/out"; SRC="$HERE/src"
P="$ROOT/toolchain/uclibc-install/usr/arm-linux-uclibc/usr"; M="$ROOT/toolchain/uclibc-ng-1.0.60"; J=$(nproc)
mkdir -p "$OUT"
if [ ! -d "$SRC" ]; then                # the puzzles themselves, plus two small fixes
    mkdir -p "$OUT/unpack"
    tar xzf "$HERE"/upstream/puzzles-*.tar.gz -C "$OUT/unpack" --strip-components=1
    (cd "$OUT/unpack" && patch -s -p1 < "$HERE/port/fixes.patch")
    mv "$OUT/unpack" "$SRC"
fi
GAMES=$(sed -n 's/^{ &\([a-z]*\),.*/\1/p' "$HERE/port/games.c")
for g in $GAMES; do echo "GAME($g)"; done > "$OUT/generated-games.h"
CORE="combi divvy draw-poly drawing dsf findloop latin laydomino loopgen malloc matching misc penrose penrose-legacy
      random sort tdq tree234 version hat spectre printing"
LIST=""
for f in $CORE $(echo "$GAMES" | grep -vE '^(loopy|mines)$'); do LIST="$LIST $SRC/$f.c"; done
LIST="$LIST $(ls "$HERE"/port/*.c | grep -v /armlib.c) $FB/k1fb.c $FB/k1key.c $FB/k1text.c $FB/fonts.c $FB/fault.c"
# Our C library has no maths part: take the few functions needed from its source.
MATH="e_acos e_atan2 e_log10 e_log e_pow e_sqrt e_rem_pio2 k_cos k_sin k_tan k_rem_pio2 s_atan s_ceil s_cos s_fabs s_floor
      s_round s_scalbn s_sin s_tan s_copysign s_rint w_acos w_atan2 w_log10 w_pow w_sqrt k_standard s_finite s_isnan s_lib_version"
MFLAGS="-I$M/libm -I$M/include -include $HERE/port/mathconf.h"
FLAGS="-fmacro-prefix-map=$HERE/= -DCOMBINED -DNO_TGMATH_H -I$SRC -I$OUT -I$HERE/port -I$FB -std=gnu99 -fsigned-char -fno-strict-aliasing -fwrapv"

objects() {     # folder, compiler and flags...: every source to folder/NAME.o
    d="$OUT/$1"; shift
    mkdir -p "$d"
    for f in $LIST ${EXTRA:-}; do
        case $f in "$SRC"/*) w=-w;; *) w="-Wall -Wno-unused-parameter";; esac
        echo "$* $FLAGS $w -c $f -o $d/$(basename "$f" .c).o"
    done | xargs -P "$J" -d '\n' -n 1 sh -c
}
arm() {         # folder, extra flags
    cc="arm-linux-gnueabi-gcc -mabi=apcs-gnu -mcpu=xscale -O2 -g -fno-builtin -fno-stack-protector -ffunction-sections -I$P/include $2"
    objects "$1" "$cc"
    d="$OUT/$1"
    for f in $MATH; do echo "$cc -w $MFLAGS -c $M/libm/$f.c -o $d/m_$f.o"; done | xargs -P "$J" -d '\n' -n 1 sh -c
    $cc -w -c "$HERE/port/armlib.c" -o "$d/armlib.o"
    $cc -w -D__udivsi3=slow_udiv -D__umodsi3=slow_umod -D__divsi3=slow_div -D__modsi3=slow_mod -c "$ROOT/toolchain/libgcc_compat.c" -o "$d/compat.o"
    $cc -w -c "$ROOT/toolchain/signbit.c" -o "$d/signbit.o"
    arm-linux-gnueabi-gcc -mabi=apcs-gnu -mcpu=xscale -nostdlib -static -Wl,--gc-sections $3 "$P/lib/crt1.o" "$P/lib/crti.o" "$d"/*.o \
        "$P/lib/libc.a" "$P/lib/crtn.o" "$ROOT/toolchain/gcc-softfloat/libgcc_softfloat_oabi.a" -o "$OUT/puzzles.$1"
}
check() {       # refuse binaries the device can't run
    arm-linux-gnueabi-objdump -d "$1" > "$1.dis"
    if grep -E '(svc|swi)[[:space:]]+0x0+$' "$1.dis"; then echo "FAIL: EABI syscalls" >&2; exit 1; fi
    for n in $(sed -nE 's/.*(svc|swi)[[:space:]]+0x0*90([0-9a-f]{4})$/\2/p' "$1.dis" | sort -u); do
        [ $((0x$n)) -le 285 ] || { echo "FAIL: $1: syscall $((0x$n)) is too new for the device" >&2; exit 1; }
    done
}
arm arm "" ""
check "$OUT/puzzles.arm"
K="$HERE/kindle/Puzzles"; mkdir -p "$K/save"
arm-linux-gnueabi-strip -o "$K/puzzles" "$OUT/puzzles.arm"
cp "$SRC/LICENCE" "$K/license.txt"
if [ "${1:-}" = test ]; then
    EXTRA="$ROOT/apps/nethack/port/sim/simwrap.c"
    arm sim -DSIM -Wl,--wrap=ioctl
    objects pc "gcc -g -O1 -fsanitize=address,undefined -DPC -DSIM"
    gcc -fsanitize=address,undefined -Wl,--wrap=ioctl,--wrap=open "$OUT"/pc/*.o -lm -o "$OUT/puzzles.pc"
    echo "built the test programs"
fi
ls -l "$K"
