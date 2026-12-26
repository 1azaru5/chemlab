#!/usr/bin/env bash
# Build the whole room: geometry, textures, baked light and room.tscn.
# Usage: art/room/build.sh [light map size] [passes] [samples per pass]
#   art/room/build.sh 512 2 16      a quick look, a few minutes
#   art/room/build.sh 2048 8 32     the final version, best left alone in the background
# Finished passes are kept in build/room. Delete build/room/sum_* after changing the geometry
# or the lights, or the old light is mixed into the new.
set -euo pipefail
cd "$(dirname "$0")/../.."
size="${1:-2048}"; passes="${2:-8}"; samples="${3:-32}"
run() { tools/blender.sh art/room/build.py "$@" 2>&1 | grep -E "^(textures|geometry|bake|pano|grid|finish):|Error|error" || true; }
mkdir -p build/room
run textures
run outside
run geometry --size="$size"
for pass in $(seq "$passes"); do
    for atlas in shell furniture; do run bake --atlas="$atlas" --size="$size" --samples="$samples" --seed="$pass"; done
done
run pano
run grid --samples=512
run finish --size="$size"
.tools/godot --headless --path game --import >/dev/null 2>&1 || true
tools/godot.sh --path game -s "$PWD/art/room/assemble.gd" | grep -E "^room:|SCRIPT ERROR|Could not"
