# Homebrew launcher for the Kindle 1

Starts native programs from the Kindle's own interface: Home > Menu > **Homebrew**.
Status 2026-12-22: **works on the device** (user report) and in emulation.
Built for firmware 1.2 (016-KU3-029987) only.

## How it works
1. The interface is Java. Every `*.jar` in `/opt/amazon/ebook/booklet` (writable) is loaded
   at startup. Nothing is signed and there is no security manager.
2. `K1Launcher.jar` is such a "booklet". Home's menu is fixed in code, so it takes over an
   existing entry: "Experimental" sends message 9, and the launcher answers it. The label comes
   from a preferences file. (Lost: the Experimental page, i.e. links to the web browser and MP3s.)
3. The launcher lists folders in `/mnt/us/homebrew` that contain a `start.sh`.
4. To run one it sends `exec sh .../launch.sh 'NAME'` to Amazon's `execserver` (TCP port 10699,
   runs commands with `system()`, replies with the exit code).
5. `launch.sh` waits 3 s, stops the interface (SIGSTOP to `cvm`), saves the screen, runs
   `start.sh`, restores the screen with a full refresh, and resumes the interface.

## Add a program
Make a folder in `homebrew` with a `start.sh`; it starts in that folder. Names: letters, digits,
space, `.`, `-`, `_`. The first 10 are shown. Output goes to `homebrew/last-run.log`.

## Put it on the Kindle
Copy `kindle/homebrew` to the drive as `homebrew`, and `kindle/setup.sh` and `kindle/K1Launcher.jar`
into a folder `launcher`. Eject. On the serial console: `sh /mnt/us/launcher/setup.sh check`, then
`try` (until the next reboot) or `install` (permanent, after a reboot). `uninstall` puts the stock
files back from `/opt/amazon/ebook/homebrew-backup`.

`check` compares md5s, because the class names are obfuscated and may differ in other versions.
A factory reset should also restore `/opt` (from `/usr/default/opt.tar.gz`, per igorsk's blog).

## Files
| | |
|---|---|
| `src/Launcher.java` | the booklet |
| `k1screen.c` | saves and restores the screen, empties the keyboard queue |
| `build.sh`, `java14.py` | build into `kindle/`; relabel classes as Java 1.4 and check library calls |
| `kindle/` | what goes on the device |
| `sim/setup_ui.sh`, `ui.sh`, `Drv.java` | **run the Kindle's real interface on the PC**, send it keys, take screenshots |
| `sim/test_ui.sh WORKDIR` | end-to-end test of the launcher, ~45 s |
| `sim/test_setup.sh WORKDIR` | `setup.sh` inside the Kindle's root filesystem, ~4 s |

Java for the device must avoid anything after 1.4, including `+` on strings (`StringBuilder`).

## Booklet API (com.amazon.ebook.framework, firmware 1.2)
Names are obfuscated; meanings were found by running it.
- `framework.a` booklet interface; `framework.d` base class with defaults. `Main-Class` in the
  manifest names the booklet. Needs a no-argument constructor.
- `getName()` unique name; `C()` init; `c()` opened; `a(gui.q, Graphics)` paint;
  `a(gui.q, Graphics, String)` draw the title; `gui.n[] a()` items the wheel can select.
- `gui.n(x, y, w, h, false, gui.c)` a selectable item; `gui.c.a(int)` is called on click.
- `gui.event.p.a()` event manager. In `C()`, register with its `a(booklet, x)`, where x is an
  `event.b` (messages), `event.a` (keys) or `gui.d` (selectable items).
- `event.b`: `D()` returns the message numbers it answers. 9 Experimental, 50 Minesweeper
  (Alt+Shift+M), 2 Content Manager, 17 Picture Viewer.
- `framework.b.a().B().repaint()` redraws the screen.
- Key codes: wheel up 33, down 34, click 0xF00B; Symbol 0xF003, Search 0xF004, text size 0xF007.
- `config/framework-menu.conf` looks like a menu definition but Home ignores it.

## Not verified
The user reported "tested on hardware, works great" without details, so these stay open:
- Whether `install` / `uninstall` (not just `try`) were used on the device.
- Sleep: the interface can't put the Kindle to sleep while a program runs.

## Idea, not built: install without a serial console
Read from the stock files, not tested. Settings > Menu > "Update Your Kindle" takes an
`Update_*.bin` from the drive. The framework checks magic, device code and version range, then
`/usr/sbin/otaup` checks MD5s only (no signature) and runs the package's scripts as root while
`/opt` is writable. `kindletool create ota -d k1` makes that format. A small package could do what
`setup.sh install` does, without flashing any partition. `opt/amazon/ebook/booklet/Home.jar` (Home's
menu) is also on `/opt`, so a real extra menu entry needs no new image: patch Home.jar, or (guess from the class
signatures) have the launcher replace Home's menu object, class `home.w`, whose `ArrayList b()`
probably builds the entries.
A factory reset rebuilds `/opt` from the read-only root.
