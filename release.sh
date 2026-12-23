#!/bin/sh
# release.sh - pack the files for a GitHub release into dist/: the installer, the uninstaller and one zip per
# program, to be unzipped onto the Kindle drive. Builds nothing: it packs the files in the kindle/ folders exactly as
# committed, because those are the ones tried on a device.
# Names carry no version, so that .../releases/latest/download/NAME.zip keeps working. Upload all of them every time.
set -eu
cd "$(dirname "$0")"
[ -z "$(git status --porcelain -- apps/*/kindle launcher/kindle)" ] || { echo "uncommitted changes in a kindle/ folder: commit or undo them first" >&2; exit 1; }
rm -rf ./dist; mkdir dist
python3 -I - <<'P'
import subprocess, zipfile
APPS = {"doom": "Doom", "frotz": "Frotz", "nethack": "NetHack", "puzzles": "Puzzles", "terminal": "Terminal", "usbnet": "USB-Network"}
git = lambda *a: subprocess.run(["git", *a], check=True, capture_output=True).stdout
for app, name in APPS.items():
    top = f"apps/{app}/kindle/"
    files = [f[len(top):] for f in git("ls-tree", "-r", "-z", "--name-only", "HEAD", top).decode().split("\0") if f]
    with zipfile.ZipFile(f"dist/{name}.zip", "w", zipfile.ZIP_DEFLATED, compresslevel=9) as z:
        for f in files:
            # Doom's folder looks like the whole drive; the others hold what goes into homebrew/
            info = zipfile.ZipInfo(f if app == "doom" else "homebrew/" + f, (2026, 1, 1, 0, 0, 0))
            info.external_attr = 0o644 << 16
            info.compress_type = zipfile.ZIP_DEFLATED
            z.writestr(info, git("cat-file", "blob", f"HEAD:{top}{f}"))
P
cp launcher/kindle/Update_homebrew_install.bin launcher/kindle/Update_homebrew_uninstall.bin dist/
(cd dist && sha256sum -- * > SHA256SUMS)
ls -l dist
