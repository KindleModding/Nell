# Kindle 1 ("Fiona") — firmware & platform reference

Facts about the first-generation Kindle needed to understand its firmware and build software
for it. (No device-unlocking material here — just the platform.)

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

## Serial console (hardware)

The device runs a `getty` login prompt on its serial port — useful for observing boot and
running programs. (Console settings only; no login details.)

- `/etc/inittab`: `::respawn:/sbin/getty -L /dev/tts/2 115200 vt100`
- Kernel cmdline: `console=ttyS2,115200n8 …`
- `/dev/tts/2` = `ttyS2` = the PXA255 **STUART** (MMIO `0x40700000`, irq 13).
- Physical: 20-pin, 0.5 mm-pitch ZIF FFC socket. **Pin 12 = TX, Pin 11 = RX, GND on pins 3/7/10.**
- **3.3 V TTL** — not RS-232, not 5 V, and not the 1.8 V that later Kindles use.

## USB networking: not in the stock firmware

- `modprobe.conf` aliases `usb0 → g_ether`, but **`g_ether.ko` is not shipped**.
- Only USB gadget modules present: `g_file_storage.ko`, `g_zero.ko`, `pdc.ko`.
- Boot loads `g_file_storage luns=2` → USB mass storage (LUN0 = `/mnt/us`, LUN1 = SD).
- Adding USB Ethernet would require cross-compiling a `g_ether` gadget module for
  `2.6.10-lab126` PXA255 (Lab126 published the K1 kernel GPL source).

## Updates and recovery

- Updates are not signed. `Update_*.bin` (type `FC02`, KindleTool `ota -d k1`) is offered in Settings if
  from <= installed < to; firmware 1.2 is 299870016. `/usr/sbin/otaup` checks MD5s and runs every `.ffs`/`.sh`
  that KindleTool listed, as root. Working example: `launcher/update/`.
- `update*.bin` of type `FB01` is a full image, flashed by the recovery system ("Firmware update" in the
  service menu: hold Home while resetting). Exactly one may be on the drive. For 1.2:
  `~/k1/extracted/update-016-KU3-029987.bin`, md5 `f9065e4265ca976afb28414d91b392fe`. Not tried.
- Factory reset rebuilds `/opt` from `/usr/default/opt.tar.gz`. Not tried. It may change the root password.
- While USB is connected `/mnt/us` is unmounted; writing there says "Read-only file system".

## Key files in the extracted tree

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
