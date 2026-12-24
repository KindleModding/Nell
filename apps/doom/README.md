# Doom on the first Kindle

The first episode of Doom (the shareware version), in black and white and playable with the keyboard. Based on [doomgeneric](https://github.com/ozkl/doomgeneric).
There is no sound (yet), and it isn't fast: a screen update takes about half a second. I would describe it as "almost playable".

## Install and play
Download [Doom.zip](../../../../releases/latest/download/Doom.zip) and unzip it onto the Kindle drive (needs [Nell's launcher](../../README.md)).
Then Home > Menu > Homebrew > Doom.

**Time only passes while you press keys.** When you stop, the game freezes and the screen is redrawn cleanly, so you can take your time to look.

| Key | |
|---|---|
| W, S | forward, back |
| A, D | turn left, right |
| Q, E | step left, right |
| Shift | run |
| Space, or either Next page button | fire |
| Enter | open doors and use switches; choose in menus |
| 1 to 7 | weapons |
| M | map |
| Back | menu: save, load, quit |
| Aa | clean the screen |
| P, T, R | settings: picture (lines or gray dots), time (turn by turn or continuous), how often the screen is cleaned |

To quit: Back, Quit Game, Enter, Y. It also quits after 15 minutes without a key.

## How it works
- **Turn by turn:** e-ink has a fast update, which leaves traces of the old picture ("ghosts"), and a slow full one, which removes them. In continuous play the ghosts soon hide the game. So the fast update is used while keys are pressed, and a full one once they stop.
- **The picture:** `port/ink.c` draws bold black lines on white, which stay readable over ghosts better than dots do. Shades of gray would double the time of an update. Menus are drawn alone on white, because Doom's red letters on gray have no contrast without color.
- **Speed:** nearly all the time goes into the screen, not the processor. Doom runs at most 5 game steps per picture, so slow updates slow the game down instead of making it skip.
- The melting effect between screens and the blinking menu skull are left out.

Finishing a level hasn't been tested.

## Build and test
| | |
|---|---|
| `kindle/` | what goes on the device, laid out like the drive: `doom/`, and the menu entry in `homebrew/Doom/` |
| `get-src.sh` | unpacks doomgeneric from `upstream/` into `src/` and applies `port/kindle1.patch`. Run it first |
| `build.sh` | builds `out/doom`; copy that to `kindle/doom/` yourself. `build.sh test` also builds the test programs |
| `test.sh` | builds and runs all tests, about 80 s |
| `port/doomgeneric_kindle1.c` | screen, keys, clock, turn-by-turn time |
| `port/ink.c` | the black-and-white picture, with hooks called from Doom's renderer |
| `port/kernel.c` | keyboard access, and a `rename()` that works on the old kernel |
| `port/dg_test.c`, `test_demos.sh` | play Doom's demos on the PC and as the ARM program; every picture must be the same |
| `port/dg_preview.c` | PC program that writes pictures in the Kindle's style to files |
| `port/sim/` | a stand-in for the e-ink screen, and scripted play |

It uses `../../lib` and `../../toolchain`, and needs `arm-linux-gnueabi-gcc`, `gcc`, `qemu-arm` and `python3`.
After changing `src/`, save the changes with `cd src && git diff > ../port/kindle1.patch`; `src/` itself isn't part of this repository.

`ZONE_PAD`, used in the tests, fills the gaps between memory blocks with zeros. Doom reads slightly past the end of some textures, which would otherwise make a few pixels differ between two builds.

To start it from the serial console instead of the menu: `cd /mnt/us/doom; sh run.sh doom`. Don't use Ctrl-C; interrupted screen updates can block the display until a reboot.
