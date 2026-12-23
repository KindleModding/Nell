# Nell's launcher

Adds the entry **Homebrew** to the Home menu of the first Kindle. It lists the programs in the `homebrew` folder on the
Kindle drive and starts them. Amazon's own menu entries stay as they are.

To install it, follow the [main page](../README.md). This page is about how it works, writing programs for it, and recovery.

## Add a program
Make a folder in `homebrew` on the Kindle drive, with a script `start.sh` in it. The folder's name is what the menu shows; it can have
letters, digits, spaces, `.`, `-` and `_`. The menu shows the first 10 programs.

`start.sh` runs as root, in its own folder. A minimal one:

```sh
exec ./myprogram
```

While it runs, the Kindle's own software is paused, so the program has the screen and the keyboard to itself. When it ends, the screen comes
back as it was. Whatever it prints goes to `homebrew/last-run.log`. A bigger example is
[Doom's](../apps/doom/kindle/homebrew/Doom/start.sh), and [compiling.md](../docs/compiling.md) shows how to build native programs.

The Kindle can't go to sleep while a program is running, so a program should end by itself after some time without a key.

## How it works
1. The Kindle's interface is written in Java and made of modules that Amazon calls booklets. At startup it loads every `*.jar` in
   `/opt/amazon/ebook/booklet`, a writable folder. Nothing is signed.
2. `K1Launcher.jar` is such a booklet. Home's menu can't be extended from outside, so once Home has started, the launcher
   replaces Home's menu object in memory with its own version, which has one more entry (`HomeMenu.java`). If that
   fails, the normal menu stays.
3. The launcher lists the folders in `/mnt/us/homebrew` (the `homebrew` folder on the drive) that contain a `start.sh`.
4. To start one, it asks Amazon's `execserver`, a small service that runs commands as root (TCP port 10699), to run
   `launch.sh 'NAME'`.
5. `launch.sh` waits 3 seconds, pauses the interface (SIGSTOP to the process `cvm`), saves the screen, runs `start.sh`, restores the screen
   and lets the interface go on.

**The packages:** Kindle updates of this age aren't signed. Settings checks the type, the device and the version range, then
`/usr/sbin/otaup` checks MD5 sums and runs the package's scripts as root. The install package runs `setup.sh install`,
which adds `K1Launcher.jar` and sets the root password, and it copies `launch.sh` and `k1screen` to the `homebrew` folder. Nothing
else of Amazon's is changed.

## If something goes wrong
- `homebrew-install.txt` on the drive says what the installer did, `homebrew/launcher.log` how the last startup went, and
  `homebrew/last-run.log` what the last program printed.
- The launcher counts startups that don't get as far as Home, and turns itself off after three. Installing it again turns it back on.
  This doesn't help if the Kindle hangs before the launcher is loaded.

Ways to recover, mildest first:
1. The uninstall package, if Settings still works.
2. On the [serial console](../docs/firmware.md#serial-console-hardware), delete `/opt/amazon/ebook/booklet/K1Launcher.jar` and reboot.
3. Amazon's service menu: hold Home while resetting. "Firmware Reset" rebuilds the Kindle's own software and reportedly erases the books.
   "Firmware update" writes a full system image, `update-016-KU3-029987.bin` for 1.2. Igor Skochinsky describes this menu in part 2 of
   ["Hacking the Kindle"](http://igorsk.blogspot.com/2007/12/hacking-kindle-part-2-bootloader-and.html).

The automatic switch-off has only been tested in a simulator. The last two ways haven't been tried with Nell. Both functions of the service menu may
change the root password, and after a reset the Kindle can end up with older software than before, because it goes back to what is stored
in its read-only part ([firmware.md](../docs/firmware.md#flash-layout)).

## Firmware versions
The packages install on two versions only, and `setup.sh` also compares six of Amazon's files with the known ones. The launcher uses
internal names of Amazon's software, which can differ from version to version.

| Firmware | Number | |
|---|---|---|
| 1.2 | 299870016 | supported; used on a real Kindle |
| 1.2.1 | 299870020 | supported; tested in the simulator with Amazon's real update. It differs from 1.2 only in certificates and version files |
| 1.0.8 | | not supported. `K1Launcher.jar` works on it in the simulator; `setup.sh` would need its MD5 sums and the packages a wider version range |
| others | | not supported, not examined |

On an older version, install Amazon's [1.2 update](https://s3.amazonaws.com/G7G_FirmwareUpdates_WebDownloads/Update_kindle_1.2.bin) first. By its version range it accepts numbers from 121380292 up. A number is
build * 10000 + revision: 016-KU3-029987 is 299870016.

## The root password
Kindles leave the factory with the root password `fiona`. On the first start, Amazon's script `/etc/rc.d/rcS.d/S15rpinit` changes it to `fiona`
plus four hexadecimal digits calculated from the serial number, and then deletes itself. So every Kindle ends up with its own password.

The installer sets it back to **`fiona`**, so that you can log in over USB (with [USB Network](../apps/usbnet)) or on the serial console.
It writes the root line of the factory's own password file to `/etc/shadow`, and keeps the previous line in `/etc/shadow.k1save`;
uninstalling puts that back.

This makes little difference to security: the Kindle has no Wi-Fi, its cellular network is gone, and whoever holds it can start a root shell
with Terminal anyway. For a password of your own, replace `FIONA_LINE` in `kindle/setup.sh` and build the packages again.

## Install from the serial console
This also allows a trial that is gone after the next reboot.
1. Copy `kindle/homebrew` to the Kindle drive as `homebrew`, and `kindle/setup.sh` and `kindle/K1Launcher.jar` into a folder `launcher`. Eject:
   while the Kindle is connected as a drive, it can't read those files itself.
2. `sh /mnt/us/launcher/setup.sh check` only tests whether the firmware fits.
3. `sh /mnt/us/launcher/setup.sh try` starts the launcher until the next reboot; `install` makes it permanent, from the next reboot.
   `uninstall` removes it.

`check` and `try` have been used on a real Kindle. `install` and `uninstall` were run there only by the packages, not typed by hand.

## Build and test
| | |
|---|---|
| `src/Launcher.java`, `src/HomeMenu.java` | the booklet, and the entry in Home's menu |
| `k1screen.c` | saves and restores the screen, and empties the keyboard queue |
| `build.sh` | builds both into `kindle/`. `java14.py` marks the classes as Java 1.4 and checks the library calls; `Verify.java` runs Java's own checks |
| `update/` | the scripts in the packages; `update/build.sh` makes the packages with KindleTool, after `build.sh` |
| `kindle/` | what goes on the device |
| `sim/setup_ui.sh`, `ui.sh`, `Drv.java` | **run the Kindle's real interface on a PC**, send it keys, take screenshots |
| `sim/test_ui.sh WORKDIR` | tests the launcher in that interface, about a minute |
| `sim/test_setup.sh WORKDIR` | tests `setup.sh` and the packages in the Kindle's root filesystem, a few seconds |

Building and testing need Amazon's 1.2 firmware, unpacked in `../extracted`.

The Kindle's Java is version 1.4. Code for it can't use `+` on strings or `x.class`: today's compiler turns both into something 1.4
doesn't have. The simulator is less strict than the Kindle: it runs without Java's class checks and has no serial number. `build.sh`
therefore runs the checks on our classes, and `k1` in a `ui.sh` script makes the simulator report a first-generation Kindle.

To find out more about the interface, `javap -p` lists the classes and their methods. A class added to `WORKDIR/drv` and called from `sim/Drv.java` can
look at live objects, and a stack trace printed from a booklet shows which calls Amazon's code makes.

## Booklet API (com.amazon.ebook.framework, firmware 1.2)
Amazon's class and method names are obfuscated (`a`, `b`, ...). What they do was worked out by running them.
- `framework.a` booklet interface; `framework.d` base class with defaults. `Main-Class` in the
  manifest names the booklet. Needs a no-argument constructor.
- `getName()` unique name; `C()` init; `c()` opened; `a(gui.q, Graphics)` paint;
  `a(gui.q, Graphics, String)` draw the title; `gui.n[] a()` items the wheel can select.
- `gui.n(x, y, w, h, start, gui.c)` a selectable item; `gui.c.a(int)` is called on click; `start`
  true: the wheel starts there. The Menu button is one too and must be in the list, or the wheel can't
  reach it: `gui.a.b.a().a(booklet, menu)`, with `framework.d.b` as the menu. Needs reflection, because
  `gui.a` is also an interface. (`framework.d.a(ArrayList)` adds lines inside that menu instead.)
- `gui.event.p.a()` event manager. In `C()`, register with its `a(booklet, x)`, where x is an
  `event.b` (messages), `event.a` (keys) or `gui.d` (selectable items).
- `event.b`: `D()` returns the message numbers it answers. 9 Experimental, 50 Minesweeper
  (Alt+Shift+M), 2 Content Manager, 17 Picture Viewer.
- To open a booklet: `events.a(sender, events.a(number, null, true))`; it goes to the booklet whose
  `D()` has that number (any int works; ours is 1069). With `false` it is not opened. The other
  `events.a(int, Object)` is for system events and throws on unknown numbers.
- `gui.kc(label, true, gui.b)` a menu entry; `gui.b.a(kc)` is called on click and must close the menu
  itself: `kc.D.b().a(kc.D)`. `home.w.b()` returns Home's entries, anew each time the menu opens.
- Home itself (`home.fb`) can be reached from the static `home.q.E`, then field `o`.
- `framework.b.a().B().repaint()` redraws the screen.
- Key codes: wheel up 33, down 34, click 0xF00B; Symbol 0xF003, Search 0xF004, text size 0xF007.
- `config/framework-menu.conf` looks like a menu definition but Home ignores it.
