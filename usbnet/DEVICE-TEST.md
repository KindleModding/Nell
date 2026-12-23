# Device test

Passed 2026-12-23, from WSL2: pings of all five sizes, ssh login (nearly instant), scp to the Kindle (md5 matched), off and back to
drive mode, left on with ssh connected while using the Kindle's own screens. The pings ran on the old address, 192.168.15.244;
it was moved to 192.168.17.x because the user's other Kindles use 15 and 16.

The first version lost ssh after 104 s (Amazon's `netwatchd`, see README). Fixed in `start.sh`; confirmed the same day with
`ssh root@192.168.17.244 'grep tcpreset /proc/mounts; sleep 240; echo still here'`.

Deep sleep (about 20 minutes idle) killed the connection, also after waking. Fixed in `k1ether.ko`; confirmed 2026-12-23:
after a long sleep `echo hello` answered at once, before and after waking with Alt-AA. `missed` was 6, and `dmesg` showed
`stopping tasks` / `wake source was USB_WAKE` / `restarting tasks`: traffic on the cable wakes the processor.
To repeat: log in, let it sleep 25 minutes, type something, then `cat /sys/module/k1ether/parameters/missed` (1 or more).

DHCP: passed 2026-12-23. `sudo dhcpcd -4 enx024b31000002` in WSL was offered and leased 192.168.17.201; no default route added.

md5s of `kindle/USB Network/`:

    bbed76050c1374decfba6e97865c8011  dropbear
    83ffdf1723104c7cc6c5e5895dc59403  k1ether.ko
    9cb4e0acf9d7c58c96abe6ac604f2c13  start.sh
    98d46ba6e529025cbedf7689e29cc4c5  usbnet

1. Copy the folder `kindle/USB Network` into `homebrew` on the Kindle drive, eject, unplug the cable.
2. Home > Menu > Homebrew > USB Network, then plug the cable in ("The cable is in, but no computer answers" until step 4).
3. WSL: `sudo modprobe -a vhci_hcd cdc_ether`
4. Administrator PowerShell: `usbipd list`, find `0525:a4a1`; `usbipd bind --busid X-Y`; `usbipd attach --wsl --busid X-Y`.
   The Kindle should say "Connected to a computer."
5. WSL, NAME from `ip link` (address 02:4b:31:00:00:02):

        sudo ip addr add 192.168.17.201/24 dev NAME
        sudo ip link set NAME up
        for n in 0 1 2 3 1471; do ping -c2 -s $n 192.168.17.244 | grep received; done
        ssh root@192.168.17.244
        echo hello > t.txt; scp -O t.txt root@192.168.17.244:/mnt/us/

6. Enter on the Kindle (leave on): ssh should still work, also with the sleep screen showing.
7. Start the entry again, Back: asks to unplug; do so, plug in again: the drive should be back.

Wanted back: which steps worked, the ping output, how long a login takes; on failure `homebrew/last-run.log` and
`last-log.txt` from the USB Network folder. Stuck: reboot.

If only some ping sizes work, the odd-length fix is wrong for the real chip: try `MODULE_OPTIONS="fix=0"` in `start.sh`.

## Possible next step: Windows without WSL (RNDIS)
The user has an RNDIS driver on Windows from another Kindle. It can't work with this version: we speak CDC Ethernet, and stock
`pdc.ko` can't pass on control-channel (ep0) OUT data and has no interrupt endpoint, both needed for RNDIS.
Plan if wanted: a modified `pdc.ko` (our toolchain reproduces the stock one exactly) with those two added, loaded only while the
entry is on, then an RNDIS configuration in the module. Riskier: unloading the stock `pdc.ko` is untried on the device, and the
simulator is written from Amazon's driver, so it says little about parts of the chip that driver doesn't use. The WSL test has passed; the user hasn't decided on this.
