#! /bin/sh
#
# Rewrites the version placeholders in ymirc/src/ymirc/global/common.yr from the
# repo's own version sources, so they never have to be hand-edited in sync:
#
#   - __YMIR_VERSION__ <- gyllir.toml's own `version` (this release)
#   - MIDGARD_VERSION  <- the same version: the midgard of this repository is
#     released with it, and looked up under include/ymir/<major.minor>
#
# Both are truncated to major.minor, the directory/lib-name convention of the
# .deb. The VERSION of brokkr and the one of ymirfmt are the whole version, and
# gyllir.toml.override gets the commit and the date of the tree (see below). Run
# automatically as a pre-build command, see gyllir.toml.
set -e

VERSION=$(sed -nE '/^\[/q; s/^version = "([0-9]+\.[0-9]+\.[0-9]+)".*/\1/p' gyllir.toml)
SHORT=${VERSION%.*}

test -n "$VERSION" || { echo "set-version: could not read 'version' from gyllir.toml" >&2; exit 1; }

# Written through a temporary file and moved back only when the content really
# changed: 'sed -i' rewrites the file unconditionally, and since this runs as a
# pre-build command that would bump the mtime at every build, making gyllir
# recompile it (and everything importing it) even on an untouched tree.
rewrite() {
    file=$1; shift
    tmp=$(mktemp "${file}.XXXXXX")
    sed -E "$@" "$file" > "$tmp"
    if ! cmp -s "$tmp" "$file"; then
        cat "$tmp" > "$file"
    fi
    rm -f "$tmp"
}

rewrite ymirc/src/ymirc/global/common.yr \
    -e "s/^pub lazy __YMIR_VERSION__ = \"[^\"]*\";/pub lazy __YMIR_VERSION__ = \"$SHORT\";/" \
    -e "s/^pub lazy MIDGARD_VERSION = \"[^\"]*\";/pub lazy MIDGARD_VERSION = \"$SHORT\";/"

rewrite brokkr/src/brokkr/driver/version.yr \
    -e "s/^pub lazy VERSION = \"[^\"]*\";/pub lazy VERSION = \"$VERSION\";/"

rewrite ymirfmt/cli/src/cli/version.yr \
    -e "s/^pub lazy VERSION = \"[^\"]*\";/pub lazy VERSION = \"$VERSION\";/"

# The short commit (-dirty when a tracked file differs from it) and the UTC date of the checkout,
# the versions BROKKR_COMMIT and BROKKR_COMMIT_DATE --version prints, written into the untracked
# gyllir.toml.override, the rest of it kept. Outside a checkout (the docker context) they are taken
# from the environment variables of the same name, and nothing is written when those are empty.
commit=${BROKKR_COMMIT-}
date=${BROKKR_COMMIT_DATE-}
if [ "$(git rev-parse --show-toplevel 2>/dev/null)" = "$(pwd -P)" ]; then
    commit=$(git rev-parse --short=9 HEAD)
    date=$(TZ=UTC git log -1 --format=%cd --date=format-local:%Y-%m-%d HEAD)
    git update-index -q --refresh >/dev/null 2>&1 || true
    git diff-index --quiet HEAD -- . || commit="$commit-dirty"
fi

# --print writes the stamp as the build-args of the Dockerfile instead, the context having no .git
if [ "${1-}" = "--print" ]; then
    printf 'BROKKR_COMMIT=%s\nBROKKR_COMMIT_DATE=%s\n' "$commit" "$date"
    exit 0
fi

[ -n "$commit" ] || exit 0

OVERRIDE=gyllir.toml.override
tmp=$(mktemp "${OVERRIDE}.XXXXXX")
[ -f "$OVERRIDE" ] && cat "$OVERRIDE" > "$tmp"
awk -v commit="$commit" -v date="$date" '
    /^[[:space:]]*\[/ { skip = ($0 ~ /^[[:space:]]*\[[[:space:]]*targets\.brokkr\.version[[:space:]]*\]/) }
    !skip { kept[n++] = $0 }
    END {
        while (n > 0 && kept[n - 1] ~ /^[[:space:]]*$/) n--
        for (i = 0; i < n; i++) print kept[i]
        if (n > 0) print ""
        print "[targets.brokkr.version]"
        printf "BROKKR_COMMIT = \"%s\"\nBROKKR_COMMIT_DATE = \"%s\"\n", commit, date
    }' "$tmp" > "$tmp.new"
cmp -s "$tmp.new" "$OVERRIDE" || cat "$tmp.new" > "$OVERRIDE"
rm -f "$tmp" "$tmp.new"
