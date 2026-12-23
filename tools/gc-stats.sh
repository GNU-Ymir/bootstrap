#! /bin/sh
#
# Builds a gyllir project in a scratch copy with the statistics of the nidhogg
# collector on, and prints what the build allocated: the number of collection
# cycles, the bytes allocated, the time spent collecting and the peak live heap
# of a compiler process, next to the user CPU time of the whole build.
#
# Usage:
#   tools/gc-stats.sh [--release] [-j N] [--gyc COMPILER] [-C DIR] [-t TARGET] [REV]
#
# The project is the repo holding DIR, this one by default, and TARGET the one
# of its targets to build, the default one of `gyllir build` otherwise. With
# REV, the tree of that revision is built, otherwise the working tree,
# uncommitted changes included. The build never touches the project's own
# .target/, so it is always a full build, and it does not invalidate the
# incremental one. -j is the number of compiler processes gyllir runs (4 by
# default): each one reloads the modules its batch imports, so two
# measurements only compare under the same -j.
#
# The tree is compiled by COMPILER, gyllir.toml's own by default, so what is
# measured is the frontend of COMPILER, not the one of the tree: a frontend
# change is measured by building the ymir-dev preview on each side of it, and
# passing it (`--gyc ymirc`) with the same project, REV and -j.
#
# Every compiler process prints its statistics at exit, kept in a file of its
# own, and the numbers are sums over those processes, the peak live heap
# excepted, which is the largest one.
set -e

MODE=
NAME=debug
JOBS=4
GYC=
DIR=.
TARGET=
REV=
while [ $# -gt 0 ]; do
    case "$1" in
        --release) MODE=--release; NAME=release ;;
        -j) shift; JOBS=$1 ;;
        --gyc) shift; GYC=$1 ;;
        -C) shift; DIR=$1 ;;
        -t) shift; TARGET=$1 ;;
        -h|--help) sed -n '3,/^set -e/p' "$0" | sed -n 's/^# \{0,1\}//p'; exit 0 ;;
        *) REV=$1 ;;
    esac
    shift
done

ROOT=$(git -C "$DIR" rev-parse --show-toplevel)
WORK=$(mktemp -d "${TMPDIR:-/tmp}/gc-stats.XXXXXX")
trap 'rm -rf "$WORK"' EXIT

cd "$ROOT"
if [ -n "$REV" ]; then
    git archive "$REV" | tar -x -C "$WORK"
else
    git ls-files -z -co --exclude-standard | tar --null -T - --ignore-failed-read -c 2>/dev/null | tar -x -C "$WORK"
fi

# the [compiler] table names the binary by bin, or pins by version a release
# gyllir installs in its cache, the brokkr of PATH otherwise
BIN=$(sed -nE '/^\[compiler\]/,/^\[/ s/^bin *= *"(.*)"/\1/p' gyllir.toml)
COMPILER=$(sed -nE '/^\[compiler\]/,/^\[/ s/^name *= *"(.*)"/\1/p' gyllir.toml)
COMPILER=${COMPILER:-brokkr}
PINNED=$(sed -nE '/^\[compiler\]/,/^\[/ s/^version *= *"(.*)"/\1/p' gyllir.toml)
if [ -z "$GYC" ] && [ -n "$BIN" ]; then
    GYC="$BIN"
elif [ -z "$GYC" ] && [ -n "$PINNED" ]; then
    GYC="${GYLLIR_CACHE_DIR:-$HOME/.local/gyllir}/compiler/$COMPILER/$PINNED/usr/bin/$COMPILER"
fi
GYC=$(command -v "${GYC:-brokkr}") || {
    echo "gc-stats: no compiler to build with" >&2
    exit 1
}

mkdir "$WORK/.gc"
cat > "$WORK/.gc/compiler" <<EOF
#! /bin/sh
NIDHOGG_STATS=1 "$GYC" "\$@" 2> "$WORK/.gc/\$\$.log"
status=\$?
grep -v '^nidhogg: ' "$WORK/.gc/\$\$.log" >&2
exit \$status
EOF
chmod +x "$WORK/.gc/compiler"
awk -v gyc="$WORK/.gc/compiler" '
    /^\[/ { table = $0 }
    table == "[compiler]" { next }
    { print }
    END { print ""; print "[compiler]"; print "bin = \"" gyc "\"" }' "$WORK/gyllir.toml" > "$WORK/.gc/gyllir.toml"
mv "$WORK/.gc/gyllir.toml" "$WORK/gyllir.toml"

cd "$WORK"
if ! /usr/bin/time -f "%U" -o "$WORK/.gc/cpu" gyllir build $TARGET $MODE --j "$JOBS" > "$WORK/.gc/build.txt" 2>&1; then
    cat "$WORK/.gc/build.txt" >&2
    echo "gc-stats: the build failed" >&2
    exit 1
fi

echo "$(basename "$ROOT")${TARGET:+ ($TARGET)} at ${REV:-the working tree}, $NAME build, $JOBS jobs, compiled by $GYC"
awk -v cpu="$(cat "$WORK/.gc/cpu")" '
    /^nidhogg: cycles/ {
        procs++
        line = $0
        sub(/^nidhogg: /, "", line)
        n = split(line, fields, ", ")
        for (i = 1; i <= n; i++) {
            split(fields[i], w, " ")
            if (w[1] == "cycles") cycles += w[2]
            else if (w[1] == "allocated") allocated += w[2]
            else if (w[1] == "peak" && w[3] > peak) peak = w[3]
            else if (w[1] == "collector") gc += w[3] / 1e6
        }
    }
    END {
        printf "processes:    %d\n", procs
        printf "cycles:       %d\n", cycles
        printf "allocated:    %.2f GB\n", allocated / 1e9
        printf "gc time:      %.1f s\n", gc
        printf "user cpu:     %.1f s (%.0f%% in gc)\n", cpu, (cpu > 0 ? 100 * gc / cpu : 0)
        printf "peak live:    %.2f GB\n", peak / 1e9
    }' "$WORK"/.gc/*.log
