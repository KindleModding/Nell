cat puzzles > /dev/null           # load it from flash first (possible fix for first-run crashes)
[ -d save ] || mkdir save
exec ./puzzles
