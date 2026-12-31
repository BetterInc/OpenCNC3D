#!/bin/sh
# Prove that the AppImage starts on this system.
#
#   tools/linux/check-appimage.sh <AppImage>      (root; meant for a clean container)
#
# It first installs what any desktop already has and the AppImage leaves to the system:
# OpenGL, X11, Wayland, ALSA and the certificates. Everything else has to come from inside.
set -eu
[ $# -eq 1 ] && [ -f "$1" ] || { echo "usage: $0 <AppImage>" >&2; exit 2; }
IMAGE=$(readlink -f "$1")
. /etc/os-release
echo "== $PRETTY_NAME"
if command -v apt-get >/dev/null; then
    export DEBIAN_FRONTEND=noninteractive
    apt-get -qq update
    ALSA=libasound2; apt-cache show libasound2t64 >/dev/null 2>&1 && ALSA=libasound2t64
    apt-get -qq install -y --no-install-recommends libgl1 libegl1 libgbm1 libxext6 libxfixes3 \
        libwayland-client0 libwayland-cursor0 libwayland-egl1 $ALSA ca-certificates >/dev/null
elif command -v dnf >/dev/null; then
    dnf -q -y install libglvnd-glx libglvnd-egl mesa-libgbm libXext libXfixes libwayland-client \
        libwayland-cursor libwayland-egl alsa-lib ca-certificates findutils >/dev/null
elif command -v zypper >/dev/null; then
    zypper -q -n install libglvnd libgbm1 libXext6 libXfixes3 libwayland-client0 \
        libwayland-cursor0 libwayland-egl1 libasound2 ca-certificates-mozilla findutils >/dev/null
elif command -v pacman >/dev/null; then
    pacman -Syu --noconfirm --needed libglvnd mesa libxext libxfixes wayland alsa-lib >/dev/null
else
    echo "no package manager this knows" >&2; exit 2
fi

WORK=$(mktemp -d)
trap 'rm -rf "$WORK"' EXIT
cp "$IMAGE" "$WORK/app"; chmod +x "$WORK/app"
cd "$WORK"
# A container has no FUSE, so unpack it; the programs inside are the same.
./app --appimage-extract >/dev/null
LIB="$WORK/squashfs-root/usr/lib/opencnc3d"

BAD=0
for f in opencnc3d opencnc3d-launcher cnc_eyes netcheck TiberianDawn.so RedAlert.so; do
    if ldd -r "$LIB/$f" 2>&1 | grep -E 'not found|undefined symbol'; then
        echo "UNRESOLVED: $f"; BAD=1
    fi
done
squashfs-root/AppRun --help | grep -q 'OpenCNC3D launcher' || { echo "the launcher does not start"; BAD=1; }
"$LIB/cnc_eyes" --uitest 2>&1 | grep -q '^UITEST|TOTAL|0 failures' || { echo "cnc_eyes --uitest failed"; BAD=1; }
mkdir empty
"$LIB/opencnc3d" --userdircarrytest "$WORK/empty" 2>&1 | grep -q '^APP|userdir|' \
    || { echo "opencnc3d does not start as the game"; BAD=1; }
# The launcher has to reach its site over HTTPS, or it cannot fetch the game data. Start
# that download, and stop at its first progress.
squashfs-root/AppRun --install-module td --dir "$WORK/empty" > fetch.log 2>&1 &
FETCH=$!
n=0
while [ $n -lt 40 ] && kill -0 $FETCH 2>/dev/null; do
    grep -q '^MODULE|progress|.*|done=[1-9]' fetch.log && break
    sleep 1; n=$((n + 1))
done
kill $FETCH 2>/dev/null || true
wait $FETCH 2>/dev/null || true
grep -q '^MODULE|progress|.*|done=[1-9]' fetch.log \
    || { tail -n 4 fetch.log; echo "the launcher cannot download"; BAD=1; }
[ $BAD -eq 0 ] || exit 1
echo "OK: $(basename "$IMAGE") on $PRETTY_NAME"
