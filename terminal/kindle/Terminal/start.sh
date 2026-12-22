# The folder and shell can be changed on the last line.
cat term > /dev/null        # load it from flash first (possible fix for first-run crashes)
TERM=vt100
PATH=/usr/local/bin:/bin:/usr/bin:/usr/sbin:/sbin
HOME=/mnt/us
PS1='\w \$ '
PAGER=/bin/more
EDITOR=/bin/vi
ENV="`pwd`/shellrc"         # commands the shell runs first
BEEP=on                     # off: only the note on the screen
export BEEP TERM PATH HOME PS1 PAGER EDITOR ENV
exec ./term /mnt/us /bin/sh
