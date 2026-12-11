#!/usr/bin/env bash
#
# Renders the log of the `-cov` run of a test executable into $GITHUB_STEP_SUMMARY: its coverage
# report with a badge on success, the raw log on failure.
#
#   usage: coverage-summary.sh <log-file> <outcome of the step that produced it> [<test executable>]

set -uo pipefail

LOG="${1:?usage: coverage-summary.sh <log-file> <outcome>}"
OUTCOME="${2:-failure}"
RUNNER="${3:-ymirc.test}"
SUMMARY="${GITHUB_STEP_SUMMARY:-/dev/stdout}"

if [ ! -f "$LOG" ]; then
    echo "## No test output" >> "$SUMMARY"
    exit 0
fi

# The test runner writes NUL bytes into its output; left in, every grep below treats the log as
# binary and answers "binary file matches" instead of giving back the line.
CLEAN="$(tr -d '\000' < "$LOG" | sed -E 's/\x1b\[[0-9;]*m//g')"

if [ "$OUTCOME" != "success" ]; then
    {
        echo "## Tests failed - no coverage report"
        echo
        echo '```'
        echo "$CLEAN"
        echo '```'
    } >> "$SUMMARY"
    exit 0
fi

HEADER_LINE="$(echo "$CLEAN" | grep -n 'COVERAGE' | head -1 | cut -d: -f1)"
if [ -z "$HEADER_LINE" ]; then
    {
        echo "## Coverage report missing"
        echo
        echo "The tests passed but \`${RUNNER} -cov\` printed no COVERAGE section."
        echo
        echo '```'
        echo "$CLEAN"
        echo '```'
    } >> "$SUMMARY"
    echo "::warning::${RUNNER} printed no coverage report"
    exit 0
fi

REPORT="$(echo "$CLEAN" | tail -n "+$((HEADER_LINE - 1))")"
TOTAL_LINE="$(echo "$CLEAN" | grep -E 'TOTAL:' | tail -1)"
TOTAL_PCT="$(echo "$TOTAL_LINE" | grep -oE '^\[[0-9]+%\]' | tr -d '[]')"
TOTAL_NUM="${TOTAL_PCT%\%}"

if [ -z "$TOTAL_NUM" ]; then
    BADGE_COLOR="lightgrey"
    TOTAL_NUM="unknown"
elif [ "$TOTAL_NUM" -lt 50 ]; then
    BADGE_COLOR="red"
elif [ "$TOTAL_NUM" -gt 95 ]; then
    BADGE_COLOR="brightgreen"
else
    BADGE_COLOR="yellow"
fi

{
    echo "## Coverage ![coverage](https://img.shields.io/badge/coverage-${TOTAL_NUM}%25-${BADGE_COLOR})"
    echo
    echo '```'
    echo "$REPORT"
    echo '```'
} >> "$SUMMARY"
