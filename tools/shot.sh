#!/usr/bin/env bash
# Save a picture of a scene in the game, drawn offscreen on the real GPU.
# Usage: tools/shot.sh res://path/scene.tscn /absolute/out.png [--from=x,y,z --at=x,y,z --fov=60 --wait=0.5]
set -euo pipefail
source "$(dirname "$0")/env.sh"
scene="$1"; out="$2"; shift 2
rm -f "$out"
timeout 90 "$CHEMLAB_ROOT/tools/godot.sh" --path "$CHEMLAB_ROOT/game" -s "$CHEMLAB_ROOT/tools/shot.gd" -- \
    "--scene=$scene" "--out=$out" "$@" || true
[ -s "$out" ] && echo "saved $out" || { echo "no picture was saved" >&2; exit 1; }
