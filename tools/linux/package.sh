#!/bin/sh
# Build the native package for the distribution this runs on.
#
#   tools/linux/package.sh                  -> dist/linux/*.deb or *.pkg.tar.zst
#   tools/linux/package.sh --install-deps   -> install the build dependencies first (root)
#
# Debian and Ubuntu get a .deb, Arch gets a pacman package. A package belongs to the
# release it was built on, because the library packages it depends on have different
# names and versions elsewhere. The .deb version therefore ends in ~debian12,
# ~ubuntu24.04 and so on, which also keeps the file names apart in one release.
#
# The build runs in a copy of the tree, so the checkout is only read. DIST_DIR sets
# another output folder. tools/linux/package-all.sh runs this in containers.
set -eu
ROOT=$(cd "$(dirname "$0")/../.." && pwd)
DIST=${DIST_DIR:-$ROOT/dist/linux}
DEPS=0
case "${1:-}" in
    "") ;;
    --install-deps) DEPS=1 ;;
    *) echo "usage: $0 [--install-deps]" >&2; exit 2 ;;
esac

. /etc/os-release
VERSION_NUMBER=$(tr -d '[:space:]' < "$ROOT/VERSION")
case " $ID ${ID_LIKE:-} " in
    *" arch "*)                KIND=arch ;;
    *" debian "*|*" ubuntu "*) KIND=deb ;;
    *) echo "no package recipe for $ID" >&2; exit 1 ;;
esac

if [ $DEPS -eq 1 ]; then
    echo "== installing the build tools"
    [ "$(id -u)" -eq 0 ] || { echo "--install-deps needs root" >&2; exit 1; }
    if [ $KIND = deb ]; then
        export DEBIAN_FRONTEND=noninteractive
        apt-get -qq update
        # build-dep reads debian/control, so the list is kept in one place.
        apt-get -qq install -y --no-install-recommends build-essential dpkg-dev >/dev/null
        apt-get -qq build-dep -y --no-install-recommends "$ROOT" >/dev/null
    else
        pacman -Syu --noconfirm --needed base-devel cmake git sdl2-compat mesa zlib curl \
            vulkan-headers libx11 >/dev/null
    fi
fi

WORK=$(mktemp -d)
trap 'rm -rf "$WORK"' EXIT
mkdir -p "$DIST" "$WORK/src"
echo "== copying the source"
tar -C "$ROOT" --exclude=./.git --exclude=./dist --exclude=./build \
    --exclude=./playable --exclude=./brain/vanilla/build-native -cf - . \
    | tar -C "$WORK/src" --no-same-owner -xf -

if [ $KIND = deb ]; then
    cd "$WORK/src"
    # testing and unstable have no VERSION_ID.
    REL="$ID${VERSION_ID:-${VERSION_CODENAME:-}}"
    DEBVER="$VERSION_NUMBER-1~$REL"
    {
        printf 'opencnc3d (%s) unstable; urgency=medium\n\n' "$DEBVER"
        printf '  * Build of v%s for %s.\n\n' "$VERSION_NUMBER" "$PRETTY_NAME"
        printf ' -- %s  %s\n\n' "$(sed -n 's/^Maintainer: //p' debian/control)" "$(date -R)"
        cat debian/changelog
    } > "$WORK/changelog"
    mv "$WORK/changelog" debian/changelog
    dpkg-buildpackage -us -uc -b
    cp "$WORK/opencnc3d_${DEBVER}_"*.deb "$DIST/"
else
    cd "$WORK/src/archlinux"
    if [ "$(id -u)" -eq 0 ]; then
        # makepkg refuses to run as root.
        id opencnc3d-build >/dev/null 2>&1 || useradd -m opencnc3d-build
        chown -R opencnc3d-build "$WORK"
        su opencnc3d-build -c 'makepkg -f'
    else
        makepkg -f
    fi
    cp ./*.pkg.tar.* "$DIST/"
fi
echo "== packages in $DIST"
ls -l "$DIST"
