# A program made of several files: which ones, and how to compile them side by side.
# Sourced by every build.
#
#   game/eyes_sources.txt   the renderer
#   app/oc3d_sources.txt    the menu and game program
#
# Each list has a path from the top of the tree on each line; # starts a comment. Linux,
# Windows and macOS all read it here, so a new file is added there and nowhere else.
#
# Plain sh, and only options that macOS has too.

# part_sources <root> <list>: the files, one per line, as paths from the root
part_sources() {
    [ -f "$1/$2" ] || { echo "the list of source files is missing: $1/$2" >&2; return 1; }
    _files=$(tr -d '\r' < "$1/$2" | sed -e 's/#.*//' -e 's/^[ 	]*//' -e 's/[ 	]*$//' -e '/^$/d')
    [ -n "$_files" ] || { echo "no source files in $2" >&2; return 1; }
    for _f in $_files; do
        [ -f "$1/$_f" ] || { echo "$2 names $_f, which does not exist" >&2; return 1; }
    done
    _twice=$(for _f in $_files; do basename "$_f" .cpp; done | sort | uniq -d)
    [ -z "$_twice" ] || { echo "$2 has two files with one name: $_twice" >&2; return 1; }
    printf '%s\n' "$_files"
}

# part_objects <object folder> <files...>: the objects those files become, on one line
part_objects() {
    _dir=$1; shift
    _objs=""
    for _f in "$@"; do _objs="$_objs $_dir/$(basename "$_f" .cpp).o"; done
    printf '%s\n' "$_objs"
}

# build_jobs [MB]: one job per core, but no more than one per that much memory (2048 if not
# given) of what is free now, or of what the container allows. BUILD_JOBS overrides it.
build_jobs() {
    if [ -n "${BUILD_JOBS:-}" ]; then echo "$BUILD_JOBS"; return; fi
    _jobs=$(nproc 2>/dev/null || sysctl -n hw.ncpu 2>/dev/null || echo 2)
    _mem=$(awk '/^MemAvailable:/{print $2}' /proc/meminfo 2>/dev/null || true)
    if [ -z "$_mem" ]; then
        _bytes=$(sysctl -n hw.memsize 2>/dev/null || true)
        [ -z "$_bytes" ] || _mem=$((_bytes / 1024))
    fi
    _limit=$(cat /sys/fs/cgroup/memory.max 2>/dev/null || echo max)
    case "$_limit" in
        ''|*[!0-9]*) ;;
        *) _limit=$((_limit / 1024))
           if [ "$_limit" -lt "${_mem:-$((_limit + 1))}" ]; then _mem=$_limit; fi ;;
    esac
    if [ -n "$_mem" ]; then
        _most=$((_mem / 1024 / ${1:-2048})); [ "$_most" -ge 1 ] || _most=1
        [ "$_jobs" -le "$_most" ] || _jobs=$_most
    fi
    echo "$_jobs"
}

# parts_compile <root> <list> <path prefix> <object folder> <jobs> <compiler and options...>
#
# Compiles every file on the list once. The prefix goes in front of each path, for a script
# that runs from another folder ("../"). Each file's messages are kept until it is done and
# then shown in one piece. The first failure keeps new files from starting, and the call
# returns non-zero when the running ones have ended. PARTS_LOG, when set, gets a copy of all
# messages.
parts_compile() {
    _root=$1; _listed=$2; _prefix=$3; _objdir=$4; _njobs=$5; shift 5
    case "$_njobs" in
        ''|*[!0-9]*|0) echo "'$_njobs' is not a number of jobs (1 or more)" >&2; return 1 ;;
    esac
    _parts=$(part_sources "$_root" "$_listed") || return 1
    _work=$(mktemp -d "${TMPDIR:-/tmp}/opencnc3d-parts.XXXXXX") || return 1
    echo "   $(printf '%s\n' "$_parts" | wc -l | tr -d ' ') file(s), $_njobs at a time"
    _status=0
    printf '%s\n' "$_parts" | sed "s|^|$_prefix|" \
        | xargs -n 1 -P "$_njobs" sh "$_root/tools/build-part.sh" "$_work" "$_objdir" "$@" -c \
        || _status=1
    # xargs says how it went, and so does the marker: neither alone is trusted.
    [ ! -e "$_work/failed" ] || _status=1
    if [ -n "${PARTS_LOG:-}" ]; then
        for _f in $_parts; do
            _l="$_work/$(basename "$_f" .cpp).log"
            [ ! -f "$_l" ] || cat "$_l" >> "$PARTS_LOG"
        done
    fi
    if [ "$_status" -ne 0 ] && [ -f "$_work/failed" ]; then
        echo "ERROR: these files did not compile:" >&2
        sort "$_work/failed" | sed 's/^/  /' >&2
    fi
    rm -rf "$_work"
    return "$_status"
}
