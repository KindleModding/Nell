#!/bin/sh
# connect.sh [SSH ARGUMENTS] - on the computer (Linux or WSL), after each time the Kindle is plugged in or attached:
# give its network connection this computer's address, then log in. WSL makes a new, empty connection every time.
KINDLE=192.168.17.244 PC=192.168.17.201 MAC=02:4b:31:00:00:02
n=0
until NAME=$(ip -o link | grep -i "$MAC" | sed 's/^[0-9]*: \([^:@]*\).*/\1/') && [ -n "$NAME" ]; do
    [ $n = 0 ] && echo "Waiting for the Kindle (USB Network on, cable in; in WSL: usbipd attach)..."
    n=$((n + 1)); [ $n -gt 60 ] && { echo "It didn't appear."; exit 1; }
    sleep 1
done
if ! ip -o addr show dev "$NAME" up | grep -q "$PC/"; then
    echo "Setting up $NAME (needs sudo)"
    sudo ip addr replace $PC/24 dev "$NAME" && sudo ip link set "$NAME" up || exit 1
fi
exec ssh root@$KINDLE "$@"
