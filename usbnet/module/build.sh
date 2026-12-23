#!/bin/bash
# Build k1ether.ko (module/setup.sh once before). "build.sh test" also builds the simulation modules:
#   simether  k1ether.c talking to the simulated chip        simpdc   Amazon's pdc.c, the same way
#   k1simhc   the chip and the PC's USB port                 hostnet  the PC's network driver (the kernel's usbnet.c)
set -eu
HERE="$(cd "$(dirname "$0")" && pwd)"; U="$(dirname "$HERE")"; TC="$U/out/tc"; P="$U/port"
[ -e "$TC/kernel" ] || { echo "run module/setup.sh first" >&2; exit 1; }
export PATH="$TC/bin:$PATH"; cd "$TC/kernel"; G=drivers/usb/gadget; D=drivers/usb/k1; mkdir -p $D
{ sed '/Function prototypes/,$d' $G/pdc.h; echo '#endif'; } > $D/pdc_types.h      # types and register names only
cp $G/{pdc.h,usb_device_pm.c,usbstring.c,config.c} $D/; cp "$P/k1ether.c" $D/k1ether_main.c
{ echo 'obj-m := k1ether.o'; echo 'k1ether-objs := k1ether_main.o usbstring.o config.o'; } > $D/Makefile
if [ "${1:-}" = test ]; then
    cp "$P"/sim/k1sim.h "$P"/sim/k1simhc.c $D/
    { echo '#define K1_SIM'; cat "$P/k1ether.c"; } > $D/simether_main.c
    sed 's/#include "pdc.h"/#include "k1sim.h"\n#include "pdc.h"/' $G/pdc.c > $D/simpdc.c
    { echo '#define CONFIG_USB_CDCETHER 1'; cat drivers/usb/net/usbnet.c; } > $D/hostnet.c
    { echo 'obj-m += simether.o k1simhc.o simpdc.o hostnet.o'; echo 'simether-objs := simether_main.o usbstring.o config.o'; } >> $D/Makefile
fi
rm -f "${D:?}"/*.o "${D:?}"/*.ko
make ARCH=arm CROSS_COMPILE=arm-linux- HOSTCC='gcc -std=gnu89 -fcommon -w -fgnu89-inline' SUBDIRS=$D modules > "$U/out/module.log" 2>&1 || { tail -20 "$U/out/module.log"; exit 1; }
grep -i 'warning: .*undefined' "$U/out/module.log" || true
cp $D/k1ether.ko "$U/kindle/USB Network/"; mkdir -p "$U/out/ko"; cp $D/*.ko "$U/out/ko/"; ls -l "$U/out/ko"
