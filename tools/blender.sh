#!/usr/bin/env bash
# Run a Blender Python script without a window.
# Usage: tools/blender.sh art/script.py [arguments for the script]
set -euo pipefail
source "$(dirname "$0")/env.sh"
script="$1"; shift
exec flock -s -w 900 "$QUIET_LOCK" nice -n 5 "$BLENDER" --background --factory-startup --python-exit-code 1 --python "$script" -- "$@"
