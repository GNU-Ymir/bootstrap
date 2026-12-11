#!/usr/bin/env bash
# Prints the version the release of HEAD gets, from the pull requests merged since the last
# release tag (see changelog.sh --print-bump): a minor for a feature or a breaking change, a patch
# for fixes only, a major with --major. Prints nothing when nothing merged since makes a release.
#
#   usage: next-version.sh [--major] [--pending <pull request title>] [--patch-if-none]
#
#   --pending        counts a pull request not merged yet, the one a CI run checks
#   --patch-if-none  prints the next patch instead of nothing
set -euo pipefail

HERE="$(cd "$(dirname "$0")" && pwd)"
MAJOR_BUMP=0
PENDING=""
PATCH_IF_NONE=0

while [ $# -gt 0 ]; do
  case "$1" in
    --major) MAJOR_BUMP=1; shift ;;
    --pending) PENDING="${2-}"; shift 2 ;;
    --patch-if-none) PATCH_IF_NONE=1; shift ;;
    *) echo "next-version.sh: unknown argument: $1" >&2; exit 1 ;;
  esac
done

BASE="$(bash "$HERE/changelog.sh" --print-base)"
if [ -z "$BASE" ]; then
  echo "next-version.sh: no <major>.<minor>.<patch> tag to bump from" >&2
  exit 1
fi

# The kind of a `[KEY-N][kind] Log` title, a feature when it has none, as changelog.sh reads it.
pending_bump() {
  local kind
  if [[ "$1" =~ ^\[[A-Za-z]+-[0-9]+\](\[([^]]*)\])? ]]; then
    kind="$(echo "${BASH_REMATCH[2]}" | tr '[:upper:]' '[:lower:]')"
    case "$kind" in
      ""|feat|feature|breaking|break) echo minor ;;
      fix|bugfix|bug) echo patch ;;
    esac
  fi
}

if [ "$MAJOR_BUMP" -eq 1 ]; then
  BUMP=major
else
  BUMP="$(bash "$HERE/changelog.sh" --since "$BASE" --print-bump)"
  if [ -n "$PENDING" ] && [ "$BUMP" != minor ]; then
    PENDING_BUMP="$(pending_bump "$PENDING")"
    BUMP="${PENDING_BUMP:-$BUMP}"
  fi
  if [ -z "$BUMP" ] && [ "$PATCH_IF_NONE" -eq 1 ]; then
    BUMP=patch
  fi
fi

IFS=. read -r MAJOR MINOR PATCH <<< "$BASE"
case "$BUMP" in
  major) echo "$((MAJOR + 1)).0.0" ;;
  minor) echo "${MAJOR}.$((MINOR + 1)).0" ;;
  patch) echo "${MAJOR}.${MINOR}.$((PATCH + 1))" ;;
  "") ;;
esac
