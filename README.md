![OpenCNC3D: Mammoth Tanks and Orcas roll out of a burning desert battlefield](docs/images/banner.jpg)

# OpenCNC3D

**Command & Conquer from 1995, in 3D, on your own computer.**

OpenCNC3D rebuilds the Nintendo 64 look of Command & Conquer for PC. It runs the original
Tiberian Dawn game code, uses the N64's 3D models, and draws them with a new renderer.
Red Alert is supported too.

It runs on **Linux, Steam Deck, Bazzite, Windows 10/11 (64-bit) and macOS**.

[Play on Linux](#play-on-linux) · [Steam Deck and Bazzite](#steam-deck-and-bazzite) · [Windows and macOS](#windows-and-macos) ·
[Controls](#controls) · [Multiplayer](#multiplayer) · [Build it yourself](#build-it-yourself) ·
[Licence](#licence)

## Play on Linux

### The easy way: AppImage

One file. Nothing to install.

1. Download `OpenCNC3D-…-x86_64.AppImage` from the
   [latest release](https://github.com/BetterInc/OpenCNC3D/releases/latest).
2. Make it executable: right-click, **Properties**, allow running it as a program. Or in a
   terminal: `chmod +x OpenCNC3D-*.AppImage`
3. Double-click it.

It works on Ubuntu 22.04 and newer, Debian 12 and newer, Fedora, openSUSE, Arch, and most
other distributions from 2022 or later.

### Or install a package

| Your system | Command |
|---|---|
| Debian 12 or 13, Ubuntu 24.04 or 26.04 | `sudo apt install ./opencnc3d_*.deb` |
| Arch | `sudo pacman -U opencnc3d-*.pkg.tar.zst` |

Take the file made for your own release. Then start **OpenCNC3D** from the menu.

### The first start

The launcher downloads the game for you and asks what you want:

| | Download |
|---|---|
| Tiberian Dawn or Red Alert | about 2 GB each |
| Movies (optional) | about 660 MB |
| Music (optional) | about 80 MB |

**Have the original discs?** Choose **Use ISO or ZIP** on the launcher's first screen, or drag
the files onto it. It takes the movies and music from your ISO, BIN, ZIP or MIX files, and
downloads only what is not on them. The game itself is still downloaded.

You do not have to wait for the movies and music: press **Play now** and the rest arrives
while you play. If a file goes missing or breaks later, the launcher can find and repair it:
press the gear, then **Check files**.

Keep about 5 GB of disk space free for each game.

## Steam Deck and Bazzite

Download the `steamdeck-bazzite.tar.gz` from the
[latest release](https://github.com/BetterInc/OpenCNC3D/releases/latest), unpack it in Desktop
Mode and double-click **Install OpenCNC3D**. It needs no password.
[The guide](platforms/steamdeck/README.md) has the steps and the buttons.

With a controller, a **selection frame** takes the place of the mouse arrow. This works on every
system, not only on the Steam Deck.

| Point | Hold A to grow | Attack |
|---|---|---|
| ![A small green frame closed round a tank](docs/images/frame-small.jpg) | ![A large frame with five units lit up inside](docs/images/frame-large.jpg) | ![A red frame closed round an enemy tank](docs/images/frame-attack.jpg) |
| The frame snaps round the unit you mean. | Everyone A would select lights up before you let go. | Green selects, white moves, red attacks. |

| Health at a glance | Orders: hold L2 | Building: hold R1 |
|---|---|---|
| ![A construction yard in the frame, its health bar in blocks beside it](docs/images/health.jpg) | ![The order wheel, with attack here chosen](docs/images/wheel-orders.jpg) | ![The build wheel, with the Tiberium Refinery chosen](docs/images/wheel-build.jpg) |
| Point at a building or unit to see its health. | Attack, guard, scatter, deploy, sell, repair, or back to the base. | The whole sidebar on a wheel. |

The Steam Deck part, the controller support and the pictures on this page were made by
[hendriknaether](https://github.com/hendriknaether/OpenCNC3D-steam-deck).

## Windows and macOS

Download the zip from the [latest release](https://github.com/BetterInc/OpenCNC3D/releases/latest)
and unpack it.

| | File | Start |
|---|---|---|
| Windows 10/11 | `OpenCNC3D-…-windows-x86_64.zip` | `OpenCNC3D.exe` |
| macOS 14 or newer | `OpenCNC3D-…-macos.zip` | `OpenCNC3D.app` |

The programs are not signed, so both systems warn you the first time. On a Mac, read
`READ-ME.txt` in the zip. The launcher then downloads the game, as described above.

The game data goes in your own user folder, not beside the programs.

## Updates

The launcher says when there is a new version. With the AppImage, on Windows and on the Steam
Deck it can download and install it for you. On a Mac, and with a package, it opens the download
page. The game data is not downloaded again.

The original author's installers are on [opencnc3d.com](https://www.opencnc3d.com).

## Controls

The game is made for mouse and keyboard; a controller works too. Every key can be changed under
**Settings > Gameplay > Key Bindings**.

| Key | |
|---|---|
| Arrow keys | Move the map |
| A, then click | Attack-move |
| S | Stop |
| X | Scatter |
| G | Guard |
| D | Build the last thing again |
| E | Select everything on screen |
| H | Go to your base |
| Ctrl + 1 to 0, then 1 to 0 | Make a group, select it |

The map moves equally fast on every screen size; **Settings** has the speed. In Classic you see as
much of the map as in N64. For the view of 1995, switch off **Larger view in Classic** there.

Rest the pointer on a unit or building in the sidebar to read what it does and how much power it
needs. On the power bar you see the exact numbers. Settings, match rules and the countries of Red
Alert explain themselves in the same way.

To move the map with **WASD**, switch on **WASD scrolls map** under **Settings > Gameplay**.
Attack-move is then on Q, stop on F and build again on R.

## Settings worth knowing

| Setting | Where |
|---|---|
| Brightness, contrast and colour, for the whole screen | **Settings > Display** |
| Health bars: off, selected, selected and damaged, or always | **Settings > Interface** |
| Frame limit: fewer frames a second, for a cooler and quieter computer | **Settings > Display** |
| Explanations: what a unit, building or setting does | **Settings > Interface** |
| Silent waypoints: units answer only the first order of a route (Shift + click) | **Settings > Audio** |

## Multiplayer

Open **Multiplayer** in the main menu. There are two ways to play over the internet:

- **With a room code.** Tick **Internet game** when you host, and give your friends the
  code. Nobody has to change a router.
- **Directly.** The host forwards **UDP port 17421** to their computer, and the others type
  the host's address.

Everybody needs the **same version**. The list of games shows which version a game runs, and
a game of another version is grey.

The host is one of the players. There is no separate server program. More in
[docs/PLAY-MULTIPLAYER.md](docs/PLAY-MULTIPLAYER.md).

## Build it yourself

With Docker, one command builds a Linux package and tests it on a clean system:

```sh
tools/linux/package-all.sh debian:12
```

Replace `debian:12` with `debian:13`, `ubuntu:24.04`, `ubuntu:26.04` or `archlinux:latest`.
`debian:12` also makes the AppImage. The result is in `dist/linux/`.

You need about 4 GB of free memory and 5 to 10 minutes.

| For | Command | Runs on |
|---|---|---|
| Windows | `tools/win/setup-toolchain.sh`, then `tools/win/package.sh` | Linux or macOS |
| macOS | `tools/mac/setup-sdl-mac.sh`, then `tools/mac/package.sh` | macOS |

[BUILDING.md](BUILDING.md) has the details. GitHub Actions also builds every system for each
pull request, and then **starts the game and plays it** on Linux, Windows and macOS.

## Help with testing

[tools/playtest](tools/playtest/README.md) plays the game by itself. Use it as a test, or let
an AI assistant play while you watch in your browser.

## What is in here

| Folder | What it is |
|---|---|
| `game/` | the renderer and the game itself |
| `brain/` | the original game logic, with small changes to run on modern systems |
| `launcher/` | the window that installs and starts the game |
| `menu/`, `sidebar/`, `video/` | the 1995 menus, sidebar and movies, rebuilt |
| `net/` | multiplayer |
| `tools/` | build scripts, and tools to read the N64 cartridge |
| `docs/` | design notes and the changelog |

**There is no game data in this repository.** The launcher downloads it. To make it from
your own N64 cartridge and 1995 discs instead, see [BUILDING.md](BUILDING.md).

**This is a community version** by BetterInc of
[freschism3000/OpenCNC3D](https://github.com/freschism3000/OpenCNC3D), with version numbers of its
own. `DATA_VERSION` says on which release of the original it is based.

## Licence

**GPL version 3**, see [LICENSE](LICENSE). The game logic in `brain/vanilla/` is EA's own
GPL release from 2020. [NOTICE.md](NOTICE.md) lists what comes from where and what was
changed.

This is an unofficial fan project. It is not affiliated with or endorsed by Electronic Arts.
