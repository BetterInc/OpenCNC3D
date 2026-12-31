#!/bin/sh
# Install one package on a clean system and prove that it can start.
#
#   tools/linux/check-package.sh dist/linux/<package>      (root; meant for a container)
#
# Run it somewhere the build dependencies are NOT installed. That is what shows that the
# package names every library it needs. No game data is involved.
set -eu
[ $# -eq 1 ] && [ -f "$1" ] || { echo "usage: $0 <package file>" >&2; exit 2; }
PKG=$(readlink -f "$1")
LIB=/usr/lib/opencnc3d
case "$PKG" in
    *.deb)
        export DEBIAN_FRONTEND=noninteractive
        apt-get -qq update
        apt-get -qq install -y --no-install-recommends "$PKG" >/dev/null ;;
    *.pkg.tar.*)
        pacman -Syu --noconfirm >/dev/null
        pacman -U --noconfirm "$PKG" >/dev/null ;;
    *) echo "not a package this knows: $PKG" >&2; exit 2 ;;
esac

BAD=0
for f in opencnc3d opencnc3d-launcher cnc_eyes netcheck TiberianDawn.so RedAlert.so; do
    [ -f "$LIB/$f" ] || { echo "MISSING FILE: $f"; BAD=1; continue; }
    # -r also resolves the symbols, so an engine library that could not load is caught.
    if ldd -r "$LIB/$f" 2>&1 | grep -E 'not found|undefined symbol'; then
        echo "UNRESOLVED: $f"; BAD=1
    fi
done
for b in opencnc3d opencnc3d-launcher cnc_eyes netcheck; do
    command -v "$b" >/dev/null || { echo "NOT ON PATH: $b"; BAD=1; }
done
[ -f /usr/share/applications/opencnc3d.desktop ] || { echo "no menu entry"; BAD=1; }
opencnc3d-launcher --help | grep -q 'OpenCNC3D launcher' || { echo "the launcher does not start"; BAD=1; }
# cnc_eyes and opencnc3d share one object that holds the renderer's main(), so run each
# far enough to see that it starts as itself. Neither run opens a window.
UITEST=$(cnc_eyes --uitest 2>&1) || { echo "cnc_eyes --uitest failed"; BAD=1; }
echo "$UITEST" | grep -q '^UITEST|TOTAL|0 failures' || { echo "$UITEST" | tail -n 5; BAD=1; }
EMPTY=$(mktemp -d)
opencnc3d --userdircarrytest "$EMPTY" 2>&1 | grep -q '^APP|userdir|' \
    || { echo "opencnc3d does not start as the game"; BAD=1; }
rm -rf "$EMPTY"
[ $BAD -eq 0 ] || exit 1
echo "OK: $(basename "$PKG")"
