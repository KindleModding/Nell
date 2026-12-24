# Simon Tatham's Puzzles on the first Kindle

All 40 puzzles of [Simon Tatham's Portable Puzzle Collection](https://www.chiark.greenend.org.uk/~sgtatham/puzzles/)
(version 20261129) in one program, with its own interface for the e-ink screen and the keyboard.

## Install and play
Download [Puzzles.zip](../../../../releases/latest/download/Puzzles.zip) and unzip it onto the Kindle drive (needs [Nell's launcher](../../README.md)).

| Key | |
|---|---|
| W A S D, wheel | move; the wheel moves left and right with Shift |
| Enter, wheel click / Space | the puzzle's two actions; the bottom of the screen says which |
| Digits | write a number where the puzzle has them |
| Previous / Next page | undo / redo, also back to the puzzle before "New puzzle" |
| Sym | menu: new puzzle, type (size and difficulty), restart, solution, how to play, preferences |
| Aa | clean the screen |
| Back | save and return to the list; from the list, leave |

Every puzzle keeps its own game in `save/`. It also saves after a minute without a key, and leaves after ten more, so that the Kindle can sleep.
Loopy and some grids of Mines need a mouse in the original; here they have a cursor too.
In those, `.` steps through the nearest places, for the few that the direction keys can't reach.

## Files
| File | |
|---|---|
| `kindle/Puzzles/` | what goes on the device; `puzzles` and `license.txt` are built |
| `build.sh` | unpacks `upstream/` + `port/fixes.patch` into `src/` if missing, and builds |
| `test.sh` | builds everything and runs all tests on the PC, about a minute |
| `port/games.c` | per puzzle: name, rules, keys, and how each color looks in black and white |
| `port/main.c` | list, menus, keys, saving, making puzzles in a second process |
| `port/gfx.c`, `gfx.h` | drawing; patterns instead of colors |
| `port/k1midend.c`, `k1loopy.c`, `k1mines.c`, `k1grid.c` | include the original file and add what the Kindle needs |
| `port/armlib.c`, `mathconf.h` | fast division; settings for uClibc's math source |
| `port/cluefont.c` | made by `genfont.py`: numbers in 17 sizes |
| `port/sim/play.py` | the tests |

`src/` is not in git. The patch fixes two bugs in the original: Backspace on Guess's marks read beyond an array, and a shift by a negative amount in Mines' generator (harmless).

## Design, and why
- Puzzles draw color numbers into a canvas; each color becomes white, black or a pattern (`inks` in `games.c`). Numbers in "error red" are white on black.
- No animations: a screen update takes half a second. Several quick keys cost one update.
- One kind of cursor for all: a frame, from the start (`PUZZLES_SHOW_CURSOR`).
- Fast screen updates, and a full one only once much black has turned white, because that is what leaves ghosts.
- A new puzzle is made in a child process, so that Back can stop it. Slowest standard types in emulation: about 2 s; Solo 3x3 Unreasonable took 2-3 s on the Kindle. Large custom ones can take much longer.
- `k1grid.c` remembers the center of each tile shape; without it, some Mines grids took 17 s in emulation.

## Tests
In the ARM build and in a PC build with memory and arithmetic checks: every type of every puzzle (329) is made, drawn, saved, loaded and solved; every puzzle is played with real keys, left and resumed; menus, custom types, damaged saves, signals and idling; both builds draw the same (Mines' clock and Undead aside, see `play.py`).

`monkey` presses random keys in the checked build. `puzzles.pc walk` checks that every place can be reached, and that neighboring places are few presses apart.

On a real Kindle, Solo, Map, Flood, Same Game, Mines and Loopy have been played. The others have only been tested in emulation.
