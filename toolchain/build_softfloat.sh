#!/bin/sh
# Build the OABI soft-float libgcc from gcc-mirror/gcc (releases/gcc-13) sources.
#
# gcc's ARM soft-float routines live in libgcc/config/arm/ieee754-df.S (double)
# and ieee754-sf.S (single), both #include'd by lib1funcs.S.  Each routine is
# selected by an L_arm_* flag and assembled separately (exactly how gcc builds
# them).  Assembling for -mabi=apcs-gnu -mfloat-abi=soft yields objects whose
# e_flags match our OABI uClibc build, so ld links them without the EABI/FP
# metadata errors that a stripped modern libgcc trips.
#
# Output: libgcc_softfloat_oabi.a (17 objects: 9 double + 8 single routines).
set -eu

DIR="$(cd "$(dirname "$0")" && pwd)"
cd "$DIR/gcc-softfloat"

DF="negdf2 addsubdf3 muldf3 muldivdf3 cmpdf2 unorddf2 fixdfsi fixunsdfsi truncdfsf2"
SF="negsf2 addsubsf3 mulsf3 muldivsf3 cmpsf2 unordsf2 fixsfsi fixunssfsi"
FLAGS="$DF $SF"

rm -rf objs && mkdir objs
for f in $FLAGS; do
    arm-linux-gnueabi-gcc -mabi=apcs-gnu -mfloat-abi=soft -mcpu=xscale \
        -DL_arm_"$f" -c lib1funcs.S -o "objs/$f.o"
    echo "  $f.o"
done

arm-linux-gnueabi-ar rcs libgcc_softfloat_oabi.a objs/*.o
echo "built libgcc_softfloat_oabi.a ($(arm-linux-gnueabi-ar t libgcc_softfloat_oabi.a | wc -l) objects)"
