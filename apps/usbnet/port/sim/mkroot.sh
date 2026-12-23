#!/bin/bash
# mkroot.sh FIRMWARE OUT.ext2 INITSCRIPT FILE...: small root filesystem from the Kindle's own programs; files go to /t
set -eu
F=${1:?} out=${2:?} init=${3:?}; shift 3
R=$(mktemp -d); trap 'rm -rf "${R:?}"' EXIT
mkdir -p "$R"/{proc,sys,dev,tmp,etc,mnt/us,opt,var/run,t} "$R/usr/sbin"
cp -a "$F"/rootfs/{bin,sbin,lib} "$R/"; cp -a "$F/rootfs/usr/bin" "$R/usr/"
rm -f "${R:?}"/sbin/{mkfs.ext3,tune2fs,rchkdsk,fformat,notify}
cp "$init" "$R/linuxrc"; chmod 755 "$R/linuxrc"
for f in "$@"; do cp -a "$f" "$R/t/"; done
sz=$(( $(du -sk "$R" | cut -f1) + 2500 ))
printf 'mknod %s/dev/console c 5 1; mknod %s/dev/null c 1 3; chown -R 0:0 %s; mke2fs -q -F -t ext2 -O none -I 128 -b 1024 -d %s "%s" %s\n' \
    "$R" "$R" "$R" "$R" "$out" "$sz" > "$out.sh"
rm -f "${out:?}"; fakeroot sh "$out.sh" 2>/dev/null; rm -f "${out:?}.sh"
