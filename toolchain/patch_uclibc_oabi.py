#!/usr/bin/env python3
"""Patch uClibc-ng 1.0.60 to restore working ARM OABI support.

Three one-cause regressions vs. uClibc 0.9.33.2:
  1. bits/syscalls.h   : inline syscall path lost its OABI branch (swi <imm>).
  2. Makefile.arch     : a stray ')' drops syscall.c (OABI non-constant syscall).
  3. Rules.mak         : CPU_CFLAGS never passes -mabi=apcs-gnu, so the generated
                         bits/sysnum.h bakes in EABI syscall numbers (base 0)
                         instead of the OABI base 0x900000 the kernel headers give
                         when __ARM_EABI__ is undefined.
"""
import os

# All three are applied together, so finding the first one means there is nothing to do.

ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "uclibc-ng-1.0.60")

def read(path):
    with open(path, "r") as f:
        return f.read()

def write(path, text):
    with open(path, "w") as f:
        f.write(text)

# ---------------------------------------------------------------- 1. syscalls.h
p = f"{ROOT}/libc/sysdeps/linux/arm/bits/syscalls.h"
if "OABI: syscall number encoded" in read(p):
    print("already patched"); raise SystemExit
lines = read(p).split("\n")
i = lines.index("#else /* ARM */")
j = i + 1
while lines[j] != "#endif":
    j += 1
eabi_lines = lines[i + 1:j]  # existing EABI macro (kept byte-for-byte)

oabi_lines = [
    '#define INTERNAL_SYSCALL_NCS(name, err, nr, args...)\t\t\t\\',
    '(__extension__ \\',
    '  ({ unsigned int __internal_sys_result;\t\t\t\t\\',
    '     {\t\t\t\t\t\t\t\t\t\\',
    '       register int __a1 __asm__ ("a1");\t\t\t\t\\',
    '       LOAD_ARGS_##nr (args)\t\t\t\t\t\t\\',
    '       __asm__ __volatile__ ("swi\t%1\t@ syscall " #name\t\\',
    '\t\t\t     : "=r" (__a1)\t\t\t\t\t\\',
    '\t\t\t     : "i" (name) ASM_ARGS_##nr\t\t\t\\',
    '\t\t\t     : "memory");\t\t\t\t\t\\',
    '       __internal_sys_result = __a1;\t\t\t\t\t\\',
    '     }\t\t\t\t\t\t\t\t\t\\',
    '     (int) __internal_sys_result; })\t\t\t\t\t\\',
    ')',
]

new_block = (
    ["#else /* ARM */",
     "#if defined(__ARM_EABI__)"]
    + eabi_lines
    + ["#else /* !__ARM_EABI__ - OABI: syscall number encoded in the swi immediate */"]
    + oabi_lines
    + ["#endif /* !__ARM_EABI__ */",
       "#endif"]
)
lines[i:j + 1] = new_block
write(p, "\n".join(lines))
print("patched bits/syscalls.h")

# ---------------------------------------------------------------- 2. Makefile.arch
p = f"{ROOT}/libc/sysdeps/linux/arm/Makefile.arch"
text = read(p)
old = ('SSRC-$(IS_EABI) += syscall-eabi.S\n'
       'CSRC-$(if $(IS_EABI),,y)) += syscall.c\n'
       'ARCH_OBJ_FILTEROUT-$(IS_EABI) := syscall.c')
new = ('ifeq ($(IS_EABI),y)\n'
       'SSRC-y += syscall-eabi.S\n'
       'else\n'
       'CSRC-y += syscall.c\n'
       'endif')
assert old in text, "Makefile.arch block not found"
text = text.replace(old, new)
write(p, text)
print("patched Makefile.arch")

# ---------------------------------------------------------------- 3. Rules.mak
p = f"{ROOT}/Rules.mak"
text = read(p)
old = ('ifeq ($(TARGET_ARCH),arm)\n'
       '\tCPU_CFLAGS-$(ARCH_LITTLE_ENDIAN)+=-mlittle-endian\n'
       '\tCPU_CFLAGS-$(ARCH_BIG_ENDIAN)+=-mbig-endian\n'
       'endif')
new = ('ifeq ($(TARGET_ARCH),arm)\n'
       '\tCPU_CFLAGS-$(ARCH_LITTLE_ENDIAN)+=-mlittle-endian\n'
       '\tCPU_CFLAGS-$(ARCH_BIG_ENDIAN)+=-mbig-endian\n'
       'ifeq ($(CONFIG_ARM_EABI),)\n'
       '\tCPU_CFLAGS-y += -mabi=apcs-gnu -mcpu=xscale\n'
       'endif\n'
       'endif')
assert old in text, "Rules.mak arm block not found"
text = text.replace(old, new)
write(p, text)
print("patched Rules.mak")

print("done")
