# Terminal for the Kindle 1

A shell on the Kindle's own screen and keyboard: Home > Menu > Homebrew > Terminal.
Status 2026-12-22: works on the device (root, typing, history, looking back, `top`, `vi`, symbols, letter
sizes, leaving), with almost no ghosting.
The beep, its note on the screen and the command name in the "Still running" question work there too.

It starts as root without a password: the password is only checked by `login` and `su`, and Amazon's
`execserver`, which starts our programs, runs as root (`id` on the device says `uid=0(root)`).
So anyone holding the Kindle gets a root shell, and a wrong command can damage the system.

## Install
Download [Terminal.zip](../../../../releases/latest/download/Terminal.zip) and unzip it onto the Kindle drive
(needs the [launcher](../../README.md)).
Leave the terminal before connecting USB. `start.sh` sets the folder, shell and prompt; `shellrc` holds aliases.

## Keys
| | |
|---|---|
| Alt + letter | Ctrl + letter; Alt + C stops a program |
| Alt + space, Alt + 1 | Tab, Esc |
| Alt + `.` `/` `@` | `-` `\|` `'` |
| Shift + `.` `/` `@` | `,` `?` `"` |
| Sym, then a key | all other symbols; the panel also lists these keys |
| Wheel, Alt + wheel | up/down (earlier commands), left/right |
| Shift or Alt + Backspace | erase the line, the last word |
| Page buttons | read text that scrolled away (about 2000 lines) |
| Aa, Shift + Aa | letter size (84, 74, 59 or 49 columns), clean the screen |
| Back, Home | leave; asks first if a program is running in front |

Alt and Shift can be held, or tapped first.

## Good to know
- The Kindle can't go to sleep while the terminal is open. Leave it with Back to save the battery.
- Programs started with `&` can keep running after you leave.
- Don't start Doom, Frotz or NetHack from it: both would read the same keyboard.
- The Kindle's `cat` needs Ctrl + D twice (BusyBox 1.01; the same on any terminal).
- Beeps are played on the speaker at the Kindle's own volume, and noted on the screen. `BEEP=off` in `start.sh` silences them.
- " beep " in the top right corner: the program beeped, or `vi` flashed the screen. It goes away with the next key.
  In `vi`, press Alt + 1 (Esc) twice: the note tells you that you are out of insert mode.
- `vi` started without a file name can't save with `:wq` ("(null)" 1L, -1C). Use `:w NAME`, or `:q!` to leave.
- No colours, and programs see a `vt100`.

## How it works
- `port/vt.c` interprets the program's output (VT100 plus common Linux console and xterm commands), keeps
  earlier lines and wraps them again when the letter size changes.
- `port/term.c` runs the shell on a pseudo-terminal, translates keys and updates the screen.
- Few updates: output is shown after 40 ms of silence, or once a second when a program never stops.
- No line-by-line scrolling: when the screen is full, the view jumps and leaves room below (`move_view`).
- Partial updates, until much black has turned white (which is what leaves ghosts); then a full one.
- The cursor hides while typing and comes back after 2 s.

## Build and test
`./build.sh` builds `kindle/Terminal/term`. `./test.sh` (~45 s) builds and tests everything:
`compare.py` sends random output to `vt.c` and to tmux and compares the screens; `play.py` runs `start.sh`
with the Kindle's own shell, `vi`, `more` and `top` from the firmware, a pretend screen and pretend keys,
both as the ARM program and as a PC build with memory checks. Pictures land in `out/test/`.
Emulation can't show ghosting or real speed.
