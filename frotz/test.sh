#!/bin/sh
# Build and test Frotz without the Kindle. test.sh [WORKDIR]; pictures of every screen stay there.
set -eu
cd "$(dirname "$0")"
W="${1:-$PWD/out/test}"; mkdir -p "$W"
./build.sh test
for t in zork1 zork2 zork3 compliance keys timed cursor games; do
    (python3 port/sim/play.py "$W" $t > "$W/$t.log" 2>&1 || echo "FAIL $t (see $W/$t.log)" >> "$W/$t.log") &
done
wait
cd "$W"; tail -qn 1 zork1.log zork2.log zork3.log compliance.log keys.log timed.log cursor.log games.log
if grep -q FAIL ./*.log; then echo "SOME TESTS FAILED"; exit 1; fi
echo "ALL PASS"
