#!/usr/bin/env bash
# Pack the Linux release as a Flatpak, one file that `flatpak install` takes.
# Usage: tools/flatpak.sh     after tools/export.sh linux
# Result: build/release/ChemLab-<version>-x86_64.flatpak
#
# Needs flatpak with org.freedesktop.Platform and org.freedesktop.Sdk, both in the version below.
set -euo pipefail
source "$(dirname "$0")/env.sh"
app="io.github._1azaru5.chemlab"
runtime="26.08"
version="$(sed -n 's/^project(ChemLab VERSION \([0-9.]*\).*/\1/p' "$CHEMLAB_ROOT/CMakeLists.txt")"
release="$CHEMLAB_ROOT/build/release/ChemLab-$version-linux-x86_64"
bundle="$CHEMLAB_ROOT/build/release/ChemLab-$version-x86_64.flatpak"
here="$CHEMLAB_ROOT/packages/flatpak"
stage="$CHEMLAB_ROOT/build/flatpak"
[ -x "$release/ChemLab.x86_64" ] || { echo "run tools/export.sh linux first" >&2; exit 1; }
grep -q "<release version=\"$version\"" "$here/$app.metainfo.xml" || { echo "$app.metainfo.xml does not list version $version" >&2; exit 1; }
desktop-file-validate "$here/$app.desktop"

rm -rf "$stage/app" "$stage/repo"
mkdir -p "$stage"
flatpak build-init "$stage/app" "$app" org.freedesktop.Sdk org.freedesktop.Platform "$runtime"
files="$stage/app/files"
mkdir -p "$files/chemlab" "$files/bin"
cp -r "$release/." "$files/chemlab/"
printf '#!/bin/sh\nexec /app/chemlab/ChemLab.x86_64 "$@"\n' >"$files/bin/chemlab"
chmod 755 "$files/bin/chemlab"
install -Dm644 "$here/$app.desktop" "$files/share/applications/$app.desktop"
install -Dm644 "$here/$app.metainfo.xml" "$files/share/metainfo/$app.metainfo.xml"
for size in 64 256 512; do
    install -Dm644 "$CHEMLAB_ROOT/docs/pictures/logo/icon-$size.png" "$files/share/icons/hicolor/${size}x$size/apps/$app.png"
done

# No network and no files, except the folder that the reports go into.
flatpak build-finish "$stage/app" --command=chemlab --share=ipc --socket=x11 --device=dri --socket=pulseaudio \
    --filesystem=xdg-documents/ChemLab:create
flatpak build-export "$stage/repo" "$stage/app" stable
flatpak build-bundle --runtime-repo=https://dl.flathub.org/repo/flathub.flatpakrepo "$stage/repo" "$bundle" "$app" stable
if grep -rqaF -e "$CHEMLAB_ROOT" ${USER:+-e "$USER"} "$stage/app"; then
    echo "the package contains the name or a path of the person who built it" >&2; exit 1
fi
du -sh "$bundle"
