#!/usr/bin/env bash
# Prints a markdown changelog for the release workflows: one entry per pull request landed on the
# released branch between the previous release tag and the ref being released, and per commit
# merged there by hand. Only the commits of the branch itself are walked, never the ones inside a
# merged PR.
#
# The PRs merged by a commit are asked to GitHub: merging a stack leaves a single commit titled
# after the top PR, every PR of the stack naming it as its merge commit, so the others are nowhere
# in the history. A commit no PR names - or every commit, with --no-github or when gh fails - is
# read from its message instead: `Merge pull request #N`, `<title> (#N)`, or its bare subject.
#
# A title must read `[YMI-XXX][kind] Log`, where `YMI-XXX` is the Linear issue and `[kind]` is
# optional, defaulting to a feature. Recognised kinds: feat/feature, fix, perf, refactor, doc(s),
# test(s), chore/ci/build/style, breaking. A PR whose title does not follow that format - no
# issue key, or a kind that is not in the list - is left out of the changelog; each skip is
# reported on stderr so it shows up in the release job log. A plain commit with no issue key
# (a release bump, a chore pushed directly) is not a change of its own and is skipped silently.
#
# Usage:
#   changelog.sh [--since <ref>] [--to <ref>] [--no-github]   # the changelog itself
#   changelog.sh [--to <ref>] --print-base      # just the resolved base tag (empty if none)
#   changelog.sh [--to <ref>] --print-bump      # the release the range makes: minor (a feature or a
#                                               # breaking change), patch (fixes only), or nothing
#
# With no --since, the base is the most recent `<major>.<minor>.<patch>` tag reachable from --to
# (`preview` and `cxx` are not matched): release.yml calls it before creating the tag it releases.
#
# @warning: needs the full history, so the workflow must check out with `fetch-depth: 0`, and a
# GH_TOKEN reading the pull requests of the repository.
set -euo pipefail

TO="HEAD"
FROM=""
FROM_SET=0
PRINT_BASE=0
PRINT_BUMP=0
GITHUB=1

while [ $# -gt 0 ]; do
  case "$1" in
    --since) FROM="${2-}"; FROM_SET=1; shift 2 ;;
    --to) TO="${2-}"; shift 2 ;;
    --print-base) PRINT_BASE=1; shift ;;
    --print-bump) PRINT_BUMP=1; shift ;;
    --no-github) GITHUB=0; shift ;;
    *) echo "changelog.sh: unknown argument: $1" >&2; exit 1 ;;
  esac
done

if [ "$FROM_SET" -eq 0 ]; then
  FROM="$(git describe --tags --abbrev=0 --match '[0-9]*.[0-9]*.[0-9]*' "$TO" 2>/dev/null || true)"
fi

if [ "$PRINT_BASE" -eq 1 ]; then
  echo "$FROM"
  exit 0
fi

if [ -n "$FROM" ]; then
  RANGE="${FROM}..${TO}"
else
  # No release tag yet: the changelog covers the whole history.
  RANGE="$TO"
fi

# The merged PRs, one `<merge commit>\037#<number>\037<title>` line each, the highest number first.
# The search by date only bounds what is fetched: a PR counts when its merge commit is in the range.
PRS="$(mktemp)"
trap 'rm -f "$PRS"' EXIT
LIMIT=2000

if [ "$GITHUB" -eq 1 ]; then
  SEARCH=()
  if [ -n "$FROM" ]; then
    SEARCH=(--search "merged:>=$(TZ=UTC git log -1 --date=format-local:%Y-%m-%d --format=%cd "$FROM")")
  fi
  if gh pr list --state merged "${SEARCH[@]}" --limit "$LIMIT" --json number,title,mergeCommit \
       --jq 'sort_by(-.number) | .[] | select(.mergeCommit != null)
             | "\(.mergeCommit.oid)\u001f#\(.number)\u001f\(.title)"' > "$PRS"; then
    if [ "$(wc -l < "$PRS")" -ge "$LIMIT" ]; then
      echo "changelog: more than $LIMIT merged pull requests, the older ones are read from git" >&2
    fi
  else
    echo "changelog: cannot list the pull requests with gh, the changelog is read from git alone" >&2
    : > "$PRS"
  fi
fi

# --first-parent so only the commits made *on* the released branch are walked, never the ones of a
# merged branch nor the merges it took from master along the way. Both the subject and the body are
# needed to recover the title - which of the two holds it depends on the merge shape, see below - hence
# \037 (unit separator) between the fields and \036 (record separator) between commits: neither
# can appear in a commit message.
git log --first-parent --pretty=format:'%H%x1f%h%x1f%s%x1f%b%x1e' "$RANGE" | awk -v bump="$PRINT_BUMP" -v prfile="$PRS" '
function trim(s) {
  gsub(/^[ \t\r\n]+|[ \t\r\n]+$/, "", s)
  return s
}

# The first non-empty line of a commit body, trimmed.
function firstLine(s,   cnt, lines, i, line) {
  cnt = split(s, lines, "\n")
  for (i = 1; i <= cnt; i++) {
    line = trim(lines[i])
    if (line != "") return line
  }
  return ""
}

function skip(ref, sha, why) {
  print "changelog: ignoring " ref " (" sha "), " why > "/dev/stderr"
  skipped++
}

# Files the change titled `head` under its kind. `ref` is what the entry links to, a PR number or
# the hash of the commit; a title with no issue key is reported only when it is the one of a PR.
function entry(ref, sha, head, isPr,   rest, ticket, kind, text, candidate, type) {
  # A PR whose title cannot be recovered is still a change - say so rather than dropping it
  # without a trace, which is how a missing PR goes unnoticed.
  if (head == "") {
    if (isPr) skip(ref, sha, "no pull request title in the merge commit")
    return
  }

  # `[YMI-XXX][kind] Log`, the kind being optional.
  rest = head; ticket = ""; kind = ""; text = head

  if (match(rest, /^\[[^]]+\]/)) {
    candidate = substr(rest, RSTART + 1, RLENGTH - 2)
    if (candidate ~ /^[A-Za-z]+-[0-9]+$/) {
      ticket = toupper(candidate)
      rest = substr(rest, RSTART + RLENGTH)
      sub(/^[ \t]+/, "", rest)

      if (match(rest, /^\[[^]]*\]/)) {
        kind = tolower(substr(rest, RSTART + 1, RLENGTH - 2))
        rest = substr(rest, RSTART + RLENGTH)
        sub(/^[ \t]+/, "", rest)
      }

      text = rest
    }
  }

  text = trim(text)

  # Off-format PR titles are dropped rather than guessed at, but never silently: the skip goes to
  # stderr so the release job log says which PRs were left out of the notes.
  if (ticket == "") {
    if (isPr) skip(ref, sha, "title does not start with an issue key: " head)
    return
  }

  if (kind == "") {
    # A kind-less title is a feature, as agreed in the PR title convention.
    type = "feat"
  } else if (kind in kinds) {
    type = kinds[kind]
  } else {
    skip(ref, sha, "unknown kind [" kind "]: " head)
    return
  }

  if (text == "") {
    skip(ref, sha, "title has no text after its tags: " head)
    return
  }

  body[type] = body[type] "- **" ticket "** " text " (" ref ")\n"
  count++
}

BEGIN {
  while ((getline line < prfile) > 0) {
    split(line, f, "\037")
    merged[f[1]] = merged[f[1]] f[2] "\037" f[3] "\036"
  }
  close(prfile)

  RS = "\036"
  FS = "\037"

  n = split("breaking feat fix perf refactor docs test chore", order, " ")
  title["breaking"] = "Breaking changes"
  title["feat"]     = "Features"
  title["fix"]      = "Bug fixes"
  title["perf"]     = "Performance"
  title["refactor"] = "Refactoring"
  title["docs"]     = "Documentation"
  title["test"]     = "Tests"
  title["chore"]    = "Chores"

  kinds["feat"] = "feat"; kinds["feature"] = "feat"
  kinds["fix"] = "fix"; kinds["bugfix"] = "fix"; kinds["bug"] = "fix"
  kinds["perf"] = "perf"
  kinds["refactor"] = "refactor"
  kinds["doc"] = "docs"; kinds["docs"] = "docs"
  kinds["test"] = "test"; kinds["tests"] = "test"
  kinds["chore"] = "chore"; kinds["ci"] = "chore"; kinds["build"] = "chore"; kinds["style"] = "chore"
  kinds["breaking"] = "breaking"; kinds["break"] = "breaking"
}

{
  oid = $1; sha = $2; subj = $3; msg = $4
  gsub(/^[\n\r]+/, "", oid)
  if (oid == "") next

  if (oid in merged) {
    cnt = split(merged[oid], prs, "\036")
    for (i = 1; i < cnt; i++) {
      split(prs[i], pr, "\037")
      entry(pr[1], sha, trim(pr[2]), 1)
    }
    next
  }

  # GitHub writes a pull request in one of two shapes, and this repository has both:
  #   - `Merge pull request #N from owner/branch`, the PR title being the first body line;
  #   - `<PR title> (#N)`, a merge or a squash, the body holding the PR description instead.
  # Any other commit - a merge by hand, a rebased stack - is its own title, referenced by its hash.
  if (match(subj, /^Merge pull request #[0-9]+/)) {
    match(subj, /#[0-9]+/)
    entry(substr(subj, RSTART, RLENGTH), sha, firstLine(msg), 1)
  } else if (match(subj, /\(#[0-9]+\)[ \t\r]*$/)) {
    ref = substr(subj, RSTART, RLENGTH)
    head = trim(substr(subj, 1, RSTART - 1))
    sub(/^\(/, "", ref); sub(/\)[ \t\r]*$/, "", ref)
    entry(ref, sha, head, 1)
  } else {
    entry(sha, sha, trim(subj), 0)
  }
}

END {
  if (bump) {
    if (("breaking" in body) || ("feat" in body)) print "minor"
    else if ("fix" in body) print "patch"
    exit
  }

  if (count == 0) {
    if (skipped > 0) {
      print "_No pull request with a conforming title in this range._"
    } else {
      print "_No pull requests merged._"
    }
    exit
  }

  first = 1
  for (i = 1; i <= n; i++) {
    s = order[i]
    if (s in body) {
      if (!first) print ""
      printf "### %s\n", title[s]
      printf "%s", body[s]
      first = 0
    }
  }
}
'
