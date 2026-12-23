#!/bin/sh
# setup.sh check | try | install | uninstall - the homebrew launcher for Kindle 1 firmware 1.2
#   check      only look: is this the firmware the launcher was built for?
#   try        use it until the next reboot; changes nothing permanent
#   install    make it permanent (takes effect after a reboot)
#   uninstall  remove it (takes effect after a reboot)
# It only adds K1Launcher.jar; none of Amazon's files are changed.
EB=${K1_EB:-/opt/amazon/ebook}
HERE=${K1_SRC:-/mnt/us/launcher}
HB=${K1_HOME:-/mnt/us/homebrew}
JAR=$EB/booklet/K1Launcher.jar
STARTS=$EB/homebrew-starts  # the launcher's count of startups that failed
BK=$EB/homebrew-backup      # made by the first version, which did replace two files
TRY=/tmp/k1try
PREFS=prefs/com.amazon.ebook.booklet.home/com.amazon.ebook.booklet.home.prefs.default
SHADOW=${K1_SHADOW:-/etc/shadow}  # /etc is a symlink to the writable /opt/etc
SHBK=$SHADOW.k1save               # root's line as it was before we touched it
# The original Kindle 1 root password, "fiona" (MD5 crypt, empty salt). Restores plain
# serial-console login instead of the per-device "fionaNNNN" that the factory S15rpinit
# script derives from the serial number on first boot. Single-quoted: $1$$ is literal.
FIONA_LINE='root:$1$$QX/yqQDz/agb5VpB/24HY.:10933:0:99999:7:::'

die() { echo "STOPPED: $1"; exit 1; }

set_fiona_pw() { # set root's password to "fiona", saving the current root line once
    [ -f $SHBK ] || grep '^root:' $SHADOW 2>/dev/null > $SHBK   # empty file if there was none
    { echo "$FIONA_LINE"; grep -v '^root:' $SHADOW 2>/dev/null; } > $SHADOW.k1new
    mv $SHADOW.k1new $SHADOW || { rm -f $SHADOW.k1new; return 1; }
    chmod 600 $SHADOW 2>/dev/null
    echo "Root password set to \"fiona\" for serial-console login."
}

restore_shadow() { # undo set_fiona_pw: put root's line back the way it was
    [ -f $SHBK ] || return 0
    if [ -s $SHBK ]; then { cat $SHBK; grep -v '^root:' $SHADOW 2>/dev/null; } > $SHADOW.k1new
    else grep -v '^root:' $SHADOW 2>/dev/null > $SHADOW.k1new; fi
    mv $SHADOW.k1new $SHADOW && chmod 600 $SHADOW 2>/dev/null
    rm -f $SHBK
    echo "Restored root's password to what it was before the launcher was installed."
}

same() { # MD5 FILE
    set -- $1 `md5sum "$2" 2>/dev/null`
    [ "$1" = "$2" ]
}

old() { [ -f $BK/Experimental.jar ] && [ -f $BK/prefs.default ]; }

undo_old() { # put back what the first version replaced
    cp $BK/Experimental.jar $EB/booklet/ && cp $BK/prefs.default $EB/$PREFS \
        && cmp $BK/Experimental.jar $EB/booklet/Experimental.jar && cmp $BK/prefs.default $EB/$PREFS \
        || die "restore failed; the backup is still in $BK"
    rm -f $JAR
    sync
    rm -r $BK
    echo "Removed the first version of the launcher; the Experimental page is back."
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
    [ $BAD = 0 ] || die "this is not a stock firmware 1.2 interface. Nothing was changed."
    [ -f $HERE/K1Launcher.jar ] || die "$HERE/K1Launcher.jar is missing"
    [ -f $HB/launch.sh ] && [ -f $HB/k1screen ] || die "$HB/launch.sh or k1screen is missing"
    pidof execserver > /dev/null && echo "ok        execserver is running" || echo "WARNING: execserver is not running"
}

case "$1" in
check)
    old && die "the first version of the launcher is installed; 'install' replaces it"
    check
    echo "All good. Nothing was changed."
    ;;
try)
    old && die "the first version of the launcher is installed; run 'uninstall' and reboot first"
    check
    [ -d $TRY ] && die "already tried since the last reboot; reboot first"
    mkdir $TRY && cp $EB/booklet/*.jar $TRY/ && cp $HERE/K1Launcher.jar $TRY/ && cmp $HERE/K1Launcher.jar $TRY/K1Launcher.jar \
        || { rm -rf $TRY; die "could not make the temporary copy"; }
    mount -o bind $TRY $EB/booklet || die "mount failed; reboot to clean up"
    echo "Restarting the interface. Don't touch the Kindle until the Home screen is back (a minute or so)."
    sleep 3
    killall cvm                 # run_framework starts it again by itself
    ;;
install)
    [ -d $TRY ] && die "'try' is active; reboot first"
    old && undo_old
    check
    rm -f $STARTS
    cp $HERE/K1Launcher.jar $JAR.new && cmp $HERE/K1Launcher.jar $JAR.new && mv $JAR.new $JAR \
        || { rm -f $JAR.new; die "copy failed (is /opt full?)"; }
    set_fiona_pw || die "the launcher is installed, but setting the root password failed"
    sync
    echo "Installed. Reboot to use it."
    ;;
uninstall)
    [ -d $TRY ] && die "'try' is active; reboot first"
    if old; then undo_old; restore_shadow
    else
        [ -f $JAR ] || die "it is not installed"
        rm $JAR; rm -f $STARTS
        restore_shadow
        sync
    fi
    echo "Uninstalled. Reboot to finish."
    ;;
*)  echo "usage: sh setup.sh check | try | install | uninstall"; exit 2 ;;
esac
