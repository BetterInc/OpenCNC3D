#!/bin/sh
# Build and check the packages for several distributions, each in its own container.
#
#   tools/linux/package-all.sh                          -> every image listed below
#   tools/linux/package-all.sh debian:12 ubuntu:24.04   -> only these
#
# debian:12 also makes the AppImage out of its package, and starts that on other systems.
#
# Needs Docker. This does locally what .github/workflows/build.yml does for a
# release; keep the two lists of images the same. Packages and logs land in dist/linux/.
#
# One image at a time, on purpose: a compiler here can take 2 GB or more. There is no
# extra swap, so a build that needs more than its limit fails alone. The limits follow
# the machine:
#   someone's computer   a quarter of the memory, from 3 to 4 GB; half the cores, up to 4
#   CI (CI is set)       three quarters of the memory and every core, as the machine is
#                        there for this one job
# BUILD_MEMORY (such as 8g) and BUILD_CPUS (such as 0-3) override them. BUILD_CPUS is a
# cpuset rather than a quota because nproc, which bounds the compile jobs, obeys it.
set -eu
cd "$(dirname "$0")/../.."
[ $# -gt 0 ] || set -- debian:12 debian:13 ubuntu:24.04 ubuntu:26.04 archlinux:latest
# Ask Docker, not this system: on a Mac the containers run in a smaller virtual machine.
HOST=$(docker info --format '{{.MemTotal}} {{.NCPU}}')
MEM_MB=$((${HOST% *} / 1048576)); CPUS=${HOST#* }
if [ -n "${CI:-}" ]; then
    MEM_MB=$((MEM_MB * 3 / 4))
else
    MEM_MB=$((MEM_MB / 4)); CPUS=$((CPUS / 2))
    [ "$MEM_MB" -le 4096 ] || MEM_MB=4096
    [ "$MEM_MB" -ge 3072 ] || MEM_MB=3072
    [ "$CPUS" -le 4 ] || CPUS=4
    [ "$CPUS" -ge 1 ] || CPUS=1
fi
BUILD_MEMORY=${BUILD_MEMORY:-${MEM_MB}m}
BUILD_CPUS=${BUILD_CPUS:-0-$((CPUS - 1))}
echo "each build may use $BUILD_MEMORY of memory and cores $BUILD_CPUS"
mkdir -p dist/linux

# contained <log> <docker run arguments>: one limited container, its output added to the
# log. In CI, or with VERBOSE=1, the output is shown as it comes as well.
contained() {
    log=$1; shift
    set -- docker run --rm --memory "$BUILD_MEMORY" --memory-swap "$BUILD_MEMORY" \
        --cpuset-cpus "$BUILD_CPUS" -v "$PWD:/src:ro" "$@"
    if [ -n "${CI:-}${VERBOSE:-}" ]; then
        # A pipe reports only what tee returned, so the real result goes through a file.
        { "$@" 2>&1 && echo 0 > "$log.rc" || echo $? > "$log.rc"; } | tee -a "$log"
        rc=$(cat "$log.rc"); rm -f "$log.rc"
        return "$rc"
    fi
    "$@" >> "$log" 2>&1
}

# appimage <log>: build it on Debian 12, then try it on systems that have no package here.
appimage() {
    log=$1
    rm -f dist/linux/*.AppImage dist/linux/*-steamdeck-bazzite.tar.gz
    contained "$log" -v "$PWD/dist/linux:/out" -e DIST_DIR=/out -e OWNER="$(id -u):$(id -g)" \
        debian:12 sh -c '/src/tools/linux/appimage.sh /out/*~debian12_*.deb \
            && chown "$OWNER" /out/*.AppImage /out/*-steamdeck-bazzite.tar.gz' || return 1
    for system in ubuntu:22.04 fedora:latest opensuse/tumbleweed; do
        contained "$log" "$system" \
            sh -c '/src/tools/linux/check-appimage.sh /src/dist/linux/*.AppImage' || return 1
        echo "PASSED: the AppImage on $system"
    done
    # SteamOS is made from Arch, Bazzite from Fedora.
    for system in archlinux:latest fedora:latest; do
        contained "$log" "$system" \
            sh -c '/src/tools/linux/check-steamdeck.sh /src/dist/linux/*-steamdeck-bazzite.tar.gz' || return 1
        echo "PASSED: the Steam Deck and Bazzite installer on $system"
    done
}

FAILED=0
for image in "$@"; do
    name=$(echo "$image" | tr ':/' '--')
    out="dist/linux/$name"
    log="dist/linux/$name.log"
    rm -rf "$out"; mkdir -p "$out"; : > "$log"
    echo "== $image (log: $log)"
    if contained "$log" -v "$PWD/$out:/out" -e DIST_DIR=/out \
            -e OWNER="$(id -u):$(id -g)" "$image" \
            sh -c '/src/tools/linux/package.sh --install-deps && chown -R "$OWNER" /out' \
        && contained "$log" "$image" \
            sh -c "/src/tools/linux/check-package.sh /src/$out/*"
    then
        mv "$out"/* dist/linux/; rmdir "$out"
        echo "PASSED: $image"
        [ "$image" != debian:12 ] || appimage "$log" || { echo "FAILED: the AppImage (log: $log)"; FAILED=1; }
    else
        echo "FAILED: $image"
        [ -n "${CI:-}${VERBOSE:-}" ] || tail -n 20 "$log"
        FAILED=1
    fi
done
exit $FAILED
