#!/bin/sh
# Build and test NetHack without the Kindle. test.sh [WORKDIR]; logs and pictures stay there.
set -eu
cd "$(dirname "$0")"
W="${1:-$PWD/out/test}"; mkdir -p "$W"
./build.sh test
ln -sf nethack out/pc/nethack.pc
PARTS="start options save wizard random1 random2 random3 random4"
for t in $PARTS; do
    (s=$(date +%s); python3 port/sim/play.py "$W" $t > "$W/$t.log" 2>&1 || echo "FAIL $t (see $W/$t.log)" >> "$W/$t.log") &
done
wait
cd "$W"; for t in $PARTS; do tail -n 1 $t.log; done
for t in $PARTS; do if grep -q FAIL $t.log; then echo "SOME TESTS FAILED"; exit 1; fi; done
echo "ALL PASS"
