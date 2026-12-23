#!/bin/bash
# Recreate Amazon's own compiler and kernel tree for firmware 1.2 in ../out (about 700 MB, a few minutes).
# Built this way, Amazon's g_zero.ko and pdc.ko come out byte for byte as shipped, which setup.sh checks.
# gcc has to be a 32-bit program: the 64-bit build orders some instructions differently.
# Needs an Ubuntu 24.04 PC with gcc, make, bison, flex. 32-bit libraries and QEMU are unpacked, not installed.
set -eu
HERE="$(cd "$(dirname "$0")" && pwd)"; ROOT="$(cd "$HERE/../../.." && pwd)"; OUT="$HERE/../out"; mkdir -p "$OUT/dl"; OUT="$(cd "$OUT" && pwd)"
URL=http://kindle.s3.amazonaws.com/Kindle_src_1.2_299870016.tar
SUM=c39050f9c4f27476902148ade47d06bca4bc8caf19ae454c1aa7df3a4c784cad
J=$(nproc); TC="$OUT/tc"; HC='gcc -std=gnu89 -fcommon -w -fgnu89-inline'
[ -f "$OUT/dl/k12.tar" ] || curl -fL -o "$OUT/dl/k12.tar" "$URL"
echo "$SUM  $OUT/dl/k12.tar" | sha256sum -c --quiet
[ ! -e "$TC" ] || { echo "$TC exists: delete it to start again" >&2; exit 1; }
mkdir -p "$TC"/{src,bu,gc,bin,m32,qemu}

debs() {        # folder, packages...
    cd "$TC/$1"; shift
    apt-get download "$@" >/dev/null 2>&1; for d in *.deb; do dpkg-deb -x "$d" root; done
}
(debs m32 libc6-dev-i386 libc6-i386 lib32gcc-13-dev lib32gcc-s1) &
(debs qemu qemu-system-arm qemu-system-common qemu-system-data libfdt1 libpmem1 libnuma1 librdmacm1t64 libibverbs1 \
    libslirp0 liburing2 libaio1t64 libndctl6 libdaxctl1 libnl-3-200 libnl-route-3-200) &
for a in binutils-2.16.1 gcc-3.4.2 linux-2.6.10-lab126; do
    tar xOf "$OUT/dl/k12.tar" --wildcards "*gplresults*" >/dev/null 2>&1 || true
    n=$(tar tf "$OUT/dl/k12.tar" | grep "/$a.tar.bz2$" || true)
    if [ -n "$n" ]; then tar xOf "$OUT/dl/k12.tar" "$n" > "$TC/src/$a.tar.bz2"; fi
done
if [ ! -s "$TC/src/gcc-3.4.2.tar.bz2" ]; then      # the sources are in an archive inside the archive
    mkdir "$TC/src/in"; tar xf "$OUT/dl/k12.tar" -C "$TC/src/in" --no-same-owner
    find "$TC/src/in" -name '*.t*gz' -exec tar xzf {} -C "$TC/src/in" --no-same-owner \;
    for a in binutils-2.16.1 gcc-3.4.2 linux-2.6.10-lab126; do find "$TC/src/in" -name "$a.tar.bz2" -exec cp {} "$TC/src/" \;; done
fi
(cd "$TC/src"; for a in binutils-2.16.1 gcc-3.4.2; do tar xjf $a.tar.bz2 --no-same-owner & done
 mkdir -p linux; tar xjf linux-2.6.10-lab126.tar.bz2 -C linux --no-same-owner; wait)
wait
R="$TC/m32/root"; G="$(dirname "$(find "$R" -name libgcc.a)")"; L="$(dirname "$(find "$R" -name crt1.o)")"; U=/usr/include
cat > "$TC/gcc32" <<X
#!/bin/sh
exec gcc -m32 -static -B$G/ -B$L/ -L$G -L$L -isystem $R$U -isystem $R$U/x86_64-linux-gnu -idirafter $U/x86_64-linux-gnu -idirafter $U -std=gnu89 -fcommon -w -fgnu89-inline -U_FORTIFY_SOURCE -D_FORTIFY_SOURCE=0 "\$@"
X
chmod +x "$TC/gcc32"
HOST="--build=i686-pc-linux-gnu --host=i686-pc-linux-gnu --target=arm-linux --prefix=$TC/inst --disable-nls"
echo "binutils..."; cd "$TC/bu"
{ CC='gcc -std=gnu89 -fcommon -w' CFLAGS=-O1 ../src/binutils-2.16.1/configure $HOST --disable-werror && make -j"$J" MAKEINFO=true && make install MAKEINFO=true; } > log 2>&1
echo "gcc..."; cd "$TC/gc"; export PATH="$TC/inst/bin:$PATH"
CC="$TC/gcc32" CFLAGS=-O1 ../src/gcc-3.4.2/configure $HOST --enable-languages=c --disable-shared --disable-threads --without-headers --with-newlib > log 2>&1
make -j"$J" all-gcc MAKEINFO=true >> log 2>&1 || true     # stops at libgcc, which the kernel doesn't need
[ -x gcc/cc1 ] && [ -x gcc/xgcc ] || { tail log; exit 1; }
for t in ar as ld nm objcopy objdump ranlib readelf size strip; do ln -s "$TC/inst/bin/arm-linux-$t" "$TC/bin/"; done
printf '#!/bin/sh\nexec %s/gc/gcc/xgcc -B%s/gc/gcc/ -B%s/inst/arm-linux/bin/ "$@"\n' "$TC" "$TC" "$TC" > "$TC/bin/arm-linux-gcc"
chmod +x "$TC/bin/arm-linux-gcc"
echo "kernel..."; export PATH="$TC/bin:$PATH"; ln -s "$(dirname "$(find "$TC/src/linux" -maxdepth 2 -name MAINTAINERS)")" "$TC/kernel"
cd "$TC/kernel"; cp "$HERE/kernel.config" .config; mkdir -p include/linux
{ yes '' | make ARCH=arm CROSS_COMPILE=arm-linux- HOSTCC="$HC" oldconfig; make ARCH=arm CROSS_COMPILE=arm-linux- HOSTCC="$HC" prepare scripts
  make ARCH=arm CROSS_COMPILE=arm-linux- HOSTCC="$HC" -j"$J" SUBDIRS=drivers/usb/gadget modules; } > "$TC/kernel.log" 2>&1
S="$ROOT/extracted/fw/opt/lib/modules/2.6.10-lab126/kernel/drivers/usb/gadget"
for m in g_zero pdc; do for s in .text .init.text .exit.text .data .rodata; do
    for i in "drivers/usb/gadget/$m.ko a" "$S/$m.ko b"; do set -- $i; rm -f "${TC:?}/${2:?}.bin"; arm-linux-objcopy -O binary -j $s "$1" "$TC/$2.bin" 2>/dev/null || :> "$TC/$2.bin"; done
    cmp "$TC/a.bin" "$TC/b.bin" || { echo "FAIL: $m.ko $s is not as shipped" >&2; exit 1; }
done; done
echo "ready: g_zero.ko and pdc.ko come out as shipped"
