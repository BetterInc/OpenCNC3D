#!/bin/sh
# Make the Windows download: the programs in one zip, with no game data in it.
#
#   tools/win/package.sh     -> dist/win/OpenCNC3D-<version>-windows-x86_64.zip
#
# Cross-compiles, so it runs on Linux and macOS. tools/win/setup-toolchain.sh comes first,
# once. The launcher in the zip downloads the game the first time it starts.
set -eu
cd "$(dirname "$0")/../.."
HOST=x86_64-w64-mingw32
VERSION_NUMBER=$(tr -d '[:space:]' < VERSION)
NAME=OpenCNC3D-$VERSION_NUMBER-windows-x86_64
OUT=dist/win/$NAME

# CI keeps the two engines while nothing they are made of has changed (tools/engine-key.sh).
if [ -n "${OPENCNC3D_KEPT_ENGINES:-}" ] && [ -f build/win/TiberianDawn.dll ] \
        && [ -f build/win/RedAlert.dll ]; then
    tools/win/build-win.sh --no-brain
else
    tools/win/build-win.sh
fi
tools/win/build-launcher-win.sh

rm -rf "$OUT" "$OUT.zip"
mkdir -p "$OUT"
for f in OpenCNC3D.exe opencnc3d-game.exe cnc_eyes.exe netcheck.exe TiberianDawn.dll RedAlert.dll; do
    [ -f "build/win/$f" ] || { echo "the build made no $f" >&2; exit 1; }
    cp "build/win/$f" "$OUT/"
    # The debug information is ten times the program. The build folder keeps it.
    "$HOST-strip" --strip-debug "$OUT/$f"
done
for f in archive.dll map-archive.json map-archive-LICENSE.txt; do
    if [ -f "build/win/$f" ]; then cp "build/win/$f" "$OUT/"; fi
done
cp LICENSE "$OUT/LICENSE.txt"
cp NOTICE.md "$OUT/"
printf 'Start OpenCNC3D.exe. It downloads the game the first time.\r\n' > "$OUT/READ-ME.txt"
( cd dist/win && python3 -m zipfile -c "$NAME.zip" "$NAME/" )
ls -l "$OUT" "$OUT.zip"
