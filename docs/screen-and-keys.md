# Screen, keyboard and sound, for native programs

How native programs use the first Kindle's display, keyboard and speaker. This was worked out by disassembling the display driver (`einkfb.ko`)
and the kernel, and checked on a real Kindle unless marked otherwise. Working code: `lib/k1fb.c`, `lib/k1key.c`.
Start a new program from `lib/fbhello.c` or `lib/room.c`, and add it to `lib/build.sh`.

## Screen
- `/dev/fb/0`: 600x800, 2 bits per pixel, 150 bytes per row, 120000 bytes. Leftmost pixel
  in the high bits. **0 = white, 3 = black.**
- mmap `MAP_SHARED|MAP_LOCKED`, draw, `msync(MS_SYNC)` the whole mapping, then an ioctl.
- `0x46DB` UPDATE_DISPLAY: arg 0 = changed parts, 1 = full refresh.
- `0x46DD` UPDATE_PARTIAL: `{x1, y1, x2, y2, which_fx = -1, buffer = NULL}`; x1 and the width
  must be multiples of 8, x2/y2 are exclusive.
- Let y1/y2 reach some rows past the change, ideally to multiples of 8. If the area ends right at a letter's last row, the bottom of
  the letter can be missing on the screen. The driver sends all rows, so the cause is probably in the display controller.
- Others, from disassembly only: 0x46DC splash, 0x46DE async update, 0x46E1 clear,
  0x46E4 fx, 0x46E6 auto power.
- Updates are silently ignored while the device is asleep.
- The driver has one partial and one full refresh command; no cleaner fast mode was found.

| Update | Time |
|---|---|
| Full | ~1128 ms |
| Partial, black/white: 160x96 / 320x200 / 600x400 / 600x800 | 414 / 432 / 501 / 595 ms |
| Partial with light gray boxes | ~910 ms |

So use pure black and white. Partial updates leave ghosts; big solid shapes ghost least,
fine dots are hard to read over ghosts, and a full refresh clears them.

## Keyboard
- `/dev/misc/keyboard`, one byte per event: press = code, release = code + 128, held keys
  repeat about every 800 ms. Several keys at once work. `O_NONBLOCK` and poll work.
- All readers share one 2048-byte queue, so the stock interface (`cvm`) steals keys unless
  paused. Events queue up during screen updates. Back can bounce (16 ms).
- Codes: Next page right 124, left 104; Previous page 109; Back 91; Backspace 14; Enter 28;
  Alt 56; Shift 42; Aa 90; Symbol 95; period 52; Space 57; scroll wheel up 122, down 123, click 92; letters and digits as
  in Linux `input.h`.
- From the table in Amazon's `libmicrowindowsawt.so` (data at 0x1c2bc), not all tried: `/` 53, `@` 94, Home 98,
  Search 127, volume 114 and 115.
- `k1key.c`: `key_wait()` gives one event at a time, `key_char()` the character on a key.

## Text
- `k1text.c` draws DejaVu Serif and Sans Mono (3 sizes, bold, italic), black and white only.
  `genfont.py` makes `fonts.c`. `apps/frotz/port/kindle.c` shows how to use it with few screen updates;
  `apps/nethack/port/wink1.c` adds menus, message area and map. What reads well on e-ink: let text fill
  downwards instead of scrolling, mark a choice with a small arrow, and do a full refresh when a menu opens or closes.

## Sound
- `/dev/sound/dsp` is an ordinary OSS device: set 16 bits, stereo and 44100 Hz, write samples, then SYNC.
  See `play_beep()` in `apps/terminal/port/term.c`. The volume is the Kindle's own.
- The mixer switches "Left Mixer" and "Right Mixer" can mute it (`amixer sget 'Left Mixer'`). Check them if you hear nothing.

## Running programs
- The Kindle's own interface, the process `cvm`, has to be paused while a program uses the screen and keyboard. Nell's launcher does that. On a
  console, `sh run.sh PROG` (`lib/run.sh`) does the same. If `cvm` is ever left paused: `killall -CONT cvm`.
- Don't use Ctrl-C or `framework stop` around screen updates. The display driver can lock up
  ("Eink semaphore issue in wait_for_ack_irq" in `dmesg`) until a reboot, probably from interrupted or competing updates.
- Rarely, a newly copied program crashes with a segmentation fault on its first run and works from then on. The cause is unknown, possibly
  a cache problem in the kernel. The `start.sh` scripts here read the program once before starting it (`cat PROG > /dev/null`), which may help.
- About 38 MB of memory is free with the stock interface loaded. There is no swap.
- The shell is BusyBox 1.01: no `grep -E`.

## Library traps
- Our uClibc uses time64 calls the 2.6.10 kernel lacks: `gettimeofday()` (403) and `sleep()`
  (407); `rename()` (382) is also too new. Use raw calls with `long[2]`:
  `syscall(__NR_gettimeofday, tv, 0)`, `syscall(__NR_nanosleep, ts, 0)`,
  `syscall(__NR_rename, a, b)`. qemu hides this; the build scripts reject calls above 285.
- `opendir()` and `fstat()` need `statx` (397), too new. Use `lib/k1dir.c` to list a folder.
- `time()`, `localtime()` and `mktime()` end in the same too-new clock call. For big programs, replace
  such functions at link time: `-Wl,--gc-sections,--wrap=time,...` with `__wrap_time()` and so on
  (`apps/nethack/port/k1main.c`). `--gc-sections` drops library parts that are then unused.
- Programs whose data files are raw C structures (NetHack's levels) need their data tools built for ARM
  too, run under qemu: this ABI pads structures differently.
- `/mnt/us` is FAT: no hard links, and names ignore case.
- There is no libm, and integer division is slow. `apps/puzzles/build.sh` shows how to compile the math functions
  from uClibc's source, and `apps/puzzles/port/armlib.c` has a much faster division; both give the same results as on a PC.
- `qsort()` orders equal entries differently from the PC's, so results can differ without being wrong.

## Testing without the device
Link with `-Wl,--wrap=ioctl lib/sim/wrap.c`, then run
`qemu-arm -cpu pxa255 -L ROOT PROG`, where `ROOT/dev/fb/0` is a 120000-byte file and
`ROOT/dev/misc/keyboard` a file or FIFO. `apps/doom/port/sim/` is a fuller example. qemu does not
model caches, the real driver, timing or ghosting.

## Disassembling
    arm-linux-gnueabi-objdump -dr extracted/fw/opt/lib/modules/2.6.10-lab126/kernel/drivers/video/eink/driver/einkfb.ko
    arm-linux-gnueabi-objdump -D -b binary -m arm --adjust-vma=0xC0008000 extracted/fw/kernel.raw
