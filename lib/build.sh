#!/bin/sh
# Build the test programs for the Kindle 1 and check that they can run there.
set -eu
HERE="$(cd "$(dirname "$0")" && pwd)"
ROOT="$(dirname "$HERE")"
P="$ROOT/toolchain/uclibc-install/usr/arm-linux-uclibc/usr"
for prog in fbhello fbprobe fbbench fbsmall keytest room; do
OUT="$HERE/$prog"

arm-linux-gnueabi-gcc -mabi=apcs-gnu -mcpu=xscale -O2 -g -Wall -nostdlib -static -fno-builtin \
  -I "$P/include" "$P/lib/crt1.o" "$P/lib/crti.o" \
  "$HERE/$prog.c" "$HERE/k1fb.c" "$HERE/fault.c" "$HERE/k1key.c" \
  "$ROOT/toolchain/libgcc_compat.c" "$ROOT/toolchain/signbit.c" \
  "$P/lib/libc.a" "$P/lib/crtn.o" \
  "$ROOT/toolchain/gcc-softfloat/libgcc_softfloat_oabi.a" -o "$OUT"

if arm-linux-gnueabi-objdump -d "$OUT" | grep -E '(svc|swi)[[:space:]]+0x0+$'; then
  echo "FAIL: EABI syscalls present; this would segfault on the device" >&2; exit 1
fi
# Kernel 2.6.10 has no syscalls above ~285, but uClibc and qemu happily use them.
for n in $(arm-linux-gnueabi-objdump -d "$OUT" | sed -nE 's/.*(svc|swi)[[:space:]]+0x0*90([0-9a-f]{4})$/\2/p' | sort -u); do
  if [ $((0x$n)) -gt 285 ]; then
    echo "FAIL: uses syscall $((0x$n)), which is too new for the device's kernel" >&2; exit 1
  fi
done
echo "built $OUT"
done
