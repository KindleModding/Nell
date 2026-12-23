#!/bin/sh
# Build the ssh server and the on-screen program into "kindle/USB Network/". The kernel module needs
# Amazon's compiler and kernel source: see module/build.sh.
set -eu
HERE="$(cd "$(dirname "$0")" && pwd)"; ROOT="$(cd "$HERE/../.." && pwd)"; FB="$ROOT/lib"; OUT="$HERE/out"; K="$HERE/kindle/USB Network"
P="$ROOT/toolchain/uclibc-install/usr/arm-linux-uclibc/usr"; DB="$OUT/dropbear"; J=$(nproc)
mkdir -p "$OUT/khdr"
for d in linux asm asm-generic; do ln -sfn /usr/arm-linux-gnueabi/include/$d "$OUT/khdr/$d"; done
# A compiler command that Dropbear's configure can use. Our oldcalls.o comes before the C library and wins.
cat > "$OUT/cc" <<X
#!/bin/bash
F=(-DHAVE_OPENPTY=1 -mabi=apcs-gnu -mcpu=xscale -fno-stack-protector -U_FORTIFY_SOURCE -fno-pie -no-pie -nostdinc
   -isystem "$P/include" -isystem "$OUT/khdr" -isystem "$(arm-linux-gnueabi-gcc -print-file-name=include)")
for a; do case \$a in -c|-E|-S|-M|-MM) exec arm-linux-gnueabi-gcc "\${F[@]}" "\$@";; esac; done
exec arm-linux-gnueabi-gcc "\${F[@]}" -nostdlib -static -Wl,-z,muldefs "$P/lib/crt1.o" "$P/lib/crti.o" "\$@" \\
    "$OUT/oldcalls.o" "$OUT/compat.o" "$OUT/signbit.o" "$P/lib/libc.a" "$P/lib/crtn.o" \\
    "$ROOT/toolchain/gcc-softfloat/libgcc_softfloat_oabi.a"
X
chmod +x "$OUT/cc"; CC="$OUT/cc"
"$CC" -O2 -Wall -c "$HERE/port/oldcalls.c" -o "$OUT/oldcalls.o"
"$CC" -O2 -w -c "$ROOT/toolchain/libgcc_compat.c" -o "$OUT/compat.o"
"$CC" -O2 -w -c "$ROOT/toolchain/signbit.c" -o "$OUT/signbit.o"
check() {       # refuse binaries the device can't run
    if arm-linux-gnueabi-objdump -d "$1" | grep -E '(svc|swi)[[:space:]]+0x0+$'; then echo "FAIL: EABI syscalls in $1" >&2; exit 1; fi
    for n in $(arm-linux-gnueabi-objdump -d "$1" | sed -nE 's/.*(svc|swi)[[:space:]]+0x0*90([0-9a-f]{4})$/\2/p' | sort -u); do
        [ $((0x$n)) -le 280 ] || { echo "FAIL: syscall $((0x$n)) in $1 is too new for the device" >&2; exit 1; }
    done
}
if [ ! -f "$DB/Makefile" ]; then
    (cd "$HERE/upstream" && sha256sum -c --quiet SHA256SUMS)
    rm -rf "${DB:?}"; mkdir -p "$DB"
    tar xjf "$HERE"/upstream/dropbear-*.tar.bz2 -C "$DB" --strip-components=1
    cp "$HERE/port/localoptions.h" "$DB/"
    (cd "$DB" && ./configure --host=arm-linux CC="$CC" AR=arm-linux-gnueabi-ar RANLIB=arm-linux-gnueabi-ranlib \
        STRIP=arm-linux-gnueabi-strip --disable-zlib --disable-lastlog --disable-utmp --disable-utmpx --disable-wtmp \
        --disable-wtmpx --disable-harden --enable-bundled-libtom CFLAGS=-O2 > "$OUT/configure.log" 2>&1)
fi
cmp -s "$HERE/port/localoptions.h" "$DB/localoptions.h" || { cp "$HERE/port/localoptions.h" "$DB/"; make -s -C "$DB" clean; }
rm -f "${DB:?}/dropbearmulti"
make -C "$DB" -j"$J" PROGRAMS="dropbear dropbearkey scp" MULTI=1 > "$OUT/make.log" 2>&1 || { tail "$OUT/make.log"; exit 1; }
check "$DB/dropbearmulti"
arm-linux-gnueabi-strip -o "$K/dropbear" "$DB/dropbearmulti"
FLAGS="-I$FB -std=gnu99 -fsigned-char -fno-strict-aliasing -fwrapv -Wall"
UI="$HERE/port/usbnet.c $FB/k1fb.c $FB/k1key.c $FB/k1text.c $FB/fonts.c $FB/fault.c"
"$CC" -O2 -g -fno-builtin $FLAGS $UI -o "$OUT/usbnet.debug"
check "$OUT/usbnet.debug"
arm-linux-gnueabi-strip -o "$K/usbnet" "$OUT/usbnet.debug"
if [ "${1:-}" = test ]; then
    "$CC" -O2 -w "$HERE/port/sim/pump.c" -o "$OUT/pump"
    gcc -g -O1 -fsanitize=address,undefined $FLAGS -DDHCP_ONLY -Dmain=usbnet_main "$HERE/port/usbnet.c" "$HERE/port/sim/dhcpcheck.c" -o "$OUT/dhcpcheck"
fi
ls -l "$K"
