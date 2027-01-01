#!/bin/sh
# Turn the Debian 12 package into an AppImage: one file for any recent 64-bit distribution.
# The same programs and libraries also make the download for the Steam Deck and Bazzite.
#
#   tools/linux/appimage.sh dist/linux/opencnc3d_<version>~debian12_amd64.deb
#
# Run it as root on Debian 12, which means in a container; tools/linux/package-all.sh does
# that. Debian 12 is the oldest system the package is built for, and an AppImage runs only
# where the C library is at least as new as the one its programs were linked against.
# DIST_DIR sets the output folder.
set -eu
[ $# -eq 1 ] && [ -f "$1" ] || { echo "usage: $0 <Debian 12 package>" >&2; exit 2; }
DEB=$(readlink -f "$1")
ROOT=$(cd "$(dirname "$0")/../.." && pwd)
DIST=${DIST_DIR:-$ROOT/dist/linux}
VERSION_NUMBER=$(tr -d '[:space:]' < "$ROOT/VERSION")

TOOL_URL=https://github.com/AppImage/appimagetool/releases/download/1.9.1/appimagetool-x86_64.AppImage
TOOL_SHA=ed4ce84f0d9caff66f50bcca6ff6f35aae54ce8135408b3fa33abfc3cb384eb0
RUNTIME_URL=https://github.com/AppImage/type2-runtime/releases/download/20251108/runtime-x86_64
RUNTIME_SHA=2fca8b443c92510f1483a883f60061ad09b46b978b2631c807cd873a47ec260d

export DEBIAN_FRONTEND=noninteractive
apt-get -qq update
apt-get -qq install -y --no-install-recommends "$DEB" binutils ca-certificates curl \
    desktop-file-utils file patchelf >/dev/null

WORK=$(mktemp -d)
trap 'rm -rf "$WORK"' EXIT
fetch() {
    curl -fsSL --retry 3 --connect-timeout 30 --speed-limit 1000 --speed-time 30 -o "$2" "$1"
    echo "$3  $2" | sha256sum -c - >/dev/null || { echo "not the expected file: $1" >&2; exit 1; }
}
fetch "$TOOL_URL" "$WORK/appimagetool" "$TOOL_SHA"
fetch "$RUNTIME_URL" "$WORK/runtime" "$RUNTIME_SHA"
chmod +x "$WORK/appimagetool"

APP="$WORK/AppDir"
dpkg-deb -x "$DEB" "$APP"
BIN="$APP/usr/lib/opencnc3d"
mkdir -p "$BIN/lib"

# Libraries that stay the system's: the C and C++ runtimes, and what a graphics driver
# loads into this process itself. An older copy of one of those breaks the driver.
SYSTEM='^(ld-linux-x86-64|libc|libm|libdl|libpthread|librt|libresolv|libstdc\+\+|libgcc_s'
SYSTEM="$SYSTEM|libGL|libGLX|libGLdispatch|libEGL|libdrm|libgbm|libX11|libX11-xcb|libxcb"
SYSTEM="$SYSTEM|libXau|libXdmcp|libXext|libXfixes|libwayland-[a-z]+|libasound|libz|libzstd"
SYSTEM="$SYSTEM|liblzma|libexpat|libffi)\\.so"
ldd "$BIN/opencnc3d" "$BIN/cnc_eyes" "$BIN/opencnc3d-launcher" \
    | awk '$2 == "=>" && $3 ~ /^\// { print $1, $3 }' | sort -u > "$WORK/libs"
# $ORIGIN is for the loader, not the shell: the folder of the file itself.
# shellcheck disable=SC2016
while read -r name path; do
    echo "$name" | grep -qE "$SYSTEM" && continue
    cp -L "$path" "$BIN/lib/$name"
    chmod 0644 "$BIN/lib/$name"
    patchelf --set-rpath '$ORIGIN' "$BIN/lib/$name"
done < "$WORK/libs"
# shellcheck disable=SC2016
for b in opencnc3d cnc_eyes opencnc3d-launcher; do
    patchelf --set-rpath '$ORIGIN/lib' "$BIN/$b"
done

cat > "$APP/AppRun" <<'RUN'
#!/bin/sh
# Start the launcher from inside the AppImage. The game data and saves go to the same
# per-user folder as with an installed package.
HERE=$(dirname "$(readlink -f "$0")")
if [ -z "${SSL_CERT_FILE:-}" ]; then
    for f in /etc/ssl/certs/ca-certificates.crt /etc/pki/tls/certs/ca-bundle.crt \
             /etc/pki/ca-trust/extracted/pem/tls-ca-bundle.pem /etc/ssl/ca-bundle.pem \
             /etc/ssl/cert.pem; do
        if [ -r "$f" ]; then SSL_CERT_FILE=$f; export SSL_CERT_FILE; break; fi
    done
fi
exec "$HERE/usr/lib/opencnc3d/opencnc3d-launcher" "$@"
RUN
chmod 0755 "$APP/AppRun"
cp "$APP/usr/share/applications/opencnc3d.desktop" "$APP/opencnc3d.desktop"
cp "$APP/usr/share/icons/hicolor/scalable/apps/opencnc3d.svg" "$APP/opencnc3d.svg"
ln -s opencnc3d.svg "$APP/.DirIcon"

echo "== newest C library symbol needed: $(find "$BIN" -type f -exec objdump -T {} + 2>/dev/null \
    | grep -oE 'GLIBC_[0-9.]+' | sort -uV | tail -n 1)"
mkdir -p "$DIST"
OUT="$DIST/OpenCNC3D-$VERSION_NUMBER-x86_64.AppImage"
# A container has no FUSE, so the tool unpacks itself instead of mounting itself.
ARCH=x86_64 VERSION="$VERSION_NUMBER" "$WORK/appimagetool" --appimage-extract-and-run \
    --no-appstream --runtime-file "$WORK/runtime" "$APP" "$OUT"

# The Steam Deck and Bazzite: a folder with an installer that needs no password.
NAME="OpenCNC3D-$VERSION_NUMBER-steamdeck-bazzite"
P="$WORK/$NAME"
mkdir -p "$P/programs" "$P/licences"
cp -R "$BIN/." "$P/programs/"
cp "$APP/opencnc3d.svg" "$P/programs/"
cp "$ROOT/platforms/steamdeck/start.sh" "$ROOT/platforms/steamdeck/controller_neptune_opencnc3d.vdf" "$P/programs/"
# The game data of 0.9.12+anything is that of 0.9.12.
echo "${VERSION_NUMBER%%+*}" > "$P/programs/data-version"
cp "$ROOT/platforms/steamdeck/install.sh" "$ROOT/platforms/steamdeck/Install.desktop" "$P/"
cp "$ROOT/platforms/steamdeck/README.md" "$P/GUIDE.md"
cp "$ROOT/LICENSE" "$ROOT/NOTICE.md" "$P/licences/"
cp "$ROOT/brain/vanilla/License.txt" "$P/licences/EA-License.txt"
chmod 0755 "$P/install.sh" "$P/Install.desktop" "$P/programs/start.sh"
tar -C "$WORK" --owner=0 --group=0 -czf "$DIST/$NAME.tar.gz" "$NAME"
ls -l "$OUT" "$DIST/$NAME.tar.gz"
