# ui.sh WORKDIR PROGRAM: play through the screens in a private network namespace; pictures go to WORKDIR/shots
W=${1:?}; cd "$W" || exit 1; export SIM_ROOT="$PWD/root"; mkdir -p root/dev/fb root/dev/misc shots
rm -f "${W:?}"/shots/*.pgm "${W:?}/root/dev/misc/keyboard"
head -c 120000 /dev/zero > root/dev/fb/0; mkfifo root/dev/misc/keyboard; exec 3<>root/dev/misc/keyboard; echo 0 > vbus
A="192.168.17.244 192.168.17.201"; ok() { [ "$2" = "$3" ] && echo "PASS $1" || echo "FAIL $1: $2, not $3"; }
"$2" $A 2>ui.err & p=$!
sleep 1.5; echo 1 > vbus; sleep 1.5; ip link add usb0 type dummy; ip link set usb0 up; sleep 1.5
printf '\133\333' >&3; sleep 1.5; kill -0 $p 2>/dev/null; ok "waits until the cable is out" $? 0; echo 0 > vbus
wait $p; ok "Back turns off" $? 0; ok "screens" "$(ls shots | wc -l)" 4
printf '\034\234' >&3; "$2" $A 2>>ui.err; ok "Enter leaves on" $? 10; ok "drawing errors" "$(grep -cE 'BAD|ERROR|runtime' ui.err)" 0
