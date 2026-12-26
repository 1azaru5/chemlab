# CMake, doctest and plain JSON data files

The chemistry library and the Godot extension share one CMake build, driven by Ninja. Tests use doctest, with one executable per test file. Chemistry data lives in `/data` as JSON that people can read, review and diff, and is parsed with yyjson. Both dependencies are MIT-licensed, vendored in `core/third_party`, and small enough to build in seconds on the minimum-spec laptop.

## Considered Options

- **SCons** (godot-cpp's default): would mean a second build system just for the extension, since the library has to build without Godot.
- **Catch2 and nlohmann/json:** more features, but much slower to compile.
- **SQLite or a binary format for data:** changes to values and their sources could not be reviewed in a diff.

## Consequences

- Every numeric value in `/data` carries a unit and a `source` key that points into `data/sources.json`. `tools/check_data.py` fails if either is missing.
- The build copies `/data` into `game/data` so the exported game can read it. Edit `/data` only.
- Reports are exported as a single self-contained HTML file, which any browser can open or print to PDF.
