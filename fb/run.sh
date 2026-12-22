#!/bin/sh
# run.sh PROGRAM [ARGS] - run a program with the Kindle's interface paused, so
# the two don't fight over the keyboard and screen. Unpauses it afterwards.
# If this is ever killed part way:  killall -CONT cvm

if [ $# -eq 0 ]; then
    echo "usage: sh run.sh PROGRAM [ARGS]"
    exit 2
fi

PROG=$1
shift
case $PROG in
    */*) ;;
    *) PROG=./$PROG ;;
esac
if [ ! -f "$PROG" ]; then
    echo "$PROG: not found"
    exit 1
fi

# Load the program from flash first (possible fix for first-run crashes).
cat "$PROG" > /dev/null

# Ctrl-C should end the program but not this script, which must still unpause.
trap : 2
trap 'killall -CONT cvm' 0

echo "pausing the interface; don't press anything yet"
sleep 3                     # let any screen update finish first
killall -STOP cvm
"$PROG" "$@"
RET=$?
sleep 1
echo "unpausing the interface"
exit $RET
