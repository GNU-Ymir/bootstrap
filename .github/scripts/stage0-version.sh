#!/usr/bin/env bash
# Prints the compiler the first stage of the build of <version> starts from, as `<name> <version>`
# of a `[compiler]` table: PINNED while it is set, otherwise the brokkr release of the last minor
# before its own (1.20.0 and 1.20.1 from the last 1.19.*, 2.0.0 from the last 1.*.*), so that a
# minor and all of its patches are bootstrapped by the same compiler.
#
#   usage: stage0-version.sh <version>
set -euo pipefail

VERSION="${1:?usage: stage0-version.sh <version>}"
PINNED="gyc 1.18.0"

if [ -n "$PINNED" ]; then
  echo "$PINNED"
  exit 0
fi

IFS=. read -r MAJOR MINOR _ <<< "$VERSION"
if [ "$MINOR" -gt 0 ]; then
  PATTERN="^${MAJOR}\.$((MINOR - 1))\.[0-9]+$"
else
  PATTERN="^$((MAJOR - 1))\.[0-9]+\.[0-9]+$"
fi

STAGE0="$(git tag -l | grep -E "$PATTERN" | sort -V | tail -1 || true)"
if [ -z "$STAGE0" ]; then
  echo "stage0-version.sh: no release matches ${PATTERN} to build ${VERSION} from" >&2
  exit 1
fi

echo "brokkr $STAGE0"
