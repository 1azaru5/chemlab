# Shared settings for the scripts in this folder. Source it, don't run it.
CHEMLAB_ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
export CHEMLAB_ROOT
export PATH="$CHEMLAB_ROOT/.tools/venv/bin:$PATH"
GODOT="${GODOT:-$CHEMLAB_ROOT/.tools/godot}"
BLENDER="${BLENDER:-$CHEMLAB_ROOT/.tools/blender}"
mkdir -p "$CHEMLAB_ROOT/build"
# Heavy jobs share this lock and speed measurements take it alone, so a build or a
# bake can never distort a measurement.
QUIET_LOCK="$CHEMLAB_ROOT/build/.quiet.lock"
