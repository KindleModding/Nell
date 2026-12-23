# Nell's launcher

Starts native programs from the Kindle's own interface: Home > Menu > **Homebrew**. (On the Kindle it is called just that.)
For firmware 1.2 (016-KU3-029987) and 1.2.1, see "Firmware versions". Status 2026-12-22, on 1.2:
works on the device, with its own menu entry; Experimental stays.

## How it works
1. The interface is Java. Every `*.jar` in `/opt/amazon/ebook/booklet` (writable) is loaded
   at startup. Nothing is signed and there is no security manager.
2. `K1Launcher.jar` is such a "booklet". Home's menu is fixed in code, so once Home has started
   the launcher swaps Home's menu object (`home.w`, in the private field `home.fb.m`) for its own
   subclass, `HomeMenu`, which adds one entry. No file of Amazon's is changed. If the swap
   fails, the stock menu stays, without the entry.
3. The launcher lists folders in `/mnt/us/homebrew` that contain a `start.sh`.
4. To run one it sends `exec sh .../launch.sh 'NAME'` to Amazon's `execserver` (TCP port 10699,
   runs commands with `system()`, replies with the exit code).
5. `launch.sh` waits 3 s, stops the interface (SIGSTOP to `cvm`), saves the screen, runs
   `start.sh`, restores the screen with a full refresh, and resumes the interface.

## Add a program
Example: `../apps/doom/kindle/homebrew/Doom/start.sh`, which runs `/mnt/us/doom/doom`.
Make a folder in `homebrew` with a `start.sh`; it starts in that folder. Names: letters, digits,
space, `.`, `-`, `_`. The first 10 are shown. Output goes to `homebrew/last-run.log`.

## Install over USB, without a serial console
Install, uninstall and reinstall all work on the device (2026-12-22), also after a reboot.
1. Settings must show "Kindle 1.2 (299870016)" or "Kindle 1.2.1 (299870020)" at the bottom. Other versions won't offer
   the update. Older: install Amazon's [`Update_kindle_1.2.bin`](https://s3.amazonaws.com/G7G_FirmwareUpdates_WebDownloads/Update_kindle_1.2.bin) first.
2. Copy `kindle/Update_homebrew_install.bin` to the top folder of the Kindle drive, and eject.
3. Plug in the power adapter. Home > Menu > Settings > Menu > Update Your Kindle > OK.
4. When Home is back: Menu > Homebrew. What happened is in `homebrew-install.txt` on the drive.
5. Programs go in `homebrew/NAME/start.sh`.

To remove it, do the same with `kindle/Update_homebrew_uninstall.bin`; programs stay on the drive.
Don't put both files on the drive at once.

How: updates aren't signed. Settings checks the type, device code and version (from <= installed < to),
then `/usr/sbin/otaup` checks MD5s and runs the package's scripts as root. Ours (`update/`) runs
`setup.sh install` and copies two files; no partition is flashed.

Safety: the launcher counts startups that don't get as far as Home and turns itself off after 3;
installing again turns it back on. That doesn't cover a Kindle that hangs before loading it.

Recovery, mildest first: the uninstall package; on the console, delete
`/opt/amazon/ebook/booklet/K1Launcher.jar` and reboot; hold Home while resetting for the service menu
(igorsk's blog, part 2), which has Firmware Reset (rebuilds `/opt`, reportedly erases books) and Firmware update
(reflash from a full `update-016-KU3-029987.bin`). Reset and reflash may change the serial password. Untested here.

## Firmware versions
The packages don't change the firmware version. Settings offers them for 1.2 and 1.2.1; `setup.sh` also compares six of Amazon's files.
- **1.2**: works on the device; the present install package (limit raised to 1.2.1) was confirmed there 2026-12-23.
- **1.2.1** (299870020, 2015): replaces only the certificates and the version files. Checked 2026-12-23 in the simulator with
  Amazon's real update: Settings accepts our package, install, use and uninstall work. Not tried on a device.
- **1.0.8**: not supported by the packages, but the same `K1Launcher.jar` passes `sim/test_ui.sh` on the 1.0.8 interface (from the
  dump's area 6, `/usr/default/opt.tar.gz`). It would need its md5s in `setup.sh` and a wider limit; the programs are untested there.
- 1.0.0, 1.0.4, 1.1, 1.1.1: no copies to check. Amazon's 1.2 update accepts everything from 121380292.
The number is build * 10000 + revision: 016-KU3-029987 is 299870016.

## Install from the serial console
While USB is connected the Kindle unmounts `/mnt/us`, so commands there fail ("Read-only file system").
Copy `kindle/homebrew` to the drive as `homebrew`, and `kindle/setup.sh` and `kindle/K1Launcher.jar`
into a folder `launcher`. Eject. On the serial console: `sh /mnt/us/launcher/setup.sh check`, then
`try` (until the next reboot) or `install` (permanent, after a reboot). `uninstall` removes it.
`install` and `uninstall` also undo the first version, which kept its backup in
`/opt/amazon/ebook/homebrew-backup`.

`check` compares md5s, because the class names are obfuscated and may differ in other versions.
A factory reset should also restore `/opt` (from `/usr/default/opt.tar.gz`, per igorsk's blog).
On the test device that archive is from 1.0.8, so `/opt` would go back to 1.0.8, not 1.2 (`../docs/firmware.md`, "Flash layout").

## Serial-console root password
`install` (both the USB package and `setup.sh install`) also sets root's password back to the
original **`fiona`**, so you can log in on the serial console (`../docs/firmware.md`, "Serial console")
without cracking the per-device `fionaNNNN`. `uninstall` restores whatever root's line was before.

Why this is needed: on first boot Amazon's `/etc/rc.d/rcS.d/S15rpinit` (an obfuscated init script)
derives `fiona` + 4 hex from the MD5 of the serial (`/proc/usid`), sets it as root's password, then
zeroes and deletes itself. It is run-once, so once it is gone nothing re-randomises the password —
writing root's line once is enough, and it survives reboots (but not a factory reset, which
repopulates `/opt` *and* restores `S15rpinit`). `/etc` is a symlink to the writable `/opt/etc`, so
the update script, which already runs as root, can edit `/etc/shadow` directly.

`setup.sh` writes the exact line from the factory `/usr/default/opt.tar.gz`,
`root:$1$$QX/yqQDz/agb5VpB/24HY.:...` — verified as `crypt("fiona", "$1$$")`. This is igorsk's
"replace the shadow file with the original" fix; the files his blog linked (`kindle_update_maker`)
404 now, but the original hash is in the firmware itself, so they aren't needed. It saves the prior
root line to `/etc/shadow.k1save` first, and `uninstall` puts it back and removes the save file.

Note: this sets root's password to `fiona`. On a K1 that is not a meaningful exposure — there is no
working radio (the EV-DO modem died with 2G/3G), and serial access already requires physically wiring
a 3.3 V TTL adapter to the board, at which point `/etc/shadow` is readable anyway. To use a passphrase
of your own instead, replace `FIONA_LINE` in `kindle/setup.sh` with a `$1$`-hashed line and rebuild.

## Files
| | |
|---|---|
| `src/Launcher.java` | the booklet |
| `src/HomeMenu.java` | the entry in Home's menu |
| `k1screen.c` | saves and restores the screen, empties the keyboard queue |
| `build.sh`, `java14.py` | build into `kindle/`; relabel classes as Java 1.4 and check library calls |
| `update/` | scripts for the USB packages; `update/build.sh` makes them (needs KindleTool), after `build.sh` |
| `kindle/` | what goes on the device |
| `sim/setup_ui.sh`, `ui.sh`, `Drv.java` | **run the Kindle's real interface on the PC**, send it keys, take screenshots |
| `sim/test_ui.sh WORKDIR` | end-to-end test of the launcher, ~45 s |
| `sim/test_setup.sh WORKDIR` | `setup.sh` and the USB packages inside the Kindle's root filesystem, ~10 s |

Java for the device must avoid anything after 1.4, including `+` on strings (`StringBuilder`) and
`x.class` (this broke it on the device once). `build.sh` runs Java's verifier (`Verify.java`) to catch that.
`homebrew/launcher.log` on the drive says how the last startup went.

## Finding out more about the interface
The classes were not decompiled. What worked: `javap -p` for signatures, and running the real thing:
add a class to `WORKDIR/drv` that walks live objects by reflection, and call it from `sim/Drv.java`.
A stack trace printed from our own booklet shows which framework calls Amazon's code makes.
The simulator runs with Java's verifier off and has no serial number, so it accepts more than the device does
(`build.sh` runs the verifier over our classes; `k1` in a `ui.sh` script sets the device code).

## Booklet API (com.amazon.ebook.framework, firmware 1.2)
Names are obfuscated; meanings were found by running it.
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

## Not verified
- `setup.sh install` / `uninstall` typed on the console (the packages run the same script; `try` works).
- The turn-itself-off switch and the recovery options, on the device.
- Sleep: the interface can't put the Kindle to sleep while a program runs.
