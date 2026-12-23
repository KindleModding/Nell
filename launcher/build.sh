#!/bin/sh
# build.sh - build K1Launcher.jar and k1screen into kindle/, and check both can run on the device.
# Needs javac (tested with JDK 25), python3, arm-linux-gnueabi-gcc and ../extracted (firmware 1.2).
set -eu
HERE="$(cd "$(dirname "$0")" && pwd)"; ROOT="$(dirname "$HERE")"
EB="$ROOT/extracted/fw/opt/amazon/ebook"; OUT="$HERE/out"
CP="$(ls "$EB"/lib/*.jar "$EB"/booklet/Home.jar | tr '\n' ':')"
rm -rf "$OUT"; mkdir -p "$OUT/classes"
javac --release 8 -nowarn -Xlint:-options -Xlint:-unchecked -cp "$CP" -d "$OUT/classes" "$HERE"/src/*.java
python3 -I "$HERE/java14.py" "$OUT/classes" "$EB"          # mark as Java 1.4 and check library calls
# run Java's own checker for old class files over ours; sim/ui.sh has it off for Amazon's sake
javac -d "$OUT" "$HERE/Verify.java"
java -cp "$OUT:$OUT/classes:$CP" Verify $(cd "$OUT/classes" && find . -name '*.class' | sed 's#^\./##;s#\.class$##;s#/#.#g')
printf 'Manifest-Version: 1.0\nMain-Class: org.k1.launcher.Launcher\n' > "$OUT/manifest"
jar cfm "$HERE/kindle/K1Launcher.jar" "$OUT/manifest" -C "$OUT/classes" .

P="$ROOT/toolchain/uclibc-install/usr/arm-linux-uclibc/usr"
cc_arm() { # OUTPUT EXTRA...
  o=$1; shift
  arm-linux-gnueabi-gcc -mabi=apcs-gnu -mcpu=xscale -O2 -Wall -nostdlib -static -fno-builtin \
    -I "$P/include" "$P/lib/crt1.o" "$P/lib/crti.o" "$@" "$HERE/k1screen.c" "$ROOT/lib/k1fb.c" \
    "$ROOT/lib/fault.c" "$ROOT/toolchain/libgcc_compat.c" "$ROOT/toolchain/signbit.c" "$P/lib/libc.a" "$P/lib/crtn.o" \
    "$ROOT/toolchain/gcc-softfloat/libgcc_softfloat_oabi.a" -o "$o"
}
cc_arm "$HERE/kindle/homebrew/k1screen"
cc_arm "$OUT/k1screen.sim" -Wl,--wrap=ioctl "$ROOT/lib/sim/wrap.c"
K="$HERE/kindle/homebrew/k1screen"
if arm-linux-gnueabi-objdump -d "$K" | grep -E '(svc|swi)[[:space:]]+0x0+$'; then echo "FAIL: EABI syscalls" >&2; exit 1; fi
for n in $(arm-linux-gnueabi-objdump -d "$K" | sed -nE 's/.*(svc|swi)[[:space:]]+0x0*90([0-9a-f]{4})$/\2/p' | sort -u); do
  [ $((0x$n)) -le 285 ] || { echo "FAIL: syscall $((0x$n)) is too new" >&2; exit 1; }
done
ls -l "$HERE/kindle/K1Launcher.jar" "$K"
