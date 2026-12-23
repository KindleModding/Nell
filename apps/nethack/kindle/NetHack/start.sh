cat nethack nhdat > /dev/null       # load them from flash first (possible fix for first-run crashes)
[ -d save ] || mkdir save
for f in 0*.0; do                   # a game that was cut off: make a saved game of it
    [ -f "$f" ] && ./recover "${f%.0}"
done
NETHACKOPTIONS=@options.txt; export NETHACKOPTIONS
exec ./nethack
