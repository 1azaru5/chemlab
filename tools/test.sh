#!/usr/bin/env bash
# Build and run the chemistry library tests, two at a time.
# Usage: tools/test.sh [--sanitize] [pattern]     e.g. tools/test.sh equilibrium
set -euo pipefail
source "$(dirname "$0")/env.sh"
kind=core
if [ "${1:-}" = "--sanitize" ]; then kind=sanitize; shift; fi
"$CHEMLAB_ROOT/tools/build.sh" "$kind" | tail -n 3
ctest --test-dir "$CHEMLAB_ROOT/build/$kind" --output-on-failure -j2 ${1:+-R "$1"}
