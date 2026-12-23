# Compiling programs for the first Kindle

You can write ordinary C and build it on a Linux PC with a standard ARM compiler. The Kindle needs unusual settings, though:

| | |
|---|---|
| Processor | Intel/Marvell PXA255 (ARMv5TE), 400 MHz, no floating-point unit |
| Kernel | Linux 2.6.10, with the **old ARM ABI (OABI)** |
| C library | uClibc 0.9.27 on the device; our programs bring their own, linked in |

Today's ARM compilers make programs for the newer ABI (EABI). Those crash at once with a segmentation fault, because the two
ABIs call the kernel differently. The files in `toolchain/` solve this: a C library built for the old ABI, and the few helper
functions the compiler expects.

## Set up
On Ubuntu or Debian (tested with gcc 13):

```sh
sudo apt install gcc-arm-linux-gnueabi qemu-user
```

The C library is already built in `toolchain/uclibc-install`, so there is nothing else to do.

## Build a program
From the top folder of this repository, with your program in `hello.c`:

```sh
P=toolchain/uclibc-install/usr/arm-linux-uclibc/usr
arm-linux-gnueabi-gcc -mabi=apcs-gnu -mcpu=xscale -O2 -nostdlib -static -fno-builtin \
  -I $P/include $P/lib/crt1.o $P/lib/crti.o \
  hello.c toolchain/libgcc_compat.c toolchain/signbit.c \
  $P/lib/libc.a $P/lib/crtn.o toolchain/gcc-softfloat/libgcc_softfloat_oabi.a \
  -o hello
```

Keep the order of the files. `-mabi=apcs-gnu` selects the old ABI, `-mcpu=xscale` the right processor, and `-nostdlib -static`
keeps the PC's own libraries out.

To draw on the screen or read keys, start from `lib/fbhello.c` or `lib/room.c`; `lib/build.sh` builds them.
[screen-and-keys.md](screen-and-keys.md) explains how both work.

## Check it
`qemu-arm` runs programs of both ABIs, so a program that works there can still crash on the Kindle. Look at the kernel calls too:

```sh
qemu-arm ./hello
arm-linux-gnueabi-objdump -d hello | grep -E 'svc|swi'                      # each must be 0x009000xx; a plain 0x0 will crash
arm-linux-gnueabi-objdump -d hello | grep -E 'vadd|vmul|vdiv|vldr|vstr'     # must print nothing: no floating-point unit
```

Numbers above about 285 (`0x0090011d`) are calls the old kernel doesn't have. Every `build.sh` here checks for this.

## Run it on the Kindle
Put the program in its own folder in `homebrew` on the Kindle drive with a `start.sh` that starts it
([launcher/README.md](../launcher/README.md)). It then shows up in the Homebrew menu, and its output goes to `homebrew/last-run.log`.

Or use a shell, from Terminal, USB Network or the serial console: `cd /mnt/us/homebrew/NAME && ./hello`. Type `cd /` before
connecting the Kindle as a USB drive, or the drive can't be handed over.

## What works and what doesn't
- `printf`, `malloc`, files, strings and floating-point numbers work. Floating point is done in software and is slow.
- There is no maths library (`sin`, `sqrt`, `pow`). `apps/puzzles/build.sh` shows how to compile single functions from uClibc's source.
- No threads, and no linking to the Kindle's own shared libraries: today's linker rejects their old format.
- Some library functions use calls that are too new for the kernel, among them `sleep()`, `time()`, `rename()`, `fstat()` and
  `opendir()`. See "Library traps" in [screen-and-keys.md](screen-and-keys.md) for what to use instead.
- Don't link the compiler's own `libgcc.a`: it is for the new ABI. `libgcc_compat.c` (division), `signbit.c` and
  `libgcc_softfloat_oabi.a` replace it.

## How the toolchain was made
`toolchain/build.sh` rebuilds all of it in about half a minute:

1. **uClibc-ng 1.0.60** had lost its support for the old ABI. `patch_uclibc_oabi.py` restores it with three small fixes: the way kernel
   calls are made (`bits/syscalls.h`), a stray bracket that left out `syscall.c` (`Makefile.arch`), and a missing `-mabi=apcs-gnu` when the
   list of call numbers is made (`Rules.mak`). The source in this repository already has them.
2. **Floating point:** `build_softfloat.sh` assembles gcc 13's own routines for the old ABI. `lib1funcs.S` needed one addition, because
   its `WEAK` macro was only defined for the new ABI.
3. **Tests:** `toolchain/test/tc_test.c` and `tc_float.c`. Both ran correctly on the device.

### Kernel calls in the old ABI
The number is part of the instruction, `swi 0x900000 + N`; in the new ABI it is in register `r7`. The numbers N and the arguments (`r0`-`r6`) are the
same in both. A program without any C library looks like this (`toolchain/test/helloworld.c`):

```c
static const char m[] = "Hello, world!\n";
void _start(void)
{
    register long r0 asm("r0") = 1, r1 asm("r1") = (long)m, r2 asm("r2") = sizeof(m) - 1;
    asm volatile("swi 0x900004" : "+r"(r0) : "r"(r1), "r"(r2) : "memory", "cc");   /* write(1, m, length) */
    register long e0 asm("r0") = 0;
    asm volatile("swi 0x900001" :: "r"(e0) : "memory", "cc");                      /* exit(0) */
    __builtin_unreachable();
}
```

```sh
arm-linux-gnueabi-gcc -nostdlib -static -fno-builtin -Os -o helloworld helloworld.c
```
