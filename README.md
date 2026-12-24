# Nell

Homebrew for the first Kindle. Nell runs your own programs on the first-generation Kindle (2007), started from its own menu: **Home > Menu > Homebrew**.
There is an installer that works over USB, with no soldering or serial cable, and Kindle-ported programs to go with it.

Why Nell?
Amazon's code name for this Kindle was Fiona, after a character in Neal Stephenson's *The Diamond Age*. Nell is the girl in that book who gets the Primer, an interactive book that can do rather more than show text.

---

> [!WARNING]
> **LLM Disclosure**
> The majority of this code was written by Claude Opus 5.6.
> All code and functionality was guided, reviewed, tested, revised, criticized, and ultimately approved by me (sparklerfish).
> All tools and programs were tested first in QEMU and then physically on my own Kindle 1.

## Install

1. **Check the firmware.** Home > Menu > Settings must show **Kindle 1.2** or **Kindle 1.2.1** at the bottom.
   If it is older, install [Amazon's 1.2 update](https://s3.amazonaws.com/G7G_FirmwareUpdates_WebDownloads/Update_kindle_1.2.bin) first.
   Copy it to the Kindle drive and do step 3, then check the version again and go on with step 2.
2. Download [Update_nell_install.bin](../../releases/latest/download/Update_nell_install.bin), copy it to the top folder of the Kindle drive, and eject.
3. Plug in the power adapter. Home > Menu > Settings > Menu > **Update Your Kindle** > OK.
4. When Home is back, Menu has a new entry, **Homebrew**. The result is also in `nell-install.txt` on the drive.
5. Download programs from the table, and unzip them onto the Kindle drive. Each zip has the folders it needs.

Nell has been used on a real Kindle with 1.2. With 1.2.1 it has only been tested in a simulator.

**Good to know**
- The installer changes the root password to **`fiona`**, as it was before Amazon's first-boot script changed it. It is needed only for ssh and the serial console. Uninstalling puts the old one back.
- Apart from that password, nothing of Amazon's is changed, and the firmware version stays the same.
- This is a hobby project without any warranty. If your Kindle doesn't start any more, there are [ways to recover](launcher/README.md#if-something-goes-wrong), but not all of them have been tried.

**To remove it**, do steps 2 and 3 with [Update_nell_uninstall.bin](../../releases/latest/download/Update_nell_uninstall.bin).
Don't put both files on the drive at once. Programs stay in the `homebrew` folder; delete them there.

## Programs

| Program | | |
|---|---|---|
| [Doom](apps/doom) | the shareware episode, turn by turn in black and white | [Doom.zip](../../releases/latest/download/Doom.zip) |
| [Frotz](apps/frotz) | text adventures, with Zork I, II and III | [Frotz.zip](../../releases/latest/download/Frotz.zip) |
| [NetHack](apps/nethack) | NetHack 3.6.7 with its own e-ink interface | [NetHack.zip](../../releases/latest/download/NetHack.zip) |
| [Puzzles](apps/puzzles) | Simon Tatham's 40 puzzles | [Puzzles.zip](../../releases/latest/download/Puzzles.zip) |
| [Terminal](apps/terminal) | a root shell on the Kindle's screen and keyboard | [Terminal.zip](../../releases/latest/download/Terminal.zip) |
| [USB Network](apps/usbnet) | ssh and scp to the Kindle over its USB cable | [USB-Network.zip](../../releases/latest/download/USB-Network.zip) |

Each program's page has its keys, and notes on how it was made. While a program runs, the Kindle's own software is paused.
Leave the program before connecting USB as a drive.

## Make your own

A program is a folder in `homebrew` with a `start.sh`; see [launcher/README.md](launcher/README.md). For native code:

- [docs/compiling.md](docs/compiling.md): the compiler and C library
- [docs/screen-and-keys.md](docs/screen-and-keys.md): screen, keyboard, sound, and what the old kernel lacks
- [docs/firmware.md](docs/firmware.md): hardware, flash layout, updates, serial console

| Folder | |
|---|---|
| `launcher/` | Nell's launcher (the Homebrew menu), its installer, and a simulator for the Kindle's own interface |
| `apps/` | the programs; in each, `kindle/` is what goes on the device, `build.sh` and `test.sh` build and test |
| `lib/` | shared code for screen, keyboard, text and folders |
| `toolchain/` | C library, compiler support, and what is needed to rebuild them |
| `release.sh` | packs the downloads into `dist/` |

Some builds and tests need the Kindle's own firmware, unpacked in `extracted/`. It is Amazon's and not included.

## Credits

Nell builds on what others found out about this Kindle and wrote down:

- **Igor Skochinsky**, on his blog *Reversing Everything*, took the first Kindle apart within weeks of its release. His series "Hacking the Kindle" is where the serial
  console's pins, the service menu, and the idea of restoring the original root password come from.
   - [part 1: console](http://igorsk.blogspot.com/2007/12/hacking-kindle-part-1-getting-console.html)
   - [part 2: bootloader and updates](http://igorsk.blogspot.com/2007/12/hacking-kindle-part-2-bootloader-and.html)
   - [part 3: root shell and runtime system](http://igorsk.blogspot.com/2007/12/hacking-kindle-part-3-root-shell-and.html)
- **DairyKnight**, on the MobileRead forums, described [how Amazon's booklets work](https://www.mobileread.com/forums/showthread.php?t=59828) and suggested [using one as a launcher](https://www.mobileread.com/forums/showthread.php?t=51860).
- **TadW**, also on MobileRead, collected the [links to Amazon's published source code](https://www.mobileread.com/forums/showthread.php?t=39776). The USB Network module is built with the compiler and kernel source found there.
- **The MobileRead Wiki** ([hardware](https://wiki.mobileread.com/wiki/Kindle_Hardware_Index), [firmware](https://wiki.mobileread.com/wiki/Kindle_Firmware)) and the [Kindle Modding Wiki](https://kindlemodding.org/), for hardware and firmware details.
- **yifanlu and NiLuJe**, for [KindleTool](https://github.com/NiLuJe/KindleTool), which makes the installer packages.
- **David Brownell**, whose USB gadget drivers for Linux the USB Network module is modeled on.

The programs, libraries and fonts are listed under Licenses and on each program's page.

## Licenses

Copyright (c) 2026 sparklerfish for the code written for Nell:

| Code | License |
|---|---|
| Everything not listed below | GPL, version 2 or later ([LICENSE](LICENSE)) |
| The USB Network kernel module (`apps/usbnet/port/k1ether.c`, `apps/usbnet/module/`, and the simulator `k1sim*`) | GPL, version 2 only, like the Linux kernel |
| `lib/` and the small font (`apps/nethack/port/smallfont.c`, `genmapfont.py`) | MIT ([lib/LICENSE](lib/LICENSE)) |
| The rest of the NetHack port (`apps/nethack/`) | NetHack General Public License ([text](apps/nethack/kindle/NetHack/license)), as NetHack requires |

Other people's work keeps its own license:
- The programs in `apps/*/upstream/`, and the changes to them in the patches. The texts are in each program's folder and zip.
- uClibc-ng (`toolchain/uclibc-*`): LGPL 2.1. gcc's floating-point routines (`toolchain/gcc-softfloat/`): GPL 3 with the GCC Runtime Library Exception.
- The DejaVu fonts, drawn into the font files: [their license](lib/DejaVu-LICENSE.txt). `lib/font8x8_basic.h` is in the public domain.
- `doom1.wad` is id Software's shareware file: it may be given away free of charge, but not sold or changed.

Nell isn't connected with Amazon. Kindle is Amazon's trademark.
