#!/bin/sh
# Install the Steam Deck and Bazzite download as an ordinary user on a clean system, without
# the game data (2 GB), and see that the programs start and find all their libraries.
#
#   tools/linux/check-steamdeck.sh OpenCNC3D-<version>-steamdeck-bazzite.tar.gz [DATA PICTURES]
#
# With a folder of game data it also plays the game (tools/playtest/test.py) and leaves the
# pictures in PICTURES. Run it as root in a container of SteamOS or Bazzite, or of what they
# are made from: Arch or Fedora.
set -eu
TAR=$(readlink -f "$1")
DATA=${2:-}
PICTURES=${3:-}
ROOT=$(cd "$(dirname "$0")/../.." && pwd)
. /etc/os-release
echo "== $PRETTY_NAME"
# What both systems have out of the box: a graphics driver, sound and X11.
if command -v pacman >/dev/null; then
    set -- mesa libglvnd alsa-lib libx11 libxext libxfixes procps-ng
    [ -z "$DATA" ] || set -- "$@" python xorg-server-xvfb xorg-xauth
    # Not an upgrade: on SteamOS that would replace the system that is being tested.
    pacman -Sy --noconfirm --needed "$@" >/dev/null
elif [ "${ID}" = bazzite ]; then
    [ -z "$DATA" ] || dnf -qy install xorg-x11-server-Xvfb xorg-x11-xauth >/dev/null
else
    set -- mesa-libGL mesa-dri-drivers libglvnd-glx alsa-lib libX11 libXext libXfixes procps-ng util-linux \
        libwayland-client libwayland-cursor libwayland-egl libxkbcommon \
        gawk findutils tar gzip
    [ -z "$DATA" ] || set -- "$@" python3 xorg-x11-server-Xvfb xorg-x11-xauth
    dnf -qy install "$@" >/dev/null
fi
# Bazzite keeps its homes in /var/home.
useradd -m player
H=$(getent passwd player | cut -d: -f6)
mkdir -p "$H"
tar -C "$H" -xzf "$TAR"
V=$(cat "$H"/OpenCNC3D-*/programs/data-version)
# Stand-in for the game data: the installer sees that this version is there already.
mkdir -p "$H/.local/share/OpenCNC3D" "$H/.local/share/Steam"
echo "version $V" > "$H/.local/share/OpenCNC3D/opencnc3d-module-td.txt"
chown -R player "$H"
# Not su: Bazzite wants a login session for that, and a container has none.
run() {
    setpriv --reuid player --regid player --init-groups \
        env HOME="$H" USER=player LOGNAME=player sh -c "$1"
}
run "$H/OpenCNC3D-*/install.sh '$H/my games'"
run "$H/OpenCNC3D-*/install.sh '$H/my games'" >/dev/null    # an update over an install
B="$H/my games"
for f in opencnc3d cnc_eyes opencnc3d-launcher TiberianDawn.so RedAlert.so; do
    missing=$(run "ldd '$B/$f'" | grep 'not found' || true)
    [ -z "$missing" ] || { echo "$f misses: $missing" >&2; exit 1; }
done
[ -f "$H/.local/share/Steam/controller_base/templates/controller_neptune_opencnc3d.vdf" ]
grep -qxF "Exec=\"$B/start.sh\" --launcher" "$H/.local/share/applications/opencnc3d-launcher.desktop"
if [ -n "$DATA" ]; then
    cp "$DATA/dosmenu.pack" "$H/.local/share/OpenCNC3D/"
    chown player "$H/.local/share/OpenCNC3D/dosmenu.pack"
    expect='both games can be installed'
else
    # No menu art, so no screen: the launcher starts and says what is missing.
    expect='is not installed in this folder yet'
fi
run "'$B/start.sh' --launcher --check" > /tmp/check 2>&1 || true
cat /tmp/check
grep -q "$expect" /tmp/check
echo "== the Steam Deck and Bazzite installer works on $ID"
[ -n "$DATA" ] || exit 0

mkdir -p "$PICTURES"; chown player "$PICTURES"
for f in /etc/ssl/certs/ca-certificates.crt /etc/pki/tls/certs/ca-bundle.crt; do
    [ ! -r "$f" ] || SSL_CERT_FILE=$f
done
run "cd '$H' && CI=1 SSL_CERT_FILE='$SSL_CERT_FILE' OPENCNC3D_BIN='$B' OPENCNC3D_DATA='$DATA' \
    python3 '$ROOT/tools/playtest/test.py' '$PICTURES'"
