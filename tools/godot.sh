#!/usr/bin/env bash
# Run Godot on the real GPU without opening a window on the desktop or making a sound.
# Prints only Godot's own output and returns Godot's exit code.
# Usage: tools/godot.sh [Godot arguments]     e.g. tools/godot.sh --path game
set -euo pipefail
source "$(dirname "$0")/env.sh"
work="$(mktemp -d)"
trap 'rm -rf "$work"' EXIT
mkfifo "$work/output"
cat "$work/output" &
reader=$!
# Godot's output goes through the pipe, so the compositor's own messages can be dropped.
gamescope --backend headless -W 1366 -H 768 -r 1000 -- \
    bash -c 'work="$1"; shift; "$@" >"$work/output" 2>&1; echo $? >"$work/status"' _ \
    "$work" "$GODOT" --audio-driver Dummy --resolution 1366x768 "$@" >/dev/null 2>&1 || true
if [ ! -s "$work/status" ]; then
    kill "$reader" 2>/dev/null || true
    echo "tools/godot.sh: Godot did not run to the end" >&2
    exit 1
fi
wait "$reader" || true
exit "$(cat "$work/status")"
