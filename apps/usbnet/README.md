# USB Network: ssh to the Kindle over its USB cable

While this is on, the Kindle's USB port is a network connection instead of a drive, with an ssh server behind it. You get a root shell and can
copy files, without a serial cable. It needs [Nell's launcher](../../README.md).

Works on a real Kindle with firmware 1.2, from Linux and from Windows with WSL2. macOS supports this kind of device but hasn't been tried.

## Install and use
1. Download [USB-Network.zip](../../../../releases/latest/download/USB-Network.zip) and unzip it onto the Kindle drive.
   Eject and **unplug the cable**.
2. Home > Menu > Homebrew > USB Network. Then plug the cable in.
3. On the computer: `ssh root@192.168.17.244`. The password is `fiona`, set by Nell's installer.
   To copy a file: `scp -O FILE root@192.168.17.244:/mnt/us/`. The `-O` is needed because there is no sftp server; `/mnt/us` is the Kindle drive.
4. On the Kindle, **Enter** leaves it on and returns to the Kindle's own software. **Back** turns it off; it asks you to unplug first.
   To turn it off later, start USB Network again. A reboot also turns it off.

Good to know:
- To log in without a password, put your public key in `homebrew/USB Network/authorized_keys` before starting.
- Left on, it keeps working while the Kindle sleeps. Programs on the Kindle stop during deep sleep, but typing in the ssh session wakes it,
  even while the screen shows the sleep picture.
- The addresses are at the top of `start.sh`. Change them if your own network uses 192.168.17.x.
- The server can only be reached through the USB cable. It makes its own key, `hostkey`, on the first start and keeps it in this folder, so delete that file
  before you give a copy of the folder to someone.

## Setting up the computer

**Linux:** nothing to install. The Kindle gives the computer the address 192.168.17.201, without a router or DNS, so your internet connection isn't
affected. If your system doesn't ask for an address by itself, run `./connect.sh` from this folder of the repository: it waits for the Kindle, sets the address
and logs in. By hand, with NAME from `ip link` (the one with the address `02:4b:31:00:00:02`), either

    sudo dhcpcd -4 NAME

or

    sudo ip addr add 192.168.17.201/24 dev NAME
    sudo ip link set NAME up

**Windows:** has no driver for this kind of device (CDC Ethernet), so the Kindle has to be passed on to WSL2 with
[usbipd-win](https://github.com/dorssel/usbipd-win):
1. In WSL, once after each start of WSL: `sudo modprobe -a vhci_hcd cdc_ether`
2. Start USB Network on the Kindle and plug the cable in.
3. In PowerShell as administrator: `usbipd list`, and find the BUSID of the device `0525:a4a1`. Then `usbipd bind --busid X-Y` (only the first time)
   and `usbipd attach --wsl --busid X-Y` (each time it is plugged in). The Kindle's screen should then say "Connected to a computer."
4. In WSL: `./connect.sh`, or set the address by hand as above. This is needed each time, because WSL makes a new connection for every attach.

**macOS:** should work as on Linux with automatic addresses; not tried.

## If it doesn't work
- `homebrew/last-run.log`, and `last-log.txt` in this folder (written when it is turned off), say what happened.
- ssh complains about a changed host key: another device had this address before. `ssh-keygen -R 192.168.17.244` removes the old entry.
- Ping works but ssh hangs: try `ping -s 0`, `-s 1`, `-s 2` and `-s 3`. If only some of them work, set `MODULE_OPTIONS="fix=0"` in `start.sh` and compare;
  the correction of Amazon's driver described below may then be wrong for your Kindle.
- Anything stuck: reboot the Kindle. None of Amazon's files are changed.

## How it works
The Kindle's kernel has a driver for the USB chip, `pdc.ko`, but no network module to go with it.

- **The module:** `port/k1ether.c` is a network module (CDC Ethernet) on top of the unmodified `pdc.ko`. The comments in it describe that driver's pitfalls.
- **Swapped bytes:** `pdc.ko` reverses the last 1 to 3 bytes of packets whose length isn't a multiple of 4. A drive never sends those, a network
  does. While loaded, k1ether replaces the one instruction responsible, after checking the code around it, and restores it when unloaded.
- **Deep sleep:** the processor is off, but the USB chip isn't. A packet from the computer wakes the processor, but the interrupt that came with it is lost, and `pdc.ko` would
  wait for the next one forever. k1ether checks once a second and makes the chip repeat it. `/sys/module/k1ether/parameters/missed` counts how often.
- **Dropped connections:** Amazon's `netwatchd` cuts all network connections after 100 seconds without cellular data, by writing 43 to `/proc/tcpreset`;
  `wancontrol` does the same. While USB Network is on, `start.sh` pauses `netwatchd` and covers that file with `/dev/null`.
- **Drive mode:** the module uses USB configuration number 2, because the Kindle's software goes into drive mode when it sees number 1.
- **Running from memory:** everything is copied to `/tmp/usbnet` first, so that the Kindle drive can be handed over later.
- **The programs:** `port/usbnet.c` is the screen and a small DHCP server. The ssh server is Dropbear 2026.95, with `scp` built in. `port/oldcalls.c` provides
  system calls that the Kindle's kernel has, in place of newer ones the C library would use.
- Amazon's `g_file_storage` (drive mode) can hang if it is unloaded right after loading. The launcher's wait of 3 seconds before each program avoids that.

## Build and test
- `module/setup.sh`, once: downloads Amazon's published source (73 MB) and builds the compiler and kernel tree Amazon used, in `out/`; about a minute.
  It checks that two of Amazon's own modules come out exactly as shipped.
- `module/build.sh` builds `k1ether.ko`. `./build.sh` builds Dropbear and the screen program.
- `./test.sh`, about a minute: boots the Kindle's real kernel in QEMU with a simulated USB chip and computer. A real ssh client logs in, copies files, unplugs
  and plugs in again, lets the Kindle sleep, and switches back to drive mode, at both USB speeds. Run it on its own: on a busy computer some timings fail.
  The simulated chip is modeled on Amazon's driver, so it can't show where the real chip behaves differently.

To check it on a Kindle: ping with sizes 0, 1, 2, 3 and 1471 (`ping -s`), log in, copy a file both ways, leave a session open for 5 minutes and through 25 minutes of sleep, press Enter and log in again,
then turn it off and see that the drive comes back.

### Why not Windows' own driver?
Windows has a driver for RNDIS, a different protocol. RNDIS needs two things `pdc.ko` can't do: receiving data on the control channel, and an interrupt endpoint.
It would take a modified `pdc.ko`, loaded in place of Amazon's while USB Network is on.
