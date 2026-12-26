#!/usr/bin/env bash
# Build the chemistry library and its tests, or the Godot extension.
# Usage: tools/build.sh [core|extension|sanitize|all]
# sanitize builds the library tests with checks for memory errors and undefined behaviour.
set -euo pipefail
source "$(dirname "$0")/env.sh"
what="${1:-all}"

build() { # build <directory> <cmake options...>
    local dir="$CHEMLAB_ROOT/build/$1"; shift
    mkdir -p "$dir"
    # One build per directory at a time: Ninja does not guard against two at once.
    flock -w 900 "$dir/.lock" flock -s -w 900 "$QUIET_LOCK" bash -c '
        dir="$1"; shift
        log="$dir/configure.log"
        cmake -S "$CHEMLAB_ROOT" -B "$dir" -G Ninja "$@" >"$log" 2>&1 || { tail -40 "$log"; exit 1; }
        nice -n 5 cmake --build "$dir" -j2
    ' _ "$dir" "$@"
}

case "$what" in
    core) build core ;;
    extension) build extension -DCHEMLAB_BUILD_TESTS=OFF -DCHEMLAB_BUILD_EXTENSION=ON ;;
    all) build core; build extension -DCHEMLAB_BUILD_TESTS=OFF -DCHEMLAB_BUILD_EXTENSION=ON ;;
    sanitize)
        # Fedora ships the sanitizer runtimes separately. A copy may be in .tools/sanitizers.
        runtime="$CHEMLAB_ROOT/.tools/sanitizers"
        flags="-fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer -g -O1"
        build sanitize -DCMAKE_BUILD_TYPE=Debug "-DCMAKE_C_FLAGS=$flags" "-DCMAKE_CXX_FLAGS=$flags" \
            "-DCMAKE_EXE_LINKER_FLAGS=-L$runtime -Wl,-rpath,$runtime" ;;
    *) echo "usage: tools/build.sh [core|extension|sanitize|all]" >&2; exit 2 ;;
esac
