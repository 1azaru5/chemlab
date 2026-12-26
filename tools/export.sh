#!/usr/bin/env bash
# Build ChemLab for Linux x86_64, ready to be given to others.
# Usage: tools/export.sh
# Result: build/release/ChemLab-<version>-linux-x86_64/ and the same as .tar.gz.
#
# The first run fetches Godot's export template into .tools/ (30 MB). The game is exported from a
# copy without its tests, so nothing in game/ changes.
set -euo pipefail
source "$(dirname "$0")/env.sh"
stage="$CHEMLAB_ROOT/build/export"
project="$stage/project"
version="$(sed -n 's/^project(ChemLab VERSION \([0-9.]*\).*/\1/p' "$CHEMLAB_ROOT/CMakeLists.txt")"
name="ChemLab-$version-linux-x86_64"
out="$CHEMLAB_ROOT/build/release/$name"
mkdir -p "$project" "$stage/home/godot/export_templates" "$out"
exec 9>"$stage/.lock"
flock -w 900 9

# 1. The export template for exactly this engine.
engine="$("$GODOT" --version | grep -oE '^[0-9.]+\.[a-z]+[0-9]*')"
templates="$CHEMLAB_ROOT/.tools/export-templates/$engine"
if [ ! -x "$templates/linux_release.x86_64" ]; then
    echo "fetching the export template for Godot $engine"
    python3 - "$engine" "$templates" <<'PYTHON'
#!/usr/bin/env python3
"""Fetch Godot's Linux export template without downloading all the others.

Godot publishes its export templates as one zip archive of more than a gigabyte. This reads the
archive's table of contents and then only the wanted files, with HTTP range requests, from the
official release. Each file is checked against the checksum in the archive, and version.txt
against the engine the template is for.

Usage: tools/fetch_export_template.py <engine version, e.g. 4.8.stable> <folder>
"""
import io
import pathlib
import sys
import urllib.request
import zipfile

URL = "https://github.com/godotengine/godot/releases/download/{0}/Godot_v{0}_export_templates.tpz"
AGENT = {"User-Agent": "Mozilla/5.0 (compatible; fetch)"}
CHUNK = 4 << 20


class RemoteFile(io.RawIOBase):
    """A file on a web server, read in pieces."""

    def __init__(self, url):
        with urllib.request.urlopen(urllib.request.Request(url, headers=AGENT, method="HEAD"), timeout=60) as answer:
            self.url, self.size = answer.url, int(answer.headers["Content-Length"])
        self.position = 0

    def readable(self):
        return True

    def seekable(self):
        return True

    def tell(self):
        return self.position

    def seek(self, offset, whence=io.SEEK_SET):
        self.position = [0, self.position, self.size][whence] + offset
        return self.position

    def readinto(self, buffer):
        last = min(self.position + len(buffer), self.size) - 1
        if last < self.position:
            return 0
        headers = {**AGENT, "Range": f"bytes={self.position}-{last}"}
        with urllib.request.urlopen(urllib.request.Request(self.url, headers=headers), timeout=60) as answer:
            if answer.status != 206:
                sys.exit("the server does not send parts of files")
            data = answer.read()
        buffer[: len(data)] = data
        self.position += len(data)
        return len(data)


def main():
    version, folder = sys.argv[1], pathlib.Path(sys.argv[2])
    number, _, status = version.rpartition(".")
    with zipfile.ZipFile(io.BufferedReader(RemoteFile(URL.format(f"{number}-{status}")), CHUNK)) as archive:
        found = archive.read("templates/version.txt").decode().strip()
        if found != version:
            sys.exit(f"the templates are for Godot {found}, not {version}")
        folder.mkdir(parents=True, exist_ok=True)
        name = "linux_release.x86_64"
        part = folder / (name + ".part")
        # zipfile raises BadZipFile when the checksum in the archive does not match.
        with archive.open("templates/" + name) as source, part.open("wb") as target:
            while block := source.read(CHUNK):
                target.write(block)
        part.chmod(0o755)
        part.rename(folder / name)
    (folder / "version.txt").write_text(found + "\n")
    print(f"fetched {folder / name}")


if __name__ == "__main__":
    main()
PYTHON
fi
case "$("$templates/linux_release.x86_64" --version 9>&-)" in
    "$engine".*) ;;
    *) echo "the export template is not for Godot $engine" >&2; exit 1 ;;
esac

# 2. A copy of the project without tests and previews. It starts with the menu directly, where
#    lab.tscn would load the room first.
rsync -a --delete --exclude=/.godot --exclude=/bin --exclude=/data --exclude=tests/ --exclude=/scenes/preview \
    "$CHEMLAB_ROOT/game/" "$project/"
sed -i 's|^run/main_scene=.*|run/main_scene="res://screens/main.tscn"|' "$project/project.godot"
cp "$CHEMLAB_ROOT/NOTICE" "$project/screens/notices/NOTICE.txt"
rm -rf "$project/data"

# 3. The extension, optimized and without needing new system libraries.
flock -s -w 900 "$QUIET_LOCK" bash -euc '
    dir="$CHEMLAB_ROOT/build/release-extension"
    mkdir -p "$dir"
    cmake -S "$CHEMLAB_ROOT" -B "$dir" -G Ninja -DCMAKE_BUILD_TYPE=Release -DCHEMLAB_BUILD_TESTS=OFF \
        -DCHEMLAB_BUILD_EXTENSION=ON -DCHEMLAB_PORTABLE=ON "-DCHEMLAB_GAME_DIR=$1" \
        "-DCMAKE_CXX_FLAGS=-ffile-prefix-map=$CHEMLAB_ROOT=chemlab" >"$dir/configure.log" 2>&1 \
        || { tail -40 "$dir/configure.log"; exit 1; }
    nice -n 5 cmake --build "$dir" -j2
' _ "$project" 9>&-
library="$project/bin/libchemlab.so"
glibc() { objdump -T "$1" | grep -oE 'GLIBC_[0-9.]+' | sort -Vu | tail -1; }
engine_needs="$(glibc "$templates/linux_release.x86_64")"
if [ "$(printf '%s\n' "$(glibc "$library")" "$engine_needs" | sort -V | tail -1)" != "$engine_needs" ]; then
    echo "the extension needs $(glibc "$library"), and the engine only $engine_needs" >&2; exit 1
fi
if objdump -p "$library" | grep -q 'NEEDED.*libstdc++'; then
    echo "the extension needs libstdc++ from the system" >&2; exit 1
fi

# 4. Export. Godot looks for templates and settings in a home of its own.
ln -sfn "$templates" "$stage/home/godot/export_templates/$engine"
godot() {
    XDG_DATA_HOME="$stage/home" XDG_CONFIG_HOME="$stage/home/config" XDG_CACHE_HOME="$stage/home/cache" \
        flock -s -w 900 "$QUIET_LOCK" "$GODOT" --headless --path "$project" "$@" >"$stage/godot.log" 2>&1 9>&- \
        && ! grep -E '^(SCRIPT )?ERROR' "$stage/godot.log" || { tail -40 "$stage/godot.log"; exit 1; }
}
find "$out" -mindepth 1 -delete
godot --import
godot --export-release "Linux x86_64" "$out/ChemLab.x86_64"

# 5. What people must get with it.
cat >"$stage/licences.gd" <<'GDSCRIPT'
extends SceneTree

func _initialize() -> void:
	var text := "ChemLab contains the Godot Engine, %s.\n\n%s\n" % [Engine.get_version_info().string, Engine.get_license_text()]
	text += "\nThe Godot Engine contains these parts by others:\n\n"
	for one: Dictionary in Engine.get_copyright_info():
		for part: Dictionary in one.parts:
			text += "%s: %s\n    (c) %s\n" % [one.name, part.license, "\n    (c) ".join(PackedStringArray(part.copyright))]
	var licences := Engine.get_license_info()
	for title: String in licences:
		text += "\n%s\nLicence %s\n%s\n\n%s\n" % ["-".repeat(80), title, "-".repeat(80), licences[title]]
	FileAccess.open(OS.get_cmdline_user_args()[0], FileAccess.WRITE).store_string(text)
	quit()
GDSCRIPT
mkdir "$out/licences"
godot -s "$stage/licences.gd" -- "$out/licences/Godot-Engine.txt"
cp "$CHEMLAB_ROOT/.tools/godot-cpp/LICENSE.md" "$out/licences/godot-cpp.txt"
cp "$CHEMLAB_ROOT/core/third_party/yyjson/LICENSE" "$out/licences/yyjson.txt"
cp "$CHEMLAB_ROOT/docs/data-licences.md" "$out/licences/data-licences.md"
cp "$CHEMLAB_ROOT/game/screens/notices/source-sans.txt" "$out/licences/source-sans.txt"
cp "$CHEMLAB_ROOT/LICENSE" "$CHEMLAB_ROOT/LICENSE-assets" "$CHEMLAB_ROOT/NOTICE" "$out/"
cat >"$out/README.txt" <<TEXT
ChemLab $version for Linux x86_64

Start ChemLab.x86_64. Keep it in one folder with ChemLab.pck and libchemlab.so.
It needs OpenGL 3.3. Nothing has to be installed.
The keys are listed in the program: press Esc in the lab.

ChemLab is for learning. Do not plan real experiments with it.

LICENSE         the program (MIT)
LICENSE-assets  the 3D models, pictures, light maps and sounds (CC BY 4.0)
NOTICE          notices of the typeface and of the sources the data was taken from
licences/       the Godot Engine and the libraries in it, the typeface, and the licences of the data
TEXT
for file in ChemLab.x86_64 ChemLab.pck libchemlab.so licences/Godot-Engine.txt; do
    [ -s "$out/$file" ] || { echo "$file is missing from the release" >&2; exit 1; }
done
if grep -rqaF -e "$CHEMLAB_ROOT" ${USER:+-e "$USER"} "$out"; then
    echo "the release contains the name or a path of the person who built it" >&2; exit 1
fi
tar -C "$CHEMLAB_ROOT/build/release" --owner=0 --group=0 --numeric-owner -czf "$out.tar.gz" "$name"
du -sh "$out" "$out.tar.gz"
