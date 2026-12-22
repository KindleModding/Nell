# Compiling for the Kindle 1 ("Fiona")

How to build and run native ARM binaries on the first-generation Kindle
(Intel/Marvell PXA255, Linux 2.6.10-lab126).

## TL;DR

The K1 is **ARMv5TE, OABI, soft-float, uClibc 0.9.27**. Modern toolchains are EABI and produce
binaries that segfault. The working approach today is `-nostdlib` raw OABI syscalls:

```c
static const char m[] = "Hello, world!\n";
void _start(void){
    register long r0 asm("r0") = 1, r1 asm("r1") = (long)m, r2 asm("r2") = sizeof(m)-1;
    asm volatile("swi 0x900004" : "+r"(r0) : "r"(r1), "r"(r2) : "memory", "cc");  /* write(1,m,len) */
    register long e0 asm("r0") = 0;
    asm volatile("swi 0x900001" :: "r"(e0) : "memory", "cc");                       /* exit(0) */
    __builtin_unreachable();
}
```

```sh
arm-linux-gnueabi-gcc -nostdlib -static -fno-builtin -Os -o helloworld helloworld.c
```

For real programs that link a libc (printf, malloc, file I/O, …), see
[“What about real apps”](#what-about-real-apps-linking-a-libc) below — that path is **working**.

## Platform facts

| | |
|---|---|
| CPU | Intel/Marvell XScale **PXA255**, ARMv5TE, 400 MHz |
| Kernel | Linux 2.6.10-lab126 |
| ABI | **OABI** (old ABI), **soft-float** (no VFP) |
| libc | **uClibc 0.9.27** (not glibc) |

## Why modern toolchains fail

- **EABI vs OABI.** Modern `arm-linux-gnueabi-gcc` emits the *EABI* convention: `svc 0` with
  the syscall number in `r7`. The K1's kernel only understands *OABI*: the syscall number is
  encoded in the instruction itself as `swi 0x900000 + N`. An EABI binary on this kernel gets
  a bogus syscall and segfaults.
- **glibc kernel requirement.** Modern glibc is built for Linux ≥ 3.2 and refuses to run on
  2.6.10 even if the ABI were right.
- **uClibc, not glibc.** The device's libc is uClibc 0.9.27, so a dynamically-linked glibc
  binary can't resolve anyway. Static sidesteps the libc, but not the ABI problem.

## The OABI syscall convention

| | OABI (this device) | EABI (modern) |
|---|---|---|
| Call | `swi 0x900000 + N` | `svc 0` |
| Syscall number | in the instruction immediate | in `r7` |
| Args | `r0`–`r6` | `r0`–`r6` |
| Return | `r0` | `r0` |

Syscall numbers are the standard ARM Linux numbers — identical for OABI and EABI. Common ones:

| N | syscall | N | syscall |
|---|---|---|---|
| 1 | exit | 122 | uname |
| 3 | read | 162 | nanosleep |
| 4 | write | 192 | mmap2 |
| 5 | open | 195 | stat64 |
| 6 | close | 196 | lstat64 |
| 11 | execve | 197 | fstat64 |
| 20 | getpid | 217 | getdents64 |
| 37 | kill | 221 | fcntl64 |
| 45 | brk | | |
| 54 | ioctl | | |
| 90 | mmap | | |
| 91 | munmap | | |

## Toolchain setup

```sh
sudo apt install gcc-arm-linux-gnueabi   # ARMv5 EABI compiler — fine for -nostdlib raw code
```

Even though it's an EABI compiler, that doesn't matter for `-nostdlib` code: we only use its
codegen + assembler, and hand-write the OABI syscalls in inline asm. The compiler's ABI only
becomes relevant if you link a libc.

## Build

```sh
arm-linux-gnueabi-gcc -nostdlib -static -fno-builtin -Os -o helloworld helloworld.c
```

- `-nostdlib` omits libc and crt0 (we supply `_start`).
- `-fno-builtin` stops gcc turning array initializers into `memcpy` calls.

## Verify

```sh
file helloworld                     # "ELF 32-bit LSB, ARM, statically linked"
arm-linux-gnueabi-objdump -d helloworld | grep -E 'swi|svc'
                                    # MUST show swi/svc 0x009000xx (OABI), NOT 0x0 (EABI)
qemu-arm ./helloworld               # functional smoke test
```

⚠️ `qemu-arm` handles **both** ABIs, so it's a functional check only — it will *not* catch an
ABI mistake. The `objdump` check (look for `0x009000xx`) and the on-device run are the real ABI
validation. This is exactly what happened on first attempt: an EABI `rawhello` passed `qemu-arm`
but segfaulted on hardware.

## Transfer & run

1. Plug the Kindle into USB; `/mnt/us` mounts as a drive on your computer. Copy the binary on.
2. **`cd /` before ejecting** — a shell parked in `/mnt/us` keeps it busy, the unmount fails
   ("Device or resource busy"), and the drive won't come back in Windows until you `cd /` and
   replug.
3. `cd /mnt/us && ./helloworld`

## What about real apps (linking a libc)?

### Working (2026-12-21): static OABI uClibc via modern gcc + 3 patches

We build a **static, OABI, soft-float uClibc** with the modern `arm-linux-gnueabi-gcc 13` — no
gcc rebuild, no era-matched toolchain. The earlier "dead end" turned out to be **three**
small regressions where uClibc-ng dropped the OABI support that uClibc 0.9.33.2 still had.
All three are fixed in `/home/sparky/k1/patch_uclibc_oabi.py`:

1. **`bits/syscalls.h`** — restore the OABI branch of the inline syscall macro (`swi %1` with
   the number as an instruction immediate), which had been reduced to EABI-only (`swi 0` + r7).
2. **`Makefile.arch`** — a stray `)` in `CSRC-$(if $(IS_EABI),,y))` silently dropped
   `syscall.c` (the OABI non-constant-syscall thunk) from the build.
3. **`Rules.mak`** — add `-mabi=apcs-gnu` to `CPU_CFLAGS` for OABI, so the auto-generated
   `bits/sysnum.h` bakes in the OABI syscall base. (The kernel headers still do the right thing
   — `__NR_write = 0x900000 + 4` — when `__ARM_EABI__` is undefined; the flag was just never
   passed to the header-generation step.)

Build (float included; see the float section below for the libgcc step):

```sh
cd /home/sparky/k1/uclibc-ng-1.0.60          # uClibc-ng 1.0.60 (github.com/wbx-github/uclibc-ng)
python3 /home/sparky/k1/patch_uclibc_oabi.py # apply the 3 OABI fixes (idempotent)
make ARCH=arm defconfig
# .config: CONFIG_ARM_EABI unset (OABI), UCLIBC_HAS_FPU unset (soft-float),
#          UCLIBC_HAS_FLOATS=y, little-endian,
#          KERNEL_HEADERS=/usr/arm-linux-gnueabi/include
make ARCH=arm CROSS_COMPILE=arm-linux-gnueabi- UCLIBC_EXTRA_CFLAGS="-Os" -j24
make ARCH=arm CROSS_COMPILE=arm-linux-gnueabi- UCLIBC_EXTRA_CFLAGS="-Os" \
     install_dev PREFIX=/home/sparky/k1/uclibc-install
```

Link a static program. Integer division comes from `bin/libgcc_compat.c` (the modern libgcc's
division helpers are EABI and can't be linked), not from libgcc:

```sh
PREFIX=/home/sparky/k1/uclibc-install/usr/arm-linux-uclibc/usr
arm-linux-gnueabi-gcc -mabi=apcs-gnu -mcpu=xscale -Os -nostdlib -static -fno-builtin \
  -I $PREFIX/include \
  $PREFIX/lib/crt1.o $PREFIX/lib/crti.o \
  app.c /home/sparky/k1/bin/libgcc_compat.c \
  $PREFIX/lib/libc.a $PREFIX/lib/crtn.o \
  -o app
```

Verify the ABI (every syscall must be `svc 0x009000xx`; a bare `svc 0x0` = EABI = segfault):

```sh
arm-linux-gnueabi-objdump -d app | grep -E 'svc|swi'   # all 0x009000xx
qemu-arm ./app                                          # functional smoke test only
```

`bin/tc_test.c` is the smoke test (printf, malloc, getpid, division, direct `syscall()`) and is
**device-verified** (ran on the K1 over serial, 2026-12-21).

### Floating point (working)

`UCLIBC_HAS_FLOATS=y` works. Build the OABI soft-float libgcc from gcc's own sources, then link
it alongside the libc. gcc's ARM soft-float routines live in `libgcc/config/arm/ieee754-df.S`
(double) / `ieee754-sf.S` (single), each `#include`d by `lib1funcs.S` and selected by an
`L_arm_*` flag. `toolchain/build_softfloat.sh` assembles all 17 routines for
`-mabi=apcs-gnu -mfloat-abi=soft -mcpu=xscale` into `libgcc_softfloat_oabi.a`.

One gcc-13 OABI gap needs a patch first: the `WEAK` macro in `lib1funcs.S` is defined only under
`#ifdef __ARM_EABI__`, so OABI builds fail on `WEAK muldf3`. `toolchain/gcc-softfloat/lib1funcs.S`
has the missing `#else` branch added (`.weak` is identical in OABI).

Link a float program (needs the division helpers and `__signbit` too):

```sh
PREFIX=/home/sparky/k1/uclibc-install/usr/arm-linux-uclibc/usr
arm-linux-gnueabi-gcc -mabi=apcs-gnu -mcpu=xscale -Os -nostdlib -static -fno-builtin \
  -I $PREFIX/include \
  $PREFIX/lib/crt1.o $PREFIX/lib/crti.o \
  app.c /home/sparky/k1/bin/libgcc_compat.c /home/sparky/k1/toolchain/signbit.c \
  $PREFIX/lib/libc.a $PREFIX/lib/crtn.o \
  /home/sparky/k1/toolchain/gcc-softfloat/libgcc_softfloat_oabi.a \
  -o app
```

`bin/tc_float.c` (double/float arithmetic, `%f`/`%e`/`%g`, int↔double conversion) is
**device-verified** (ran on the K1 over serial, 2026-12-21, bit-exact).

Note: on gcc 13, `-msoft-float`/`-mfloat-abi=soft`/`-mfloat-abi=softfp` all emit `__adddf3`-style
calls (never VFP instructions) for `-mcpu=xscale`, so float codegen is safe on the VFP-less
PXA255; the `e_flags 0x600` "software FP, VFP" is just metadata.

## Reference: where things live

- `/home/sparky/k1/bin/` — `oabihello.c` (**device-verified**), `helloworld.c`, `tc_test.c`
  (integer libc smoke test, **device-verified**), `tc_float.c` (float smoke test),
  `libgcc_compat.c` (OABI division helpers).
- `/home/sparky/k1/uclibc-ng-1.0.60/` — patched uClibc-ng source; `uclibc-install/` the built
  static OABI libc + headers.
- `/home/sparky/k1/patch_uclibc_oabi.py` — the 3 OABI patches (idempotent).
- `/home/sparky/k1/toolchain/gcc-softfloat/` — gcc's soft-float sources (with the `WEAK` fix)
  and the built `libgcc_softfloat_oabi.a`.
- `/home/sparky/k1/build_toolchain.sh` — one-shot build (patch → soft-float libgcc → uClibc →
  both tests).
- Device serial console: `/dev/tts/2`, 115200 8N1, 3.3 V TTL.
