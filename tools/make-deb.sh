#!/bin/sh
#
# Packages the build of this tree into <out-dir>/brokkr_<version>_amd64.deb and prints its path:
# brokkr/bin/brokkr as /usr/bin/brokkr and its bash completion, with --with-midgard the midgard/libgymidgard_*.a
# archives as /usr/lib/libgymidgard-<kind>_<major.minor>.a and midgard/midgard as /usr/include/ymir/<major.minor>,
# and with --with-ymirfmt ymirfmt/bin/ymirfmt as /usr/bin/ymirfmt and its bash completion.
#
#   usage: tools/make-deb.sh <out-dir> [--with-midgard] [--with-ymirfmt]
set -eu

OUT=${1:?usage: tools/make-deb.sh <out-dir> [--with-midgard] [--with-ymirfmt]}
shift
MIDGARD=
YMIRFMT=
for opt in "$@"; do
    case "$opt" in
        --with-midgard) MIDGARD=1 ;;
        --with-ymirfmt) YMIRFMT=1 ;;
        *) echo "make-deb: unknown option '$opt'" >&2; exit 2 ;;
    esac
done

VERSION=$(sed -nE '/^\[/q; s/^version = "([0-9]+\.[0-9]+\.[0-9]+)".*/\1/p' gyllir.toml)
SHORT=${VERSION%.*}
LLVM=$(tools/toolchain-versions.sh | sed -n 's/^LLVM_VERSION=//p')

test -n "$VERSION" || { echo "make-deb: could not read 'version' from gyllir.toml" >&2; exit 1; }
test -n "$LLVM" || { echo "make-deb: could not read the major of LLVM from gyllir.toml" >&2; exit 1; }
test -x brokkr/bin/brokkr || { echo "make-deb: no brokkr/bin/brokkr, build the brokkr target first" >&2; exit 1; }

PKG=$(mktemp -d)
trap 'rm -rf "$PKG"' EXIT

install -D -m 0755 brokkr/bin/brokkr "$PKG/usr/bin/brokkr"
install -D -m 0644 packaging/brokkr.bash-completion "$PKG/usr/share/bash-completion/completions/brokkr"

if [ -n "$MIDGARD" ]; then
    for kind in debug release tests; do
        test -f "midgard/libgymidgard_${kind}.a" || { echo "make-deb: no midgard/libgymidgard_${kind}.a, build the midgard targets first" >&2; exit 1; }
        install -D -m 0644 "midgard/libgymidgard_${kind}.a" "$PKG/usr/lib/libgymidgard-${kind}_${SHORT}.a"
    done
    mkdir -p "$PKG/usr/include/ymir/$SHORT"
    cp -r midgard/midgard/. "$PKG/usr/include/ymir/$SHORT/"
fi

if [ -n "$YMIRFMT" ]; then
    test -x ymirfmt/bin/ymirfmt || { echo "make-deb: no ymirfmt/bin/ymirfmt, build the ymirfmt.cli target first" >&2; exit 1; }
    install -D -m 0755 ymirfmt/bin/ymirfmt "$PKG/usr/bin/ymirfmt"
    install -D -m 0644 packaging/ymirfmt.bash-completion "$PKG/usr/share/bash-completion/completions/ymirfmt"
fi

mkdir -p "$PKG/DEBIAN" "$OUT"
sed -e "s/@VERSION@/$VERSION/" -e "s/@LLVM_VERSION@/$LLVM/" packaging/control.in > "$PKG/DEBIAN/control"
DEB="$OUT/brokkr_${VERSION}_amd64.deb"
dpkg-deb --build --root-owner-group "$PKG" "$DEB" > /dev/null
echo "$DEB"
