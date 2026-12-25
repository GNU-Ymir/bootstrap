#!/bin/sh
#
# Builds brokkr/.target/native/libbrokkr-native.a from brokkr/native/native.cc, for the LLVM gyllir.toml names.
# LLVM_PREFIX is the root of that LLVM, /usr/lib/llvm-<major> when unset.
# Run automatically as a pre-build command, see gyllir.toml: it does nothing for another target than brokkr, nor when
# the archive is newer than its sources.
#
#   usage: tools/build-native.sh [<target>]
set -eu

[ "${1:-brokkr}" = brokkr ] || exit 0

cd "$(dirname "$0")/.."

MAJOR=$(tools/toolchain-versions.sh | sed -n 's/^LLVM_VERSION=//p')
PREFIX=${LLVM_PREFIX:-/usr/lib/llvm-$MAJOR}
SRC=brokkr/native/native.cc
DIR=brokkr/.target/native
OUT=$DIR/libbrokkr-native.a

if [ -f "$OUT" ] && [ "$OUT" -nt "$SRC" ] && [ "$OUT" -nt "$0" ]; then
    exit 0
fi

mkdir -p "$DIR"
TMP=$(mktemp -d "$DIR/build.XXXXXX")
trap 'rm -rf "$TMP"' EXIT

"${CXX:-c++}" -std=c++17 -O2 -fPIC -fno-rtti -fno-exceptions -I"$PREFIX/include" -c "$SRC" -o "$TMP/native.o"
ar rcs "$TMP/native.a" "$TMP/native.o"
mv "$TMP/native.a" "$OUT"
