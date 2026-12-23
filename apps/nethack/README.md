# NetHack on the Kindle 1

[NetHack](https://www.nethack.org) 3.6.7 with its own interface for the e-ink screen. 3.6.7 rather than
the newer 5.0.0, which is twice the size and needs Lua. NetHack General Public License (`license`).
Confirmed on the device (2026-12-22): starts, speed, little or no ghosting, refresh rate, default map size,
menus, saving with Back and going on. Idle exit and crash recovery are tested in emulation only.

## Install and play
Download [NetHack.zip](../../../../releases/latest/download/NetHack.zip) and unzip it onto the Kindle drive
(needs the [launcher](../../README.md)).
Wheel click or Enter opens a menu of commands;
`?` and then "Kindle-specific help" lists the keys. There is one game at a time: Back saves and leaves,
and the next start goes on with it. `options.txt` sets name, role and other options for new games.

## Files
| | |
|---|---|
| `kindle/NetHack/` | what goes on the device; `nethack`, `recover`, `nhdat`, `license` are built |
| `build.sh` | unpacks `upstream/` + `port/kindle1.patch` into `src/` if missing, and builds |
| `test.sh` | builds and runs every emulated check, ~45 s |
| `port/wink1.c` | screen, keys, menus (a NetHack "window port") |
| `port/k1main.c` | start-up, files, and library calls that the Kindle's kernel lacks |
| `port/smallfont.c` | 7-pixel font made by `genmapfont.py`, for the whole-level map and tables |
| `port/sim/` | fake e-ink panel and the tests; the scripted keyboard is `../frotz/port/sim/session.py` |

`src/` is not in git: after changing it, regenerate the patch with `diff -ruN`.

## Design, and why
- Drawing happens in memory; the screen is updated only when a key is needed and none is waiting, so
  several quick steps cost one update.
- Messages fill their area downwards and never scroll: text over old text is unreadable without a full
  refresh. That comes when the area is full, when a menu opens or closes, when the map scrolls, and
  after 25 fast updates (`PARTIALS`; fine on the device).
- An arrow marks the first message of the last turn. "Next page: more" appears only if one turn has more
  text than fits. Short lists, such as what lies on the floor, are shown as messages.
- Walls are lines, a closed door is an empty box, an open one a thick bar, corridors are squares, water
  is waves, lava is white on black, boulders are balls, pets are underlined: there is no colour.
- Three map sizes (Aa): 60 columns, 50, or all 79 in small type. The map jumps sideways at the edge.
- After 10 minutes without a key it saves and leaves, so that the Kindle can sleep.
- NetHack writes a checkpoint at each new level. After a crash or flat battery `start.sh` runs `recover`,
  which turns it into a saved game.
- Level data depend on how the compiler lays out structures, so NetHack's data tools are built for ARM too
  and run under qemu.

## Tests
All parts but the random ones run in the ARM build and in a PC build with memory and arithmetic checks.
`random1`-`4` press random keys in the checked build, 3 and 4 in debug mode with teleports and dragons.
Whole games differ between the two builds, because compilers order calls for random numbers differently.
