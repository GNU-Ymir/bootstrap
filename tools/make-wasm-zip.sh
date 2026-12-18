#!/bin/sh
#
# Packages the midgard of WebAssembly of this tree into <out-dir>/midgard-wasm32-wasip1_<version>.zip and prints its path:
# the midgard/libgymidgard_wasm_*.a archives as lib/wasm32-wasip1/libgymidgard-<kind>_<major.minor>.a, where an
# installed brokkr searches them for `--target wasm32-wasip1` once the zip is extracted into its prefix (`unzip -d /usr`).
#
#   usage: tools/make-wasm-zip.sh <out-dir>
set -eu

OUT=${1:?usage: tools/make-wasm-zip.sh <out-dir>}
TRIPLE=wasm32-wasip1
VERSION=$(sed -nE '/^\[/q; s/^version = "([0-9]+\.[0-9]+\.[0-9]+)".*/\1/p' gyllir.toml)
SHORT=${VERSION%.*}

test -n "$VERSION" || { echo "make-wasm-zip: could not read 'version' from gyllir.toml" >&2; exit 1; }

PKG=$(mktemp -d)
trap 'rm -rf "$PKG"' EXIT

for kind in debug release tests; do
    test -f "midgard/libgymidgard_wasm_${kind}.a" || { echo "make-wasm-zip: no midgard/libgymidgard_wasm_${kind}.a, build the midgard wasm targets first" >&2; exit 1; }
    install -D -m 0644 "midgard/libgymidgard_wasm_${kind}.a" "$PKG/lib/$TRIPLE/libgymidgard-${kind}_${SHORT}.a"
done

mkdir -p "$OUT"
ZIP="$(cd "$OUT" && pwd)/midgard-${TRIPLE}_${VERSION}.zip"
rm -f "$ZIP"
(cd "$PKG" && zip -qr "$ZIP" lib)
echo "$ZIP"
