#!/bin/sh
# setup.sh check | try | install | uninstall - the homebrew launcher for Kindle 1 firmware 1.2
#   check      only look: is this the firmware the launcher was built for?
#   try        use it until the next reboot; changes nothing permanent
#   install    make it permanent (takes effect after a reboot)
#   uninstall  put Amazon's files back (takes effect after a reboot)
EB=${K1_EB:-/opt/amazon/ebook}
HERE=${K1_SRC:-/mnt/us/launcher}
HB=${K1_HOME:-/mnt/us/homebrew}
BK=$EB/homebrew-backup
TRY=/tmp/k1try
PREFS=prefs/com.amazon.ebook.booklet.home/com.amazon.ebook.booklet.home.prefs.default
LABEL=gui.app.menu.label.amazon_experimental.en

die() { echo "STOPPED: $1"; exit 1; }

same() { # MD5 FILE
    set -- $1 `md5sum "$2" 2>/dev/null`
    [ "$1" = "$2" ]
}

check() {
    BAD=0
    while read SUM FILE; do
        if same $SUM $EB/$FILE; then echo "ok        $FILE"; else echo "DIFFERENT $FILE"; BAD=1; fi
    done <<LIST
49810fe495be33ec2581532695dbb4e2 lib/framework-api.jar
b91aabdef16aa8548832eab770a0b6fd lib/framework-impl.jar
c3e2282f8a61598e93b649e9278aed71 booklet/Home.jar
1dff47cccc85c95c977ea96e8e376708 booklet/Experimental.jar
aba375f1e23e5d867e8d0ca7a29fffb3 bin/start.sh
80be91a8b97cd88a4d440168f49270ae prefs/com.amazon.ebook.booklet.home/com.amazon.ebook.booklet.home.prefs.default
LIST
    [ $BAD = 0 ] || die "this is not a stock firmware 1.2 interface, or the launcher is already on. Nothing was changed."
    [ -f $HERE/K1Launcher.jar ] || die "$HERE/K1Launcher.jar is missing"
    [ -f $HB/launch.sh ] && [ -f $HB/k1screen ] || die "$HB/launch.sh or k1screen is missing"
    pidof execserver > /dev/null && echo "ok        execserver is running" || echo "WARNING: execserver is not running"
}

relabel() { sed "s/^$LABEL = .*/$LABEL = Homebrew/" $1 > $2; }

case "$1" in
check)
    check
    echo "All good. Nothing was changed."
    ;;
try)
    check
    [ -d $TRY ] && die "already tried since the last reboot; reboot first"
    mkdir $TRY && cp $EB/booklet/*.jar $TRY/ && cp $HERE/K1Launcher.jar $TRY/ && rm $TRY/Experimental.jar \
        && relabel $EB/$PREFS /tmp/k1prefs && [ -s /tmp/k1prefs ] || { rm -rf $TRY; die "could not make the temporary copy"; }
    mount -o bind /tmp/k1prefs $EB/$PREFS || die "mount failed; reboot to clean up"
    mount -o bind $TRY $EB/booklet || die "mount failed; reboot to clean up"
    echo "Restarting the interface. Don't touch the Kindle until the Home screen is back (a minute or so)."
    sleep 3
    killall cvm                 # run_framework starts it again by itself
    ;;
install)
    check
    mkdir -p $BK || die "cannot write to $EB"
    cp $EB/booklet/Experimental.jar $BK/ && cp $EB/$PREFS $BK/prefs.default || die "backup failed"
    cmp $EB/booklet/Experimental.jar $BK/Experimental.jar && cmp $EB/$PREFS $BK/prefs.default || die "backup is not identical"
    relabel $BK/prefs.default $BK/prefs.new && [ -s $BK/prefs.new ] || die "could not make the new menu label"
    cp $HERE/K1Launcher.jar $EB/booklet/K1Launcher.jar && cmp $HERE/K1Launcher.jar $EB/booklet/K1Launcher.jar \
        || { rm -f $EB/booklet/K1Launcher.jar; die "copy failed (is /opt full?)"; }
    mv $BK/prefs.new $EB/$PREFS && rm $EB/booklet/Experimental.jar || die "not finished; run: sh setup.sh uninstall"
    sync
    echo "Installed. Reboot to use it."
    ;;
uninstall)
    [ -f $BK/Experimental.jar ] && [ -f $BK/prefs.default ] || die "no backup in $BK; is it installed?"
    cp $BK/Experimental.jar $EB/booklet/ && cp $BK/prefs.default $EB/$PREFS \
        && cmp $BK/Experimental.jar $EB/booklet/Experimental.jar && cmp $BK/prefs.default $EB/$PREFS || die "restore failed; the backup is still in $BK"
    rm -f $EB/booklet/K1Launcher.jar
    sync
    echo "Uninstalled. Reboot to finish."
    ;;
*)  echo "usage: sh setup.sh check | try | install | uninstall"; exit 2 ;;
esac
