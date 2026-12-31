#!/bin/sh
# Compile one file. Called by parts_compile in tools/build-parts.sh, through xargs.
#
#   build-part.sh <work folder> <object folder> <compiler and options...> -c <file>
work=$1; objdir=$2; shift 2
for src in "$@"; do :; done
name=$(basename "$src" .cpp)
log="$work/$name.log"
[ ! -e "$work/failed" ] || exit 1

echo "+   $(date +%H:%M:%S) started  $src"
begin=$(date +%s)
# An object from an earlier build must not be linked when this one fails.
rm -f "$objdir/$name.o"
if "$@" -o "$objdir/$name.o" > "$log" 2>&1; then rc=0; else rc=$?; fi
[ "$rc" -eq 0 ] || echo "$src (exit $rc)" >> "$work/failed"

# One file's messages at a time.
until mkdir "$work/printing" 2>/dev/null; do
    [ -d "$work" ] || exit 1
    sleep 1
done
word=finished; [ "$rc" -eq 0 ] || word=FAILED
echo "+   $(date +%H:%M:%S) $word $src ($(( $(date +%s) - begin )) s)"
cat "$log" >&2
rmdir "$work/printing"
[ "$rc" -eq 0 ]
