# pc.sh WORKDIR: what the PC does in test.sh's "ssh" runs. Started by pcside.py, which made the interface k1usb.
S="$(cd "$(dirname "$0")" && pwd)"; cd "${1:?}" || exit 1
ok() { if [ "$2" = "$3" ]; then echo "PASS $1"; else echo "FAIL $1: '$2', not '$3'"; fi; }
printf '#!/bin/sh\necho ${K1PW:-fiona}\n' > ask.sh; chmod +x ask.sh
export SSH_ASKPASS="$PWD/ask.sh" SSH_ASKPASS_REQUIRE=force
O="-F none -o StrictHostKeyChecking=no -o UserKnownHostsFile=/dev/null -o ConnectTimeout=20 -o NumberOfPasswordPrompts=1 -o LogLevel=ERROR"
A=root@192.168.17.244; K="ssh $O $A"
python3 "$S/dhc.py" k1usb || { echo "FAIL no address from the Kindle"; exit 1; }
for n in 0 1 2 3 45 400 1001 1469 1470 1471 1472; do ping -c1 -W2 -s $n 192.168.17.244 >/dev/null && echo $n; done > pings
ok "ping with odd lengths" "$(wc -l < pings)" 11
ok "password login" "$($K id)" "uid=0(root) gid=0(root)"
ok "wrong password refused" "$(K1PW=nope $K id 2>&1 | grep -c denied)" 1
(sleep 1; printf 'tty; exit 7\n'; sleep 2) | $K -tt > tty.out; ok "terminal, exit status" "$? $(grep -c '^/dev/pts/' tty.out)" "7 1"
head -c 70001 /dev/urandom > blob
scp -O $O blob $A:/tmp/blob >/dev/null && scp -O -p $O $A:/tmp/blob blob2 >/dev/null
cmp blob blob2; ok "copy there and back" $? 0
[ -f idt ] || ssh-keygen -q -t ed25519 -N '' -f idt
$K 'cat > /tmp/root/.ssh/authorized_keys; chmod 600 /tmp/root/.ssh/authorized_keys' < idt.pub
ok "key login" "$(ssh $O -o BatchMode=yes -i idt $A 'echo yes')" yes
ok "session outlives netwatchd" "$($K 'sleep 5; echo alive')" alive
ok "and wancontrol" "$($K 'echo 43 > /proc/tcpreset; sleep 1; echo alive')" alive
ok "without our protection it is cut" "$($K 'umount /proc/tcpreset; killall -CONT netwatchd; sleep 5; echo alive' 2>/dev/null)" ""
$K 'killall -STOP netwatchd; mount -o bind /dev/null /proc/tcpreset'
# Asleep: the processor is off for 3 s, and meanwhile the PC sends something. The session has to go on afterwards.
ok "session survives sleep" "$(timeout 25 $K '(sleep 1; echo 1 > /sys/module/k1simhc/parameters/cpuoff; sleep 3; echo 0 > /sys/module/k1simhc/parameters/cpuoff) >/dev/null 2>&1 </dev/null &
    read x; echo $x' < <(sleep 2; echo awake; sleep 12))" awake
ok "thanks to missed_interrupt()" "$($K 'test `cat /sys/module/simether/parameters/missed` -ge 1 && echo yes')" yes
$K 'touch /tmp/done'
