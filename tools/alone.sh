#!/usr/bin/env bash
# Run a speed measurement while no build or bake is running, so the numbers can be trusted.
# Usage: tools/alone.sh <command...>     e.g. tools/alone.sh tools/godot.sh --path game -s tools/perf.gd
set -euo pipefail
source "$(dirname "$0")/env.sh"
exec flock -x -w 900 "$QUIET_LOCK" "$@"
