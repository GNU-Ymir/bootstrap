#!/bin/sh
#
# Prints the toolchain gyllir.toml declares, as the build-args of the Dockerfile:
#   - GYLLIR_VERSION: the release of its [gyllir] table
#   - LLVM_VERSION: the major of the LLVM-<major> library brokkr links
#
#   usage: tools/toolchain-versions.sh
set -eu

cd "$(dirname "$0")/.."

GYLLIR=$(sed -nE '/^\[gyllir\]/,/^\[/ s/^version *= *"([^"]+)".*/\1/p' gyllir.toml)
LLVM=$(sed -nE 's/^libraries *=.*"LLVM-([0-9]+)".*/\1/p' gyllir.toml)

test -n "$GYLLIR" || { echo "toolchain-versions: no [gyllir] version in gyllir.toml" >&2; exit 1; }
test -n "$LLVM" || { echo "toolchain-versions: no LLVM-<major> library in gyllir.toml" >&2; exit 1; }

printf 'GYLLIR_VERSION=%s\nLLVM_VERSION=%s\n' "$GYLLIR" "$LLVM"
