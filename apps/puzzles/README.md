# Simon Tatham's Puzzles on the Kindle 1

All 40 puzzles of [Simon Tatham's Portable Puzzle Collection](https://www.chiark.greenend.org.uk/~sgtatham/puzzles/)
(version 20261129, MIT licence) in one program, with its own front end for the e-ink screen and keyboard.
Tried on the device: list, Solo, Map, Flood, Same Game, Mines, Loopy, saving. The rest was tested in emulation.

## Install and play
Download [Puzzles.zip](../../../../releases/latest/download/Puzzles.zip) and unzip it onto the Kindle drive
(needs the [launcher](../../README.md)).

| Key | |
|---|---|
| W A S D, wheel | move; the wheel moves left and right with Shift |
| Enter, wheel click / Space | the puzzle's two actions; the bottom of the screen says which |
| Digits | write a number where the puzzle has them |
| Previous / Next page | undo / redo, also back to the puzzle before "New puzzle" |
| Sym | menu: new puzzle, type (size and difficulty), restart, solution, how to play, preferences |
| Aa | clean the screen |
| Back | save and return to the list; from the list, leave |

Every puzzle keeps its own game in `save/`. It also saves after a minute without a key, and leaves after ten more,
so that the Kindle can sleep. Loopy and some grids of Mines have a cursor only here; `.` steps through
the nearest places, for the few that the direction keys can't reach.

## Files
| | |
|---|---|
| `kindle/Puzzles/` | what goes on the device; `puzzles` and `license.txt` are built |
| `build.sh` | unpacks `upstream/` + `port/fixes.patch` into `src/` if missing, and builds |
| `test.sh` | builds and runs every emulated check, ~1 minute |
| `port/games.c` | per puzzle: name, rules, keys, and how each colour looks in black and white |
| `port/main.c` | list, menus, keys, saving, making puzzles in a second process |
| `port/gfx.c`, `gfx.h` | drawing; patterns instead of colours |
| `port/k1midend.c`, `k1loopy.c`, `k1mines.c`, `k1grid.c` | include the original file and add what the Kindle needs |
| `port/armlib.c`, `mathconf.h` | fast division; settings for uClibc's maths source |
| `port/cluefont.c` | made by `genfont.py`: numbers in 17 sizes |
| `port/sim/play.py` | the tests |

`src/` is not in git. The patch fixes two bugs in the original: Backspace on Guess's marks read beyond
an array, and a shift by a negative amount in Mines' generator (harmless).

## Design, and why
- Puzzles draw colour numbers into a canvas; each colour becomes white, black or a pattern (`inks` in `games.c`).
  Numbers in "error red" are white on black.
- No animations: a screen update takes half a second. Several quick keys cost one update.
- One kind of cursor for all: a frame, from the start (`PUZZLES_SHOW_CURSOR`).
- Refresh as in the terminal: fast updates, a full one only once much black has turned white.
- A new puzzle is made in a child process, so that Back can stop it. Slowest standard types in emulation:
  about 2 s; Solo 3x3 Unreasonable took 2-3 s on the Kindle. Large custom ones can take much longer.
- `k1grid.c` remembers the centre of each tile shape; without it, some Mines grids took 17 s in emulation.

## Tests
In the ARM build and in a PC build with memory and arithmetic checks: every type of every puzzle (329) is made,
drawn, saved, loaded and solved; every puzzle is played with real keys, left and resumed; menus, custom types, damaged
saves, signals and idling; both builds draw the same (Mines' clock and Undead aside, see `play.py`).
`monkey` presses random keys in the checked build. `puzzles.pc walk` checks that every place can be reached,
and that neighbouring places are few presses apart. (On the device, Loopy's horizontal lines turned out to be 5 or
more presses away; now up and down stop at every row, `k1_walk`.)
