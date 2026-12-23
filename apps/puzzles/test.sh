#!/bin/sh
# Build and test the puzzles without the Kindle, about a minute. test.sh [WORKDIR]; logs and pictures stay there.
set -eu
cd "$(dirname "$0")"
W="${1:-$PWD/out/test}"; mkdir -p "$W"
./build.sh test > out/build.log 2>&1 || { tail out/build.log; exit 1; }
IDS=$(sed -n 's/^{ &\([a-z]*\),.*/\1/p' port/games.c)
{
    for i in 1 2 3 4 5 6 7 8; do echo "monkey:$i"; done
    for b in sim pc; do
        echo "session:$b"; echo "stop:$b"; echo "idle:$b"
        echo "$IDS" | xargs -n 4 | tr ' ' ',' | sed "s/^/pics:$b:/"
        for k in 0 1 2; do echo "types:$b:mines-$k"; echo "types:$b:loopy-$k"; echo "types:$b:solo-$k"; done
        for g in $IDS; do case $g in mines|loopy|solo) ;; *) for k in 0 1 2; do echo $g-$k; done;; esac; done | xargs -n 28 | tr ' ' ',' | sed "s/^/types:$b:/"
    done
} > "$W/parts"
rm -f "${W:?}/results"
xargs -P 14 -I{} sh -c 'l="$0/$(echo "$1" | cut -c1-60 | tr ":," "__").log"; python3 port/sim/play.py "$0" "$1" > "$l" 2>&1 || echo "FAIL $1: stopped, see $l" >> "$l"; tail -n 1 "$l" >> "$0/results"' "$W" {} < "$W/parts"
python3 port/sim/play.py "$W" same >> "$W/results"
for g in loopy mines; do ./out/puzzles.pc walk $g 0 1 > "$W/walk.log" 2>&1 && echo "PASS walk $g" || echo "FAIL walk $g"; done >> "$W/results"
grep -v ^PASS "$W/results" | cut -c1-600 || true
[ "$(grep -c ^PASS "$W/results")" = $(($(wc -l < "$W/parts") + 3)) ] && echo "ALL PASS ($(wc -l < "$W/results") parts)" || { echo "SOME TESTS FAILED"; exit 1; }
