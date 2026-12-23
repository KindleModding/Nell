#!/bin/sh
# update/build.sh - make the packages that install and remove the launcher over USB, with KindleTool.
# Payload names must not end in .sh or .ffs: KindleTool marks those as scripts to run.
set -eu
U="$(cd "$(dirname "$0")" && pwd)"; K="$U/../kindle"; T="$(mktemp -d)"; trap 'rm -rf "$T"' EXIT
pack() { # NAME MIN MAX
  cp "$U/$1.ffs" "$T/$1/"; cp "$K/setup.sh" "$T/$1/files/setup"
  # Offered if MIN <= installed version < MAX. 299870016 is firmware 1.2 (016-KU3-029987), 299870020 is 1.2.1,
  # which only adds certificates and a version file.
  # The Kindle may rename the file to Update_MIN_MAX.bin, so the two packages differ in MIN.
  (cd "$T/$1" && kindletool create ota -d k1 -s $2 -t $3 "$1.ffs" files "$T/Update_homebrew_$1.bin") < "$U/$1.ffs" > /dev/null
  mv "$T/Update_homebrew_$1.bin" "$K/"
}
mkdir -p "$T/install/files" "$T/uninstall/files"
cp "$K/K1Launcher.jar" "$K/homebrew/k1screen" "$T/install/files/"; cp "$K/homebrew/launch.sh" "$T/install/files/launch.txt"
pack install 299870016 299870021; pack uninstall 299870015 299870021; ls -l "$K"/Update_*
