#!/bin/sh
# Build the Kindle 1 ("Fiona") OABI toolchain end-to-end:
#   - static, OABI, soft-float uClibc (modern arm-linux-gnueabi gcc, no gcc rebuild)
#   - OABI soft-float libgcc (from gcc-mirror/gcc releases/gcc-13 sources)
#   - integer division helpers (toolchain/libgcc_compat.c)
# Produces device-ready test binaries toolchain/test/tc_test (integer) and toolchain/test/tc_float (float).
#
# Prereq: sudo apt install gcc-arm-linux-gnueabi
set -eu

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
UCLIBC="$ROOT/toolchain/uclibc-ng-1.0.60"
PREFIX="$ROOT/toolchain/uclibc-install"
J="${J:-$(nproc)}"

echo "== 1/4: patch uClibc-ng for OABI (idempotent) =="
python3 "$ROOT/toolchain/patch_uclibc_oabi.py"

echo "== 2/4: build OABI soft-float libgcc =="
"$ROOT/toolchain/build_softfloat.sh"

echo "== 3/4: configure + build uClibc (OABI, soft-float, floats on) =="
cd "$UCLIBC"
if ! grep -q 'CONFIG_ARM_EABI' .config 2>/dev/null; then
    make ARCH=arm defconfig
fi
python3 - <<'PY'
import re
p = ".config"
s = open(p).read()
def set_(name, val):  # val: None -> "not set", else "=y" / a string
    pat = re.compile(rf"^(# )?{name}=.*$", re.M)
    new = f"# {name} is not set" if val is None else f"{name}={val}"
    return pat.sub(new, s) if pat.search(s) else s + "\n" + new + "\n"
s = set_("CONFIG_ARM_EABI", None)          # OABI
s = set_("UCLIBC_HAS_FPU", None)           # soft-float
s = set_("UCLIBC_HAS_FLOATS", "y")         # full float support
s = set_("ARCH_BIG_ENDIAN", None)          # little-endian
s = set_("ARCH_LITTLE_ENDIAN", "y")
s = set_("KERNEL_HEADERS", '"/usr/arm-linux-gnueabi/include"')
open(p, "w").write(s)
PY
yes "" | make ARCH=arm CROSS_COMPILE=arm-linux-gnueabi- oldconfig >/dev/null 2>&1 || true
make ARCH=arm CROSS_COMPILE=arm-linux-gnueabi- UCLIBC_EXTRA_CFLAGS="-Os" -j"$J"
make ARCH=arm CROSS_COMPILE=arm-linux-gnueabi- UCLIBC_EXTRA_CFLAGS="-Os" \
     install_dev PREFIX="$PREFIX"

echo "== 4/4: build test binaries =="
P="$PREFIX/usr/arm-linux-uclibc/usr"
COMMON="-mabi=apcs-gnu -mcpu=xscale -Os -nostdlib -static -fno-builtin -I $P/include"
CRT="$P/lib/crt1.o $P/lib/crti.o"
LIBS="$P/lib/libc.a $P/lib/crtn.o"
DIV="$ROOT/toolchain/libgcc_compat.c"
FP="$ROOT/toolchain/gcc-softfloat/libgcc_softfloat_oabi.a"
SIGN="$ROOT/toolchain/signbit.c"

arm-linux-gnueabi-gcc $COMMON $CRT "$ROOT/toolchain/test/tc_test.c"  $DIV $SIGN $LIBS $FP \
  -o "$ROOT/toolchain/test/tc_test"
arm-linux-gnueabi-gcc $COMMON $CRT "$ROOT/toolchain/test/tc_float.c" $DIV $SIGN $LIBS $FP \
  -o "$ROOT/toolchain/test/tc_float"

echo
echo "Done.  toolchain/test/tc_test (integer) + toolchain/test/tc_float (float)."
echo "Verify ABI:  arm-linux-gnueabi-objdump -d toolchain/test/tc_float | grep svc   # all 0x009000xx, no 0x0"
