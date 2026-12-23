# USB Network: log in to the Kindle over its USB cable with ssh.
# If your own network uses 192.168.17.x, change both addresses here (same first three numbers).
KINDLE=192.168.17.244
PC=192.168.17.201
MODULE_OPTIONS=""       # "fix=0" leaves Amazon's USB driver as it is (only for testing)

R=/tmp/usbnet           # everything runs from memory, so that /mnt/us stays free
HERE=`pwd`
PATH=/usr/local/bin:/bin:/usr/bin:/usr/sbin:/sbin; export PATH
loaded() { grep -q "^$1 " /proc/modules; }

# Amazon's netwatchd cuts every network connection after 100 s without cellular data, through /proc/tcpreset.
# wancontrol uses that switch too. While we are on, netwatchd is paused and the switch does nothing.
protect() {
    killall -STOP netwatchd 2>/dev/null
    grep -q ' /proc/tcpreset ' /proc/mounts || mount -o bind /dev/null /proc/tcpreset
}
unprotect() {
    if grep -q ' /proc/tcpreset ' /proc/mounts; then umount /proc/tcpreset; fi
    killall -CONT netwatchd 2>/dev/null
}

turn_off() {
    killall dropbear 2>/dev/null
    [ -f $R/dhcp.pid ] && kill `cat $R/dhcp.pid`
    sleep 1
    ifconfig usb0 down
    unprotect
    if loaded k1ether; then rmmod k1ether || return 1; fi
    cp $R/log "$HERE/last-log.txt" 2>/dev/null
    rm -rf /tmp/usbnet
    loaded g_file_storage || sh /etc/rc.d/init.d/usb start      # the drive again, as at startup
}

turn_on() {
    mkdir -p $R /tmp/root/.ssh || return 1
    chmod 700 $R /tmp/root /tmp/root/.ssh
    cp dropbear usbnet $R/ || return 1
    chmod 755 $R/dropbear $R/usbnet
    ln -sf dropbear $R/scp; ln -sf dropbear $R/dropbearkey
    # The Kindle's own key is made once and kept, so that computers recognize it.
    if [ ! -s hostkey ]; then
        $R/dropbearkey -t ed25519 -f $R/hostkey || return 1
        cp $R/hostkey hostkey; sync
    fi
    cp hostkey $R/hostkey; chmod 600 $R/hostkey
    # Optional: public keys that may log in without the password
    if [ -f authorized_keys ]; then
        cp authorized_keys /tmp/root/.ssh/; chmod 600 /tmp/root/.ssh/authorized_keys
    fi
    if loaded g_file_storage; then rmmod g_file_storage || return 1; fi
    insmod ./k1ether.ko $MODULE_OPTIONS || return 1
    protect || echo "ssh sessions may be cut off after 100 s"
    ifconfig usb0 $KINDLE netmask 255.255.255.0 up || return 1
    cd /
    $R/usbnet dhcp $KINDLE $PC </dev/null >>$R/log 2>&1 &
    echo $! > $R/dhcp.pid
    $R/dropbear -F -E -r $R/hostkey -p $KINDLE:22 </dev/null >>$R/log 2>&1 &
    cd "$HERE"
    sleep 1
}

if loaded k1ether; then
    echo "already on"
elif ! turn_on; then
    echo "could not turn the network on:"; dmesg | tail -5
    turn_off
    exit 1
fi
$R/usbnet $KINDLE $PC
if [ $? = 10 ]; then
    echo "left on"
else
    turn_off && echo "turned off"
fi
