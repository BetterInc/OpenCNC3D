#!/bin/sh
# What the two engines are made of, as one number, so that CI can keep the engines it built
# and use them again until that number changes.
#
#   tools/engine-key.sh <build script>...
#
# It covers everything in brain/, each file outside it that the engines include, and the
# scripts that build them. Call it in a clean checkout: git says what is in brain/.
set -eu
cd "$(dirname "$0")/.."
OUTSIDE=$(git grep -hoE '#include *"(\.\./){3}[^"]+"' -- brain/vanilla \
    | sed -E 's/.*"(\.\.\/)+([^"]+)"/\2/' | sort -u)
for f in $OUTSIDE; do
    # One of these that includes a file of ours in turn would be missed here.
    if grep -nE '#include *"' "$f" >&2; then
        echo "$f is used by the engines and includes other files: teach $0 about them" >&2
        exit 1
    fi
done
# shellcheck disable=SC2086
{ git rev-parse HEAD:brain; git ls-tree HEAD -- $OUTSIDE "$@" tools/engine-key.sh; } | git hash-object --stdin
