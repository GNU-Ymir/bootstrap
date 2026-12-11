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
# .deb. Run automatically as a pre-build command, see gyllir.toml.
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

rewrite brokkr/src/brokkr/frontend.yr \
    -e "s/^pub lazy VERSION = \"[^\"]*\";/pub lazy VERSION = \"$VERSION\";/" \
    -e "s/^pub lazy MIDGARD_VERSION = \"[^\"]*\";/pub lazy MIDGARD_VERSION = \"$VERSION\";/"
