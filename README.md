# ChemLab 0.1.0 for Linux

This branch only holds the program, built from commit 2a15c87. The source code is on the other branches.

## Install it with Flatpak

Download [ChemLab-0.1.0-x86_64.flatpak](https://github.com/1azaru5/chemlab/raw/linux-build/ChemLab-0.1.0-x86_64.flatpak) (38 MB) and run:

```sh
flatpak install --user ~/Downloads/ChemLab-0.1.0-x86_64.flatpak
```

Then start ChemLab from your menu. The [README of the project](https://github.com/1azaru5/chemlab#linux-with-flatpak) says more.

## Install it without a package manager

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

## Check the download

The SHA-256 of `ChemLab-0.1.0-x86_64.flatpak` is
`02549aad3a4c59cc0b17050d898678695ddf6e932b19f19bd3c28e3ce743320e`.

The SHA-256 of `ChemLab-0.1.0-linux-x86_64.tar.gz` is
`7b076c9091a463e279da458bfe2cb3c913a92926d3796370a868fe92f20b3cb5`.
