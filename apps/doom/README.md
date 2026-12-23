# Doom on the Kindle 1

Shareware Doom, running on the real device since 2026-12-21 (this build: 2026-12-23). Based on
[doomgeneric](https://github.com/ozkl/doomgeneric).

## Install and play
Download [Doom.zip](../../../../releases/latest/download/Doom.zip) and unzip it onto the Kindle drive
(needs the [launcher](../../README.md)).
Then Home > Menu > Homebrew > Doom. To quit: Back, Quit Game, Enter, Y.

From the serial console instead, with the Kindle awake: `cd /mnt/us/doom; sh run.sh doom`. Avoid Ctrl-C.

## Files
| | |
|---|---|
| `kindle/` | exactly what goes on the device; laid out like the drive: `doom/`, and the menu entry in `homebrew/Doom/` |
| `build.sh` | builds `out/doom`; `build.sh test` also builds the test programs. Copy `out/doom` to `kindle/doom/` yourself |
| `test.sh` | builds and runs every emulated check, ~80 s |
| `src/` | doomgeneric commit e257a09527062bfb986b6e5e0780839b6cbd5b71 + `port/kindle1.patch` |
| `port/doomgeneric_kindle1.c` | screen, keys, clock, turn-based time, refresh policy |
| `port/ink.c` | the bold black-and-white picture, and hooks called from Doom's renderer |
| `port/kernel.c` | keyboard access, and a `rename()` that works on the old kernel |
| `port/dg_test.c`, `test_demos.sh` | hash every demo frame on PC and ARM; they must match |
| `port/dg_preview.c` | PC program that writes ink-style frames as PGM (see its header) |
| `port/sim/` | fake e-ink driver and scripted play sessions |
| `wad/` | Debian package the shareware WAD came from (doom1.wad md5 f0cefca49926d00903cf57551d901abe) |

Also needed: `../../lib` (screen code), `../../toolchain`,
`arm-linux-gnueabi-gcc`, `gcc`, `qemu-arm`, `python3`.
After changing `src/`: `cd src && git diff > ../port/kindle1.patch`.

`src/` is not in the outer git repository. After a fresh clone, run `./get-src.sh`, which
rebuilds it from `upstream/` plus the patch. **Changes to `src/` are only saved once the
patch is regenerated and committed.** `wad/` is not in the repository either.

## Design, and why
- **Time per update on the device** (first version): 426 ms screen, 79 ms everything
  else. CPU speed hardly matters.
- **Ghosting** made the first version (gray dots, real time) unplayable. The driver has
  one fast update, which ghosts, and one full refresh, which clears. So the game
  freezes when no key is pressed, then does a full refresh. Changed on the device from
  "pretty much unplayable" to "menus work, gameplay is easier to see now".
- **Ink style** does not change fewer pixels per update than dots (15-17% against
  12.5% in prototypes). It helps because lines on white stay readable over ghosts.
- Menus are drawn alone on white; red text and gray backgrounds have the same
  brightness, so Doom's own look is unreadable without colour.
- Doom runs at most 5 game steps per frame, so slow updates slow the game down
  rather than skipping ahead.
- `ZONE_PAD` (tests only) pads memory blocks with zeros. Doom reads slightly past some
  textures, which otherwise makes a few pixels differ between builds.
- The melt effect is removed (`NO_WIPE`), the menu skull doesn't blink, there is no
  sound, and it quits after 15 minutes without a key.
- Keys P, T, R switch picture, time and refresh policy while playing.

## Not verified
Emulation can't show ghosting, real timing, or cache and driver problems. Only the first
episode exists in the shareware WAD. Finishing a level has not been tested.
