#!/bin/sh
# Recreate src/ from the stored doomgeneric source plus port/kindle1.patch.
set -eu
cd "$(dirname "$0")"
[ -e src ] && { echo "src/ already exists, leaving it alone" >&2; exit 1; }
tar xzf upstream/doomgeneric-e257a09.tar.gz
# its own git repo, so that "git diff > ../port/kindle1.patch" keeps working
cd src
git init -q
git add -A
git -c user.name=doomgeneric -c user.email=none commit -qm "doomgeneric e257a09"
git apply ../port/kindle1.patch
echo "src/ is ready"
