#!/bin/bash
# Build and test the terminal without the Kindle. test.sh [WORKDIR]; pictures of the screens stay there.
# Needs qemu's ARM support in the system (binfmt), bwrap, tmux, and ../../extracted (the firmware).
set -eu
cd "$(dirname "$0")"
W="${1:-$PWD/out/test}"; mkdir -p "${W:?}"; W="$(cd "$W" && pwd)"
if [ "$W" = / ] || [ "$W" = "$HOME" ]; then echo "refusing to use $W as the test folder" >&2; exit 1; fi
rm -f "${W:?}"/*.log
[ -d "$W/root" ] || { FW=../../extracted/fw; mkdir "$W/root"; cp -a $FW/rootfs/. "$W/root/"; rm -r "${W:?}/root/opt"; cp -a $FW/opt "$W/root/opt"; }
./build.sh test
python3 port/sim/compare.py out/vtcheck "$W/compare" 300 > "$W/compare.log" 2>&1 &
for b in sim pc; do for t in shell view programs cursor broken beep native rand; do
    (python3 port/sim/play.py "$W" $t $b > "$W/$t.$b.log" 2>&1 || echo "FAIL $t $b (see $W/$t.$b.log)" >> "$W/$t.$b.log") &
done; done
wait
tail -qn 1 "$W"/*.log
if grep -qE 'FAIL|Traceback' "$W"/*.log; then echo "SOME TESTS FAILED"; exit 1; fi
echo "ALL PASS"
