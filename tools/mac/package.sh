#!/bin/sh
# Make the macOS download: the programs in one zip, with no game data in it.
#
#   tools/mac/package.sh     -> dist/mac/OpenCNC3D-<version>-macos.zip
#
# Runs on a Mac. tools/mac/setup-sdl-mac.sh comes first, once. The programs are for Apple
# and Intel processors alike. The launcher in the zip downloads the game the first time.
# Nothing here is signed by Apple: tools/launchers/READ-ME.txt says how to open it.
set -eu
cd "$(dirname "$0")/../.."
. tools/mac/deployment-target.sh
VERSION_NUMBER=$(tr -d '[:space:]' < VERSION)
NAME=OpenCNC3D-$VERSION_NUMBER-macos
OUT=dist/mac/$NAME

tools/mac/build-brain-mac.sh
game/build.sh
app/build.sh
launcher/build.sh

rm -rf "$OUT" "$OUT.zip"
mkdir -p "$OUT"
cp app/opencnc3d game/cnc_eyes launcher/opencnc3d-launcher game/TiberianDawn.dylib "$OUT/"
cp brain/vanilla/build-native/redalert/RedAlert.dylib "$OUT/"
for f in libmaparchive.dylib map-archive.json map-archive-LICENSE.txt; do
    if [ -f "app/$f" ]; then cp "app/$f" "$OUT/"; fi
done
# shellcheck disable=SC2086
cc $OPENCNC3D_ARCH -std=gnu89 -O2 -mmacosx-version-min="$OPENCNC3D_MACOS_MIN" -o "$OUT/netcheck" \
    net/netcheck.c net/lockstep.c net/net_udp.c net/roomcode.c
strip -S "$OUT/opencnc3d" "$OUT/cnc_eyes" "$OUT/opencnc3d-launcher"
sh tools/bundle-sdl.sh "$OUT" opencnc3d cnc_eyes opencnc3d-launcher
cp -R tools/launchers/OpenCNC3D.app "$OUT/"
cp launcher/opencnc3d-launch "$OUT/OpenCNC3D.app/Contents/MacOS/opencnc3d-launch"
cp LICENSE "$OUT/LICENSE.txt"
cp NOTICE.md tools/launchers/READ-ME.txt "$OUT/"

# Stripping breaks a signature, and Apple processors run nothing without one. This is the
# ad-hoc kind, which needs no certificate.
for f in "$OUT"/*; do
    case "$(file -b "$f")" in
        *Mach-O*) codesign --force -s - "$f"; opencnc3d_verify_archs "$f" ;;
    esac
done
codesign --force -s - "$OUT/OpenCNC3D.app"
( cd dist/mac && ditto -c -k --keepParent "$NAME" "$NAME.zip" )
ls -l "$OUT" "$OUT.zip"
