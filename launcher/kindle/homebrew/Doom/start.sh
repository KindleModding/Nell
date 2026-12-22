cd /mnt/us/doom || exit 1
cat doom > /dev/null        # load it from flash first (possible fix for first-run crashes)
./doom
