#!/bin/bash
# Play Doom's three demos on the PC and ARM test builds; every frame must match.
# usage: test_demos.sh WORKDIR DOOM1.WAD
set -u
OUT="$(cd "$(dirname "$0")/../out" && pwd)"; W="$(realpath "$2")"
mkdir -p "$1" && cd "$1" || exit 1
for d in 1 2 3; do for a in pc arm; do (
    mkdir -p $a$d && cd $a$d || exit 1
    R=; [ $a = arm ] && R="qemu-arm -cpu pxa255"
    timeout 100 $R "$OUT/test_$a" -iwad "$W" -nogui -mb 16 -timedemo demo$d > log 2> err
    echo $? > status
) & done; done; wait
bad=0
for d in 1 2 3; do
    for a in pc arm; do grep '^H' $a$d/log > $a$d/frames; done
    n=$(wc -l < pc$d/frames); m=$(wc -l < arm$d/frames)
    if [ "$n" -gt 100 ] && cmp pc$d/frames arm$d/frames; then r=identical; else r=FAIL; bad=1; fi
    echo "demo$d: $r, pc $n frames (exit $(cat pc$d/status)), arm $m frames (exit $(cat arm$d/status)), $(cut -d' ' -f3 pc$d/frames | sort -u | wc -l) distinct"
done
exit $bad
