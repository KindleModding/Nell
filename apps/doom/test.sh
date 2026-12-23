#!/bin/sh
# Build everything and run all checks in emulation (about 80 seconds).
# usage: test.sh [WORKDIR]     needs qemu-arm; logs and screenshots stay in WORKDIR
HERE="$(cd "$(dirname "$0")" && pwd)"
T="${1:-$(mktemp -d)}"; mkdir -p "$T"; T="$(cd "$T" && pwd)"
WAD="$HERE/kindle/doom/doom1.wad"
"$HERE/build.sh" test || exit 1
bash "$HERE/port/test_demos.sh" "$T/demos" "$WAD" > "$T/demos.out" 2>&1 & a=$!
python3 "$HERE/port/sim/play.py" "$T" "$HERE/out/doom_sim" "$WAD" play > "$T/play.out" 2>&1 & b=$!
python3 "$HERE/port/sim/play.py" "$T" "$HERE/out/doom_sim" "$WAD" save > "$T/save.out" 2>&1 & c=$!
r=0; for p in $a $b $c; do wait $p || r=1; done
cat "$T/demos.out"; echo "play: $(tail -1 "$T/play.out")"; echo "save: $(tail -1 "$T/save.out")"
[ $r = 0 ] && echo "ALL PASSED ($T)" || echo "FAILED, see $T"
exit $r
