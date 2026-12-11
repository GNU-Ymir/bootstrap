#!/usr/bin/env bash
# Prints the brokkr release the first stage of the build of <version> starts from: the last
# release of the minor before its own (1.19.0 and 1.19.1 from the last 1.18.*, 2.0.0 from the last
# 1.*.*), so that a minor and all of its patches are bootstrapped by the same compiler. Never one
# before 1.18.0, the first brokkr release: the releases before it were of gyc.
#
#   usage: stage0-version.sh <version>
set -euo pipefail

VERSION="${1:?usage: stage0-version.sh <version>}"
FIRST_BROKKR=1.18.0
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

if [ "$(printf '%s\n%s\n' "$STAGE0" "$FIRST_BROKKR" | sort -V | head -1)" != "$FIRST_BROKKR" ]; then
  STAGE0="$FIRST_BROKKR"
fi

echo "$STAGE0"
