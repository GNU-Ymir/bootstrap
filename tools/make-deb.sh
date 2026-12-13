#!/bin/sh
#
# Packages the build of this tree into <out-dir>/brokkr_<version>_amd64.deb and prints its path:
# brokkr/bin/brokkr as /usr/bin/brokkr, its bash completion, and, with --with-midgard, the midgard/libgymidgard_*.a
# archives as /usr/lib/libgymidgard-<kind>_<major.minor>.a and midgard/midgard as /usr/include/ymir/<major.minor>.
#
#   usage: tools/make-deb.sh <out-dir> [--with-midgard]
set -eu

OUT=${1:?usage: tools/make-deb.sh <out-dir> [--with-midgard]}
MIDGARD=${2:-}
VERSION=$(sed -nE '/^\[/q; s/^version = "([0-9]+\.[0-9]+\.[0-9]+)".*/\1/p' gyllir.toml)
SHORT=${VERSION%.*}
LLVM=$(sed -nE 's/^LLVM_VERSION=([0-9]+).*/\1/p' YMIR_VERSION)

test -n "$VERSION" || { echo "make-deb: could not read 'version' from gyllir.toml" >&2; exit 1; }
test -n "$LLVM" || { echo "make-deb: could not read LLVM_VERSION from YMIR_VERSION" >&2; exit 1; }
test -x brokkr/bin/brokkr || { echo "make-deb: no brokkr/bin/brokkr, build the brokkr target first" >&2; exit 1; }

PKG=$(mktemp -d)
trap 'rm -rf "$PKG"' EXIT

install -D -m 0755 brokkr/bin/brokkr "$PKG/usr/bin/brokkr"
install -D -m 0644 packaging/brokkr.bash-completion "$PKG/usr/share/bash-completion/completions/brokkr"

if [ "$MIDGARD" = "--with-midgard" ]; then
    for kind in debug release tests; do
        test -f "midgard/libgymidgard_${kind}.a" || { echo "make-deb: no midgard/libgymidgard_${kind}.a, build the midgard targets first" >&2; exit 1; }
        install -D -m 0644 "midgard/libgymidgard_${kind}.a" "$PKG/usr/lib/libgymidgard-${kind}_${SHORT}.a"
    done
    mkdir -p "$PKG/usr/include/ymir/$SHORT"
    cp -r midgard/midgard/. "$PKG/usr/include/ymir/$SHORT/"
elif [ -n "$MIDGARD" ]; then
    echo "make-deb: unknown option '$MIDGARD'" >&2
    exit 2
fi

mkdir -p "$PKG/DEBIAN" "$OUT"
sed -e "s/@VERSION@/$VERSION/" -e "s/@LLVM_VERSION@/$LLVM/" packaging/control.in > "$PKG/DEBIAN/control"
DEB="$OUT/brokkr_${VERSION}_amd64.deb"
dpkg-deb --build --root-owner-group "$PKG" "$DEB" > /dev/null
echo "$DEB"
