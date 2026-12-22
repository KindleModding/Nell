#!/bin/sh
# launch.sh NAME - run homebrew/NAME/start.sh with the Kindle's interface paused.
# Started by the launcher through execserver; also works from the serial console.
# If the interface is ever left paused:  killall -CONT cvm
HERE=${K1_HOME:-/mnt/us/homebrew}
UI=${K1_UI:-cvm}
SAVE=/tmp/k1screen.$$
LOG=$HERE/last-run.log

# Don't keep execserver's network sockets open in our programs.
exec 3>&- 4>&- 5>&- </dev/null

APP="$HERE/$1"
[ -n "$1" ] && [ -f "$APP/start.sh" ] || exit 127

trap : 2
trap 'killall -CONT $UI; rm -f $SAVE' 0

sleep 3                             # let the "Starting" screen finish drawing
killall -STOP $UI
"$HERE/k1screen" save $SAVE
cd "$APP"
sh ./start.sh > "$LOG" 2>&1
RET=$?
echo "exit status $RET" >> "$LOG"
sleep 1
"$HERE/k1screen" restore $SAVE      # also throws away leftover key presses
exit $RET
