#!/usr/bin/env bash
# Run the unit tests and make a coverage report for lib/effects.
# Needs: platformio, gcovr. Output: coverage/index.html and a summary.
set -euo pipefail
cd "$(dirname "$0")/.."

rm -rf coverage && mkdir -p coverage
find .pio/build/native -name '*.gcda' -delete 2>/dev/null || true

pio test -e native

# Search only the native build: other folders (e.g. git worktrees) can hold old data.
gcovr --root . --filter 'lib/' .pio/build/native \
  --html-details coverage/index.html \
  --xml coverage/coverage.xml \
  --print-summary \
  --fail-under-line "${MIN_LINE_COVERAGE:-90}"
