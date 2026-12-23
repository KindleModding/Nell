# USB Network: ssh to the Kindle 1 over its USB cable

Homebrew entry that turns the USB port from a drive into a network connection with an ssh server.
No serial cable needed. Status 2026-12-23: works on the device, from Linux in WSL2. Not tried there: macOS.
Needs firmware 1.2 or 1.2.1 (tried on 1.2 only) and the [launcher](../../README.md).

## Install and use
1. Download [USB-Network.zip](../../../../releases/latest/download/USB-Network.zip) and unzip it onto the Kindle drive.
   Eject and **unplug the cable**.
2. Home > Menu > Homebrew > USB Network. Then plug the cable in.
3. On the computer: `ssh root@192.168.17.244`. The password is `fiona` if the launcher's update set it.
   Copy files with `scp -O FILE root@192.168.17.244:/mnt/us/` (`-O` because there is no sftp server).
4. On the Kindle, **Back** turns it off (it asks you to unplug first), **Enter** leaves it on and returns to the Kindle.
   Start the entry again to turn it off later. A reboot also turns it off; nothing starts by itself.

- To log in without a password, put your public key in `homebrew/USB Network/authorized_keys` before starting.
- While on, the Kindle isn't a drive. Left on in the background, ssh goes on working while the
  Kindle sleeps: programs on it stop during deep sleep, but typing in the ssh session wakes it.
- Addresses are at the top of `start.sh`; change them if your own network uses 192.168.17.x.
- The ssh server listens only on the USB address. The Kindle's own key (`hostkey`) is made on first start and kept.
  It sits on the drive, so don't pass the folder on with it.

## Computers
- **Linux**: works as is (`cdc_ether`). The Kindle gives the computer its address, 192.168.17.201, and no router or DNS,
  so its internet connection stays as it was. If nothing asks for the address by itself (WSL): `sudo dhcpcd -4 NAME`
  (confirmed 2026-12-23; stop it with `sudo dhcpcd -x NAME`), or by hand: `sudo ip addr add 192.168.17.201/24 dev NAME; sudo ip link set NAME up`.
- **Windows**: no driver of its own for this kind of device (it would need RNDIS, which Amazon's USB driver can't do).
  Pass the Kindle on to WSL with usbipd, below.
- **macOS**: supports CDC Ethernet; not tried.

WSL, with the entry running and the cable in. In an administrator PowerShell: `usbipd list`, find `0525:a4a1`, then
`usbipd bind --busid X-Y` (once) and `usbipd attach --wsl --busid X-Y` (every time it is plugged in). In WSL:
`sudo modprobe -a vhci_hcd cdc_ether` before attaching (once per WSL start); then `./connect.sh`, or by hand: `ip link` afterwards to find the name; then the two `ip` commands above.

## If it doesn't work
- `homebrew/last-run.log`, and `last-log.txt` in this folder (written when turned off) say what happened.
- Ping works but ssh hangs, or only some ping sizes work (`ping -s 0`, `-s 1`, `-s 2`, `-s 3`): the correction of Amazon's
  driver (below) may be wrong for the real chip. Set `MODULE_OPTIONS="fix=0"` in `start.sh` and compare.
- Anything stuck: reboot (reset button). No file of Amazon's is changed.

## How it works
- `port/k1ether.c`: our network module, on Amazon's unmodified `pdc.ko`. Its comments list the driver's traps. The main one:
  `pdc.ko` turns around the last 1-3 bytes of packets whose length isn't a multiple of 4. Drives never notice; networks
  can't work with it. While loaded, k1ether replaces the one instruction responsible by a no-op, after checking the code
  around it, and puts it back on unloading. Confirmed on the device 2026-12-23: pings of every length modulo 4 come back.
- In deep sleep the processor is off but the USB chip isn't. A packet from the PC then raises an interrupt nobody sees, and
  `pdc.ko` waits for the next one forever: seen on the device 2026-12-23 as a dead session that still said "connected".
  k1ether checks once a second and makes the chip repeat it (`/sys/module/k1ether/parameters/missed` counts). Works in the
  simulator, which can lose interrupts the same way (`cpuoff`), and on the device (2026-12-23: `missed` was 6 after a long
  sleep, ssh still answered). Traffic on the cable wakes the processor (`FPOW: wake source was USB_WAKE` in `dmesg`), so ssh
  answers at once even with the sleep screen showing.
- Configuration number 2 instead of 1 keeps the Kindle from going into drive mode.
- `port/usbnet.c`: the screen, and a small DHCP server. `port/oldcalls.c`: system calls this old kernel has, replacing the
  C library's newer ones. ssh server: Dropbear 2026.95 (`upstream/`, options in `port/localoptions.h`), with `scp` built in.
- Everything runs from `/tmp/usbnet`, so `/mnt/us` can be unmounted afterwards.
- Amazon's `netwatchd` cuts every TCP connection that isn't local after 100 s without cellular data, by writing 43 to
  `/proc/tcpreset`; `wancontrol` does the same. While on, `start.sh` pauses `netwatchd` and covers the switch with `/dev/null`.
  Seen on the device 2026-12-23 ("Broken pipe" after 104 s); with the fix a session lasted
  the 4 minutes tried.
- Amazon's `g_file_storage` can hang when unloaded right after loading. The launcher's 3 s wait avoids that.

## Build and test
- `module/setup.sh`, once: Amazon's source (73 MB), its gcc 3.4.2 and binutils, the kernel tree and QEMU, all in `out/`;
  about a minute. Checks that `pdc.ko` and `g_zero.ko` come out exactly as shipped.
- `module/build.sh`: `k1ether.ko`. `./build.sh`: Dropbear and the screen program.
- `./test.sh`, under a minute: boots the Kindle's real kernel with a simulated USB chip and PC port (`port/sim/k1simhc.c`), and
  a real ssh client logs in, copies files, replugs, and switches back to drive mode, at high and full speed. Also cycles
  the module with Amazon's real `pdc.ko`, and checks the screens and the DHCP parser.
  The simulated chip is written from `pdc.c`, so it can't show where the real one differs.
