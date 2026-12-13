#!/usr/bin/env bash
# Prints the version the release of HEAD gets, from the pull requests merged since the last
# release tag (see changelog.sh --print-bump): a minor for a feature or a breaking change, a patch
# for fixes only. Prints nothing when nothing merged since makes a release.
#
#   usage: next-version.sh [--bump major|minor|patch] [--pending <pull request title>] [--patch-if-none]
#
#   --bump           the part bumped, whatever the pull requests merged since say
#   --pending        counts a pull request not merged yet, the one a CI run checks
#   --patch-if-none  prints the next patch instead of nothing
set -euo pipefail

HERE="$(cd "$(dirname "$0")" && pwd)"
FORCED=""
PENDING=""
PATCH_IF_NONE=0

while [ $# -gt 0 ]; do
  case "$1" in
    --bump) FORCED="${2-}"; shift 2 ;;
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

case "$FORCED" in
  ""|major|minor|patch) ;;
  *) echo "next-version.sh: --bump takes major, minor or patch, not '$FORCED'" >&2; exit 1 ;;
esac

if [ -n "$FORCED" ]; then
  BUMP="$FORCED"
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
