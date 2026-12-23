# Hardware and firmware of the first Kindle ("Fiona")

Reference notes: hardware, flash layout, serial console, USB, updates. To build programs, start with [compiling.md](compiling.md).

## Hardware

| | |
|---|---|
| Model | Kindle 1 (1st gen), generation K1 |
| Codename | **Fiona** (platform "ADS", device id `0x01`) |
| SoC | Intel/Marvell **XScale PXA255** (ARMv5TE) |
| Kernel | `Linux-2.6.10-lab126` (u-boot `uImage`, load/entry `0xA0008000`) |
| Flash | Samsung RFS stack (BML/STL/XSR): squashfs RO root (`bml0/6` → `/base`), ext3 RW (`stl0/8` → `/opt`), vfat user store (`stl0/9` → `/mnt/us`), SD (`/mnt/mmc`) |
| Radio | **No Wi-Fi.** AnyDATA CDMA EV-DO modem (USB `0x16d5:0x6501`) via `usbserial` + `pppd` — defunct |
| USB | Device/gadget port + separate host port (host = `pehci` + `usbserial` for the modem) |

## ABI & libc (what code must target)

- **OABI** (old ABI), *not* EABI — syscalls are `swi 0x900000 + N`.
- **Soft-float, no VFP** — the PXA255 has no FPU.
- **ARMv5TE** instruction set (no ARMv6+).
- The device's own libc is **uClibc 0.9.27** (glibc is not present).
- Kernel is **2.6.10**: old syscall set only (no `epoll`, `inotify`, `signalfd`, …).

## Filesystem layout

- `/` — squashfs (read-only), from `bml0/6`.
- `/opt` — ext3 (read-write), `stl0/8`. The real `/etc` is `etc -> opt/etc`.
- `/mnt/us` — vfat user store, `stl0/9` (this is the USB mass-storage LUN).
- `/mnt/mmc` — SD card.
- Boot: u-boot → kernel → initramfs (`initrd_main/linuxrc`) → `pivot_root` to the squashfs.

## Flash layout

From `/proc/rfs/bmlio` on one Kindle: Samsung OneNAND, 256 MB at physical address 0, in blocks of 128 KB. The last column is what this Kindle has
in each area. It has a 1.0.8 base system with Amazon's 1.2 update on top.

| Area | Position | Blocks | Contents | Version |
|---|---|---|---|---|
| 1 | `0x00000000` | 12 | U-Boot 1.1.2, several copies | Mar 30 2008 |
| 2 | `0x00180000` | 12 | main kernel | 1.2 |
| 3 | `0x00300000` | 12 | recovery kernel | 1.0.8 |
| 4 | `0x00480000` | 10 | main initrd | 1.0.8 |
| 5 | `0x005c0000` | 10 | recovery initrd | 1.0.8 |
| 6 | `0x00700000` | 112 | root filesystem (squashfs) | 1.0.8 |
| 7 | `0x01500000` | 120 | default content (squashfs) | 1.0.8 |
| 8 | `0x02400000` | 176 | `/opt` (ext3 on STL) | 1.2 |
| 9 | `0x03a00000` | 1536 | `/mnt/us` (vfat on STL) | |
| 10 | `0x0fa00000` | 2 | U-Boot environment | |

- So **the 1.2 update seems to replace only the main kernel and `/opt`**, and the root filesystem stays at the old version. The 1.0.8 one differs from the one in the full 1.2
  image in busybox, uClibc, libm, libgcc_s, libtag and pppd.
- Only nodes 6-9 and 11-16 exist in `/dev/bml0`. For others: `mknod /tmp/bmlN b 137 N`, then read with `dd`.
  Never write to these.
- The serial number is in the flash chip's OTP area. U-Boot passes it to Linux in an ATAG (`/proc/usid`).
- Deregistering leaves private data in `/opt`: `client.p12`, Amazon cookies, bookmarks, logs with the serial number.
  Never share areas 8 or 9.

## Serial console (hardware)

The device runs a `getty` login prompt on its serial port — useful for observing boot and
running programs.

- `/etc/inittab`: `::respawn:/sbin/getty -L /dev/tts/2 115200 vt100`
- Kernel cmdline: `console=ttyS2,115200n8 …`
- `/dev/tts/2` = `ttyS2` = the PXA255 **STUART** (MMIO `0x40700000`, irq 13).
- Physical: 20-pin, 0.5 mm-pitch ZIF FFC socket. **Pin 12 = TX, Pin 11 = RX, GND on pins 3/7/10.**
- **3.3 V TTL** — not RS-232, not 5 V, and not the 1.8 V that later Kindles use.

Root login: on first boot the init script `/etc/rc.d/rcS.d/S15rpinit` (ROT47-obfuscated) runs
`cat /proc/usid | md5sum`, sets root's password to `fiona` + the 4 hex at offset 8 of that MD5,
then zeroes and deletes itself — so the shipped password is a per-device `fionaNNNN`, set once.
The factory `/usr/default/opt.tar.gz` ships `/etc/shadow` with the plain `fiona` hash
(`$1$$QX/yqQDz/agb5VpB/24HY.`) before `S15rpinit` rewrites it. Nell's installer puts that
original back ([launcher/README.md](../launcher/README.md#the-root-password)).

## USB

- `modprobe.conf` aliases `usb0 → g_ether`, but **`g_ether.ko` is not shipped**.
- Only USB gadget modules present: `g_file_storage.ko`, `g_zero.ko`, `pdc.ko` (the ISP1761 controller driver).
- Boot loads `g_file_storage luns=2` → USB mass storage (LUN0 = `/mnt/us`, LUN1 = SD).
- `apps/usbnet/` has our own network module, the ssh server, and scripts that rebuild Amazon's compiler and kernel tree
  well enough to reproduce `pdc.ko` exactly. Amazon's GPL source for 1.2:
  <http://kindle.s3.amazonaws.com/Kindle_src_1.2_299870016.tar>.
- `/proc/tcpreset` (Amazon's addition): writing 42 cuts all TCP connections, 43 all but 127.0.0.1. `netwatchd` does so
  after 100 s without data on `ppp0`, `wancontrol` when cellular goes on or off. `apps/usbnet/` blocks it while on.
- The shipped kernel uses devfs: serial ports are `/dev/tts/0..2`, not `/dev/ttyS*`.
- `syscall()` needs the old ABI's base in the number (0x900000 + n); without it the kernel answers ENOSYS. qemu-arm doesn't care.
- The real kernel boots in QEMU (`-M connex`): see `apps/usbnet/port/sim/run.py`.

## Updates and recovery

- Updates are not signed. `Update_*.bin` (type `FC02`, KindleTool `ota -d k1`) is offered in Settings if
  from <= installed < to; firmware 1.2 is 299870016. `/usr/sbin/otaup` checks MD5s and runs every `.ffs`/`.sh`
  that KindleTool listed, as root. Working example: `launcher/update/`.
- `update*.bin` of type `FB01` is a full image, flashed by the recovery system ("Firmware update" in the
  service menu: hold Home while resetting). Exactly one may be on the drive. For 1.2:
  `update-016-KU3-029987.bin`, md5 `f9065e4265ca976afb28414d91b392fe`. Not tried.
- Factory reset rebuilds `/opt` from `/usr/default/opt.tar.gz`. Not tried. It may change the root password.
  That archive is part of the root filesystem, so on a Kindle that was updated from 1.0.8 (see "Flash layout") a reset should leave a 1.0.8
  `/opt` with the 1.2 kernel. Nell's packages would then be refused until the 1.2 update is installed again.
- While USB is connected `/mnt/us` is unmounted; writing there says "Read-only file system".

## Key files in the unpacked firmware

`extracted/` and `device-libs/` are Amazon's files, unpacked from the 1.2 update, and aren't in this repository.

- `extracted/fw/uImage` / `kernel` — kernel (u-boot `uImage`, PXA255, 2.6.10-lab126)
- `extracted/fw/initrd_main/linuxrc` — initramfs boot script (BML/STL/RFS mount + `pivot_root`)
- `extracted/fw/rootfs/` — unpacked squashfs RO root (`root_fs.img`)
- `extracted/fw/opt/etc/` — the RW `/opt/etc`: `inittab`, `fstab`, `network/interfaces`,
  `modprobe.conf`, `modules`, `rc.d/`
- `extracted/fw/opt/lib/modules/2.6.10-lab126/kernel/` — the `.ko` module tree
- `device-libs/` — the device's shipped runtime libs (uClibc, libgcc_s, libm)

## Sources

- Igor Skochinsky, "Hacking the Kindle part 1: getting the console" —
  <http://igorsk.blogspot.com/2007/12/hacking-kindle-part-1-getting-console.html>
- MobileRead Wiki, "Kindle Hardware Index" —
  <https://wiki.mobileread.com/wiki/Kindle_Hardware_Index>
- kindlemodding.github.io `models.json` — Kindle 1 = board "Fiona", gen K1, last fw 1.2.1
