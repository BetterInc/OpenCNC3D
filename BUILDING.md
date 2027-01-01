# Building OpenCNC3D

This repository is source. It contains no game data, so a fresh clone will compile
but will not play until game data is available. Baking the packs yourself needs the
two things in the table. On Windows, macOS and Linux the launcher downloads the
published module packages instead, as section 5 describes.

## 1. What you have to bring

| | Where it goes | Why |
|---|---|---|
| A dump of your **European** C&C Nintendo 64 cartridge | `data/rom/cnc_eu.z64` | All 3D: models, textures, terrain, the camera |
| Your 1995 **MS-DOS** Command & Conquer discs | `data/dosdata/` | All 2D and all audio: sidebar, sprites, music, speech, movies |

Each of those directories has a README saying exactly which files are expected and,
for the movies, how to reconstruct the set. Read those first.

The EU cartridge specifically: it carries the Covert Operations missions, and every
offset in `docs/re-findings.md` is quoted against it. A US dump will not line up.

## 2. Prerequisites

**macOS**: Xcode command line tools, cmake and ninja, and Python 3 for the asset tools.
The Mac build is universal (Apple Silicon and Intel in one package, built on either), so
it links an SDL built for both rather than Homebrew's, which carries only the build
machine's CPU:

```
xcode-select --install
brew install cmake ninja
tools/mac/setup-sdl-mac.sh            # once: universal SDL3 + sdl2-compat, into ~/.opencnc3d-macsdk
```

The build scripts find that SDL by themselves. `OPENCNC3D_MAC_ARCHS=arm64` (or `x86_64`)
makes a quicker one-CPU development build; the play folder check then says it is not
universal, so it cannot be shipped by mistake.

**Windows**: the shipped programs are 64-bit (x86_64, PE32+), built with mingw-w64
(`x86_64-w64-mingw32`; the build scripts refuse any other compiler). 32-bit Windows is not
supported. SDL2 is linked into every program, so no `SDL2.dll` travels beside them.

Windows is LLP64: `long` stays 32 bits there while it is 64 bits on macOS, so anything that
crosses the brain's ABI, the network or a file uses fixed-width types. The engine's save
code passes a small building number through a pointer and back through `unsigned int`.
That was harmless, but the patch in `brain/patches/` widens it to `intptr_t` so that the
Windows build can stop on every pointer cast that loses precision, with no exceptions. The
stop is a search of the compiler's messages (`build/win/compile.log`,
`build/win/brain-build.log`), because the brain needs `-fpermissive`, which turns that
diagnostic from an error into a warning.

The scripts below drive that toolchain from a Unix shell, which is also how CI builds it.

```
tools/win/setup-toolchain.sh          # once: fetches the two SDKs mingw-w64 lacks, into ~/.opencnc3d-winsdk
```

**Linux**: gcc, cmake, Python 3, and the SDL2, OpenGL, zlib and curl development
packages. The script checks for them and names the Debian/Ubuntu packages when one
is missing.

```
sudo apt install build-essential cmake git python3 \
    libsdl2-dev libgl1-mesa-dev zlib1g-dev libcurl4-openssl-dev
```

`git` is not part of `build-essential`, and the brain CMake stops without it.
`python3` is for the baking tools in section 4.

On Arch Linux the same build needs:

```
sudo pacman -S --needed base-devel cmake git sdl2-compat mesa zlib curl
```

`base-devel` supplies the compiler. `git` is separate, and the brain build needs it. `sdl2-compat` supplies `sdl2-config`. Arch packages include their headers, so there is no separate development package for Mesa, zlib or curl.

The Linux brain is 64-bit. The one place that stores a building type in a pointer
slot reads it back through `uintptr_t`, so the value is not cut down to 32 bits.
The site publishes no Linux program zip. The launcher installs the Windows module
packages for the game data and does not replace `opencnc3d` from the site.

**Both** need Python 3 with `pillow` and `numpy` for the extraction and baking tools.

## 3. The brain

The game logic is EA's 2020 GPL release of Tiberian Dawn, unforked, with four additive
portability patches. It builds as a shared library the renderer loads at runtime.

```
tools/mac/build-brain-mac.sh          # -> TiberianDawn.dylib
tools/win/build-win.sh                # builds TiberianDawn.dll as part of the Windows build
tools/linux/build-linux.sh            # -> TiberianDawn.so and RedAlert.so, beside the binaries
```

`tools/check-brain-checkout.sh` verifies the checkout and the patches match byte for byte
before anything compiles.

The host looks for the library relative to the working directory. Override it with
`CNC_BRAIN=/path/to/TiberianDawn.so`, `.dylib` or `.dll`.

## 4. Extracting and baking the data

With the cartridge in place, `tools/romdump/` decodes the archive and `tools/bakery/`
turns the result into the packs the renderer loads. **One step of that chain is missing
from this snapshot:** the PK4 pack baker is compiled bytecode whose source was lost and
is not published, so `tools/bakery/bake5.py` stops at its first import. See
`tools/bakery/README.md` for exactly what still runs and what does not. The `game/bake_*.py` scripts each own
one slice: sidebar, infantry, tiberium, campaign, effects, verdict screens.

These are the least documented part of the project and they were built to be run by
someone who already knew the pipeline. Start from `docs/re-findings.md` for the formats
and read the script you are about to run; each says at the top what it consumes and
produces.

Two environment variables are honoured throughout:

```
OPENCNC3D_ROOT      the repository root, when a tool is run from outside the tree
OPENCNC3D_ROM       the cartridge, when it is not at data/rom/cnc_eu.z64
```

## 5. The build

```
game/make-build.sh                    # macOS: renderer + app, into a playable folder
tools/win/make-build-win.sh           # Windows: a zip of the game, without the movies and music
tools/win/build-win.sh --no-brain     # skip the DLL, which changes rarely
tools/linux/build-linux.sh            # Linux: game, renderer, launcher, netcheck, both brains
tools/linux/build-linux.sh --no-brain # skip the .so files, which change rarely
```

On Linux the binaries land in `build/linux/`. Run `opencnc3d` or `opencnc3d-launcher`
from that directory. `TiberianDawn.so` and `RedAlert.so` sit beside `opencnc3d`.
Red Alert loads `RedAlert.so` from the working directory or from beside the binary.
On a hybrid with exactly one boot GPU and one other, the game moves rendering
to the discrete adapter when the boot GPU is Intel (Intel plus NVIDIA uses
NVIDIA PRIME; Intel plus AMD uses Mesa `DRI_PRIME=pci-…`), or when both GPUs
are AMD and the machine reports a battery. A desktop whose monitor is on the
graphics card is unchanged. Exported `DRI_PRIME` or NVIDIA PRIME variables win;
`DRI_PRIME=0` keeps the integrated GPU. Game data is the published Windows module. In this folder the launcher installs
it beside the binaries. The launcher does not download a program update: the site
has no Linux build of `opencnc3d`.

A Debian package of the same build is `dpkg-buildpackage -us -uc -b` from this tree,
then `apt install ../opencnc3d_*.deb`. The package file is written next to this
tree, not inside it. The programs land in `/usr/lib/opencnc3d`, with
links in `/usr/bin`, and a menu entry starts `opencnc3d-launcher`. The package does
not contain the game data. The launcher stores that in
`~/.local/share/Slipgate Ironworks/OpenCNC3D/`.

An Arch package of the same build is `cd archlinux && makepkg -si`. The package
file is written in `archlinux/`. The programs, the menu entry and the data folder
are the same as in the Debian package. The brain build needs `git`, which is
not part of `base-devel`.

`tools/linux/package.sh` builds the package for the distribution it runs on, into
`dist/linux/`, from a copy of the tree. `tools/linux/package-all.sh` does the same in
Docker for Debian 12 and 13, Ubuntu 24.04 and 26.04, and Arch, and then installs each
package on a clean image to check that it starts. Name images to build only those:
`tools/linux/package-all.sh debian:12`. Use the package made for your own release: the
library packages differ between releases. Ubuntu 22.04 is not covered, because the brain
needs CMake 3.25.

`debian:12` also makes the AppImage, with `tools/linux/appimage.sh`: the programs from that
package with the libraries they need, except the C and C++ runtimes and what a graphics
driver loads itself. `tools/linux/check-appimage.sh` then starts it on Ubuntu 22.04, Fedora
and openSUSE. `VERBOSE=1` shows a build as it runs instead of only writing its log.

`tools/win/package.sh` and `tools/mac/package.sh` make the Windows and macOS downloads: a zip
with the programs and no game data. The launcher in it downloads the game.

[tools/playtest](tools/playtest/README.md) starts the result on Linux, Windows or macOS and
plays it, as a test or for an AI assistant, while you can watch in a browser.

The distributions build one after another, and each container is limited to 3 or 4 GB of
memory and at most 4 cores, depending on the machine. Do not start several at once.
`BUILD_MEMORY=8g BUILD_CPUS=0-7` raises the limits. In CI each distribution has a machine
of its own, so there the script uses three quarters of the memory and every core.
Without Docker, `tools/linux/build-linux.sh` picks the number of brain compile jobs from
the cores and the free memory; `BUILD_JOBS` sets it.

`.github/workflows/build.yml` does all of this on each pull request: a job per distribution,
one for Windows, one for macOS, and then a play test on each of the three systems.

To make a release:

1. Set the number in `VERSION`, such as `0.10.1`, and push it to `main`.
2. If you want to write the text yourself, make a **draft** release for the tag `v0.10.1`.
3. Push the tag: `git tag v0.10.1 && git push origin v0.10.1`.

The same workflow then builds and tests everything, puts the packages and their SHA-256 sums on
the release, and only then makes it visible. If something fails, nothing is published.

`VERSION` is the number of this project. `DATA_VERSION` is the release of the original project
whose game data it plays with; change it only together with the code of that release. Because
the two differ, the launcher:

- asks the site for the game data of `DATA_VERSION`, not for the newest;
- keeps that data in the player's own folder and starts the programs it came with, because
  the data packages for Windows and macOS bring the site's programs along;
- never installs the site's updates. Linux builds always work this way.

Multiplayer compares the version, so two different builds cannot join one match.

The renderer is the heavy step. Its files are listed in `game/eyes_sources.txt`, those of the
menu and game program in `app/oc3d_sources.txt`. Every build on Linux, Windows and macOS
reads these lists, so a new file is added there and nowhere else (one of the launcher in
`launcher/sources.sh`). `tools/build-parts.sh` compiles them side by side, one per core but no more
than one per 1 GB of memory; `BUILD_JOBS` (`OPENCNC3D_WIN_JOBS` for Windows) sets the number.
The messages of each file are shown in one piece when it is done, and a file that fails stops
the build.

Each renderer file is compiled once for both programs, with `OPENCNC3D_NO_MAIN` and
`OPENCNC3D_KEEP_MAIN`. The `main()` of the renderer is renamed on the way, the game keeps its
own in `app/opencnc3d.cpp`, and `app/eyes_main.cpp` starts `cnc_eyes`.

`game/make-build.sh` takes the destination as its first argument and reads the baked data
from `OPENCNC3D_DATA`. The Windows zip expands to `OpenCNC3D-windows-<commit>/`, whose one
file to run is `OpenCNC3D.exe`, the launcher, and needs nothing installed on the target
machine.

The play folder `game/make-build.sh` makes keeps the 1995 movies and music, because the
gates that play a movie or measure the score run in it. The packages do not carry them:
`tools/mac/make-package-mac.sh` and the Windows packager leave out every path in
`tools/media/media-paths.txt`. A player gets them through the Windows installer or the
launcher's Setup screen, downloaded from disc images on archive.org: the movies from the
1995 Gold discs (EA's 2007 freeware release), the music from the Covert Operations disc
image. The game plays without them.

The SDL libraries are copied into the macOS build by `tools/bundle-sdl.sh`, which is
called with no file list on purpose so it scans the whole output folder. Skipping that
step produces a build that runs only on the machine that made it.

## 6. One render target

The game targets the modern desktop only: macOS and 64-bit Windows 10/11, with OpenGL
shaders, buffer objects and render targets. An earlier plan for a second, fixed-function
build for Windows 98 on a 3dfx Voodoo 2 was dropped, and its code is no longer in the tree.
Comments that still describe a "Tier 1" fallback or cite the Voodoo 2 are historical, and
so are comments that call the Windows build 32-bit.

## 7. If it does not run

- **"Could not find the game"**: the executable resolves its own data directory relative
  to itself. It is looking for the baked packs, not the source tree.
- **Missing movies or music**: no package carries them. Tick them in Setup, or in the
  launcher's Settings (the gear button), and the launcher downloads them. In a development
  tree, the campaign names 72 `.VQA` files and they are split across both 1995 discs; see
  `data/dosdata/README.md`.
- **A tool cannot find the ROM**: set `OPENCNC3D_ROM`. Nothing hardcodes a path any more, and
  anything that appears to is a bug worth reporting.
