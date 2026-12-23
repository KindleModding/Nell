# Frotz on the Kindle 1

Plays text adventures (Z-machine versions 1-5, 7 and 8) with book-like text. Based on
[Frotz](https://gitlab.com/DavidGriffith/frotz) 2.55 (GPL 2). Comes with Zork I, II and III, which
Microsoft released under the MIT licence (github.com/historicalsource, `COMPILED/*.z3`).
Confirmed on the device (2026-12-22): list of games, wheel, text sizes, typing, Sym, saving and restoring.
Left idle, the sleep screen doesn't appear and Frotz still responds; it appears on return to the Kindle's
own software (which is paused while a program runs). So leave the game when done: battery use while idle in
a program hasn't been measured.

## Install and play
Download [Frotz.zip](../../../../releases/latest/download/Frotz.zip) and unzip it onto the Kindle drive
(needs the [launcher](../../README.md)).
More games go in `homebrew/Frotz/games`: `.z3`, `.z5`, `.z8`, `.zblorb` and so on, for example from
ifdb.org. Saved games are in `homebrew/Frotz/saves/GAME/`. Alt + H shows the keys while playing.

## Files
| | |
|---|---|
| `kindle/Frotz/` | exactly what goes on the device |
| `build.sh` | unpacks `upstream/` + `port/kindle1.patch` into `src/` if missing, builds `kindle/Frotz/frotz` |
| `test.sh` | builds and runs every emulated check, ~15 s; pictures of each screen in `out/test/` |
| `port/kindle.c` | screen, keys, files, list of games |
| `port/kindle1.patch` | two fixes to Frotz: a pixel width used as a string index, and a read past an array |
| `port/sim/` | fake e-ink panel, scripted keyboard (`session.py`), the tests (`play.py`) |
| `../../lib/k1text.*`, `k1key.*`, `k1dir.*` | text, keyboard and folder code meant for other ports too |

After changing `src/`, regenerate the patch; `src/` is not in git.

## Design, and why
- Everything is drawn in memory. Only when a key is needed is memory compared with what the screen
  last showed, and the changed rectangle updated. Letters typed during an update appear together.
- The cursor hides while you type and returns after 2 s: on the device it left a ghost between all letters.
- The list of games marks the choice with a small arrow; a black bar left bars of ghost on the device.
- Pure black and white: any gray doubles the update time.
- When more than a third of the screen's height changes, it does a full refresh (~1.1 s, flashes, no ghosts).
  A setting to do that less often was tried on the device: unplayable because of ghosts, so removed.
- Partial updates reach 8 to 16 rows past what changed; see "Screen" in `../../docs/screen-and-keys.md`.
- All fonts of one size share a line height and a fixed-cell width, because Frotz's core mixes
  them when it computes columns. Sizes: 72, 57 or 48 columns; Aa in the list of games.
- Leaving a game restarts the program, which then shows the list: the core can't be run twice.
- No pictures, sound, colour or Font 3 (Beyond Zork's map falls back to letters); version 6 is refused.

## Tests
The three Zorks must give the same transcript as Frotz's plain PC version with the same commands and
random numbers. Praxix must pass; strictz and TerpEtude must run. Every picture must be the
same from the ARM build and a PC build with memory and arithmetic checks.
