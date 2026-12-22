#!/bin/bash
# setup_ui.sh WORKDIR - prepare WORKDIR for running the Kindle 1's own interface on this PC.
# Needs: ../../extracted (firmware 1.2), a JDK, gcc, bwrap, qemu-arm. Downloads (does not
# install) a virtual X server with apt-get, once.
set -eu
W=$1; L="$(cd "$(dirname "$0")" && pwd)"; FW="$L/../../extracted/fw"
mkdir -p "$W"/{root,jl,drv,run,xv/debs,varlog,mnt/dc/default,mnt/mmc,simroot/dev/fb,simroot/dev/misc,simroot/tmp} "$W"/mnt/us/{documents,music,pictures,system,Audible,homebrew}
cp -a "$FW/rootfs/." "$W/root/"; rm -rf "$W/root/opt"; cp -a "$FW/opt" "$W/root/opt"
# stand-ins for the ARM native libraries: every function returns 0, except mixer and LCD
J="$(dirname "$(dirname "$(readlink -f "$(which javac)")")")/include"
for f in "$FW"/opt/usr/java/lib/lib*.so; do
  b=$(basename "$f"); case $b in libmicrowindowsawt.so|libawtjpeg.so) continue;; esac
  { arm-linux-gnueabi-nm -D --defined-only "$f" | grep -oE 'Java_[A-Za-z0-9_]+' || true
    [ $b = libjnimiscutil.so ] && printf 'Java_%s\n' com_lab126_gui_impl_FrameBuffer_updateFB com_amazon_ebook_framework_impl_PowerManager_resetKeyboardModifierState com_amazon_ebook_framework_impl_device_kindle_KindleDeviceImpl_resetKeyboardModifierState || true
  } | sort -u | awk '{printf "long %s(void){return 0;}\n",$1}' | gcc -shared -fPIC -o "$W/jl/$b" -x c -
done
gcc -shared -fPIC -I"$J" -I"$J/linux" -o "$W/jl/libjnialsamixer.so" "$L/mixer.c"
gcc -shared -fPIC -I"$J" -I"$J/linux" -o "$W/jl/libjnilcd.so" "$L/lcd.c"
javac -nowarn -d "$W/drv" "$L/Drv.java" 2>/dev/null
cd "$W/xv/debs"; ls xvfb*.deb >/dev/null 2>&1 || apt-get download xvfb xserver-common libxfont2 libunwind8 libfontenc1 x11-xkb-utils libxkbfile1 >/dev/null 2>&1
for d in *.deb; do dpkg-deb -x "$d" ..; done
perl -pi -e 's{/usr/bin\0}{/tmp/xkb\0}g' ../usr/bin/Xvfb     # where it looks for xkbcomp
echo "ready: $W"
