<h1>
<picture>
  <source media="(prefers-color-scheme: dark)" srcset="docs/pictures/logo/logo-on-dark.svg">
  <img alt="ChemLab" src="docs/pictures/logo/logo.svg" width="360">
</picture>
</h1>

ChemLab is a chemistry lab on your computer. You walk around in it, take glassware and bottles from the shelves, pour, heat, stir, titrate and weigh. The chemistry is calculated while you work: the amounts, the heat, the pH, what dissolves and how fast it reacts. It is for high school and university students and for hobbyists, and it is free and open source.

![The lab](docs/pictures/lab.jpg)

| | |
|---|---|
| ![Reading a burette](docs/pictures/burette.jpg) | ![The Lab Notebook](docs/pictures/lab-notebook.jpg) |
| ![The catalog](docs/pictures/catalog.jpg) | ![The periodic table](docs/pictures/periodic-table.jpg) |

There are two ways to work:

- In the Sandbox you can use any Reagent with any Apparatus. There are no goals.
- The four Guided Experiments have steps, a Lab Notebook, a grade and a report you can save:
  1. Standardizing sodium hydroxide with KHP
  2. The heat of neutralization in a coffee-cup calorimeter
  3. Sulfate by weighing barium sulfate
  4. The molar volume of hydrogen

You read the instruments yourself, with their real resolution and noise. The program also keeps a Safety Score, so wear your goggles, gloves and lab coat and use the fume hood. A severe accident ends the Session and explains what went wrong.

ChemLab is for learning. Do not plan real experiments with it. Real Reagents need supervision, a risk assessment and the safety data sheet.

## Install it

You can install ChemLab with a package manager, which also puts it in your menu and removes it cleanly: [Scoop](#windows-with-scoop) on Windows, [Flatpak](#linux-with-flatpak) on Linux. Or download a folder that you unpack and start, which needs no other software. ChemLab is designed for a laptop with two processor cores, 8 GB of memory and Intel HD Graphics 520.

### Windows with Scoop

You need 64-bit Windows 10 or 11, a graphics driver with OpenGL 3.3, and [Scoop](https://scoop.sh). Open PowerShell and run:

```powershell
scoop install git
scoop bucket add chemlab https://github.com/1azaru5/chemlab
scoop install chemlab/chemlab
```

The second line downloads this whole repository, so it takes a while. ChemLab is then in the Start menu, under Scoop Apps. To get a newer version, run `scoop update` and then `scoop update chemlab`.

### Linux with Flatpak

You need 64-bit Linux (x86_64), a graphics driver with OpenGL 3.3, and [Flatpak](https://flatpak.org/setup/).

1. Download **[ChemLab-0.1.0-x86_64.flatpak](https://github.com/1azaru5/chemlab/raw/linux-build/ChemLab-0.1.0-x86_64.flatpak)** (38 MB).
2. Open a terminal and install it. If you don't have the Freedesktop runtime yet, Flatpak offers to download it from Flathub. That is several hundred megabytes, and other programs use it too.

   ```sh
   flatpak install --user ~/Downloads/ChemLab-0.1.0-x86_64.flatpak
   ```

3. Start ChemLab from your menu, or with `flatpak run io.github._1azaru5.chemlab`. If it isn't in the menu yet, log out and in again.

This version has no access to the internet or to your files, except the folder `ChemLab` in your Documents, where it saves reports. It doesn't update itself: for a newer version, download the new file and install it the same way.

### Windows without a package manager

You need 64-bit Windows 10 or 11 and a graphics driver with OpenGL 3.3.

1. Download **[ChemLab-0.1.0-windows-x86_64.zip](https://github.com/1azaru5/chemlab/raw/windows-build/ChemLab-0.1.0-windows-x86_64.zip)** (54 MB).
2. Open your Downloads folder, right-click the zip and choose **Extract All…**, then **Extract**. Don't start the program from inside the zip: it won't find its other files.
3. Open the new folder, and in it the folder `ChemLab-0.1.0-windows-x86_64`. You can move that folder anywhere, but keep `ChemLab.exe`, `ChemLab.pck` and `chemlab.dll` together in it.
4. Double-click **ChemLab.exe**.
5. If Windows says "Windows protected your PC", choose **More info** and then **Run anyway**. That happens because the program is not signed.
6. For a shortcut, right-click `ChemLab.exe` and choose **Send to**, then **Desktop (create shortcut)**. On Windows 11, choose **Show more options** first.

So far the Windows version has only been tested with Wine on Linux. Nobody has tried it, or the Scoop package, on a real Windows computer yet.

### Linux without a package manager

You need 64-bit Linux (x86_64) with glibc 2.34 or newer (Ubuntu 22.04, Debian 12, Fedora 35 or anything later) and a graphics driver with OpenGL 3.3. `ldd --version` shows your glibc version in its first line.

1. Open a terminal and download the program (47 MB):

   ```sh
   cd ~/Downloads
   curl -LO https://github.com/1azaru5/chemlab/raw/linux-build/ChemLab-0.1.0-linux-x86_64.tar.gz
   ```

   Or download **[ChemLab-0.1.0-linux-x86_64.tar.gz](https://github.com/1azaru5/chemlab/raw/linux-build/ChemLab-0.1.0-linux-x86_64.tar.gz)** with your browser.
2. Unpack it:

   ```sh
   tar -xzf ChemLab-0.1.0-linux-x86_64.tar.gz
   ```

3. Start it:

   ```sh
   cd ChemLab-0.1.0-linux-x86_64
   ./ChemLab.x86_64
   ```

You can move the folder anywhere, but keep `ChemLab.x86_64`, `ChemLab.pck` and `libchemlab.so` together in it. If you get "Permission denied", run `chmod +x ChemLab.x86_64` once.

### The first start

1. Choose **Open the Sandbox**, or one of the Guided Experiments on the right.
2. Wait for the lab to load. The first time takes about 11 seconds on the laptop above, because the graphics driver has to prepare the shaders. After that it takes one or two seconds.
3. Press **Esc** in the lab to see all the keys. They are also listed [below](#keys).

### Remove it

- With Scoop: `scoop uninstall chemlab`, and `scoop bucket rm chemlab` for the downloaded repository.
- With Flatpak: `flatpak uninstall --delete-data io.github._1azaru5.chemlab`. This also deletes your settings, which are in `~/.var/app/io.github._1azaru5.chemlab`.
- Without a package manager: delete the folder.

Except with Flatpak, your settings are in `%APPDATA%\Godot\app_userdata\ChemLab` on Windows and in `~/.local/share/godot/app_userdata/ChemLab` on Linux. Saved reports are in the folder `ChemLab` in your Documents, and they stay when you remove the program.

### macOS

There is no macOS version yet. The source code should work there, but nobody has tried it. If you want to try, [build it](#build-it).

## Keys

| Key | What it does |
|---|---|
| W A S D or arrows, mouse | Walk, look around |
| Shift, or tap W twice and hold it | Run |
| Ctrl or C | Crouch |
| Space | Lean over the bench |
| Left mouse button | Pick up, put down, hold to pour |
| E | Switch on, set to zero, put a stopper in or out |
| Mouse wheel, or + and - | Choose or adjust |
| R | Hold to stir or swirl |
| X | Put away |
| G | Let go |
| Right mouse button or F | Look closely, for a burette or a scale |
| Q | Look at another part |
| N | Write down a reading |
| T | Speed of time: 1×, 10×, 60× |
| Tab | Lab Notebook, answers and grade |
| B | Catalog of Reagents and Apparatus |
| P | Periodic table |
| 1 to 5 | Answer a Hazard |
| I, H, L | Instructions, hint, hide or show the steps |
| Esc | Menu |

The bottom left of the screen shows what each button does with the thing you are looking at.

## Build it

ChemLab is built on Linux. You need a C++20 compiler (GCC or Clang), CMake 3.24 or newer, Ninja, Python 3, Git, curl, unzip and rsync. The wrappers look for the engine and its C++ bindings in `.tools/`:

```sh
mkdir -p .tools/godot-4.8
curl -L -o .tools/godot.zip https://github.com/godotengine/godot/releases/download/4.8-stable/Godot_v4.8-stable_linux.x86_64.zip
unzip .tools/godot.zip -d .tools/godot-4.8
ln -s godot-4.8/Godot_v4.8-stable_linux.x86_64 .tools/godot
git clone --depth 1 --branch 10.0.1-stable https://github.com/godotengine/godot-cpp .tools/godot-cpp
```

Then build the chemistry library, import the models and start the game:

```sh
tools/build.sh extension
.tools/godot --headless --path game --import
.tools/godot --path game
```

To make a release for others:

```sh
tools/export.sh            # for Linux
tools/export.sh windows    # for Windows, also made on Linux
tools/flatpak.sh           # the Linux release as a Flatpak, after tools/export.sh
```

The result is in `build/release/`. The first run fetches Godot's export template (30 to 40 MB). The Linux release has the C++ library built in, so that it also runs on older systems. The compiler needs `libstdc++.a` for this. On Debian and Ubuntu it comes with the compiler. On Fedora, install `libstdc++-static`, or put the file into `.tools/libstdcxx-static/`.

The Windows release needs `zip` and [LLVM-MinGW](https://github.com/mstorsjo/llvm-mingw) in `.tools/llvm-mingw`:

```sh
mkdir -p .tools/llvm-mingw
curl -L https://github.com/mstorsjo/llvm-mingw/releases/download/20261215/llvm-mingw-20261215-ucrt-ubuntu-22.04-x86_64.tar.xz | tar -xJ --strip-components=1 -C .tools/llvm-mingw
```

The Flatpak needs `flatpak` with `org.freedesktop.Platform` and `org.freedesktop.Sdk` 26.08. Its files are in `packages/flatpak/`. `bucket/chemlab.json` is the Scoop package. After a new Windows release, put its version and the SHA-256 of its zip there.

## Test it

```sh
tools/test.sh                       # the chemistry library
tools/test.sh equilibrium           # only the tests with this word in their name
tools/test.sh --sanitize            # also looks for memory errors, takes minutes
python3 tools/check_data.py         # every value in data/, its unit and its source
```

The tests of the game play it with simulated keys and mouse. They draw offscreen and need [gamescope](https://github.com/ValveSoftware/gamescope):

```sh
tools/godot.sh --path game --fixed-fps 60 -s res://screens/tests/play_student.gd    # a whole titration
```

## Add data

All data is JSON in `data/`. Edit it only there, because the build overwrites the copy in `game/data`. Each value has a unit and names its source in `data/sources.json`. [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md#data-files) describes the fields.

- Add a Reagent to `reagents.json`. Everything in it must be a Substance that ChemLab knows.
- Add an Apparatus to `apparatus.json`, and make its model with the scripts in `art/`.
- For a new Guided Experiment, add a file to `data/experiments/`. It then appears in the menu.
- For a Substance, equilibrium or half-reaction, change the tables in `tools/fetch_*.py` and run `python3 tools/fetch_all.py`. That script writes the JSON files for these, so changes you make in them by hand are lost.

Run `python3 tools/check_data.py` and `tools/test.sh` afterwards, then build the extension again. Use only sources with an open licence. We don't accept procedures for making explosives, chemical weapons or drugs.

## What it does not do yet

- There is no organic chemistry kit: no distillation, reflux, separatory funnel or chromatography.
- There is no spectrophotometer, no accounts or classes for teachers, no multiplayer and no VR.
- Volumes add up when liquids mix. 50 mL of ethanol and 50 mL of water give 100 mL, but in a real lab you would get about 96 mL.
- The pH of concentrated acids and of concentrated sodium hydroxide is only a rough guide.
- Hydrochloric acid does not warm up when it is diluted. In a real lab the concentrated acid does.
- Glass that is knocked over but does not break stays standing and spills nothing.
- The hydrogen in the fourth experiment comes out about 2 % high.

The full list is in [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md#accepted-limits).

## How it is made

`core/` is the chemistry library in C++, which knows nothing about the game. `extension/` connects it to the [Godot](https://godotengine.org) engine, and `game/` is the lab. `art/` holds the scripts that make the models and sounds. Read [docs/DESIGN.md](docs/DESIGN.md) for what ChemLab should become, [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md) for how the parts fit together, [GLOSSARY.md](GLOSSARY.md) for the words used, and [docs/adr/](docs/adr/) for the reasons.

## Licence

The code is under the [MIT licence](LICENSE). The models, pictures and sounds are under [CC BY 4.0](LICENSE-assets). The typeface on the screens is Source Sans 3 by Adobe, under the [SIL Open Font License](game/screens/notices/source-sans.txt). The data comes from public sources: see [NOTICE](NOTICE) and [docs/data-licences.md](docs/data-licences.md), which also lists the few values without an open licence.
