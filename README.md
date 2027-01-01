![OpenCNC3D: Mammoth Tanks and Orcas roll out of a burning desert battlefield](docs/images/banner.jpg)

# OpenCNC3D for the Steam Deck

**Command & Conquer in 3D, rebuilt for two thumbs.** No tiny arrow to chase across a handheld
screen: this fork gives the controller its own way to select units, give orders and build a base,
and runs natively on SteamOS.

**[Download the latest release](https://github.com/hendriknaether/OpenCNC3D-steam-deck/releases/latest)**
· [How to install it](#install-it-on-a-deck)
· [All the buttons](platforms/steamdeck/README.md)

A fork of [OpenCNC3D](https://github.com/freschism3000/OpenCNC3D), based on v0.9.12. This is an
unofficial fan project, not affiliated with or endorsed by Electronic Arts or Nintendo.

## Command an army without a mouse

A mouse pointer's tip is one pixel, and a thumbstick cannot hold it on a rifleman. So on the
battlefield the arrow is gone, and a **selection frame** takes its place.

| Point | Hold A to grow | Attack |
|---|---|---|
| ![A small green frame closed round a tank](docs/images/frame-small.jpg) | ![A large frame with five units lit up inside](docs/images/frame-large.jpg) | ![A red frame closed round an enemy tank](docs/images/frame-attack.jpg) |
| The frame snaps round the unit you mean, even when you only stop beside it. | It grows slowly at first, then faster. Everyone A would select lights up before you let go. | The colour says what A will do: green selects, white moves, red attacks. |

After a selection the frame is small again, so the next press sends the whole group to one exact
spot. Harvesters stay at work: they are left out of a mixed group. Four groups sit on the D-pad,
and Y takes everyone on screen.

## Run your base from the sticks

| Health at a glance | Orders: hold L2 | Building: hold R1 |
|---|---|---|
| ![A construction yard in the frame, its health bar in blocks beside it](docs/images/health.jpg) | ![The order wheel, with attack here chosen](docs/images/wheel-orders.jpg) | ![The build wheel, with the Tiberium Refinery chosen](docs/images/wheel-build.jpg) |
| Point at any building or unit and its health shows, without selecting it. | Attack, guard, scatter, deploy, sell, repair, or back to the base. Point, let go, done. | The whole sidebar on a wheel. Press A three times and three tanks are queued. |

When a building is ready, the build wheel opens on its page and hands it to you to place. For
finer work the Deck's right trackpad is a mouse, and the left one a slower mouse for exact aiming.
The controls work with any controller, on every platform.

## Made for the Deck

- **Native on SteamOS**, without Proton. It starts full screen at 1280x800 with vertical sync.
- **HDR10 in Gaming Mode** on the Deck OLED, with three colour looks: accurate, wide and vivid.
- **Faster**: light, shadow and mist are skipped where the shroud or the sidebar hides them, the
  ground and contact shadows cost less, and building textures load on up to six threads. While
  a mission loads, its name and a bar show how far it is.
- **Three looks to switch between**: Enhanced, as in the pictures here, the Nintendo 64's, and the
  1995 original's.
- **Fixes**: seventeen faults that the original's later changelogs name, found and fixed here,
  among them enemy groups that chased aircraft they cannot hit, and missing health bars.

Measured on a Steam Deck OLED at 1280x800 with every effect on (GDI mission 10):

| | A frame takes | Frames a second |
|---|---|---|
| Start of the mission | about 13 ms | about 76 |
| Full base on screen | about 24 ms | about 41 |

Set the Deck's frame limit to 45, or to 30 for an even pace with a full base.

**Not tested:** Red Alert on the Deck, and the changes in this fork on Windows. Playing with a
controller has had little testing so far.

## Install it on a Deck

1. In Desktop Mode, download the `.tar.gz` from the
   [latest release](https://github.com/hendriknaether/OpenCNC3D-steam-deck/releases/latest).
2. Right-click it and extract it, open the folder and double-click **Install OpenCNC3D**
   (`Install.desktop`). If the Deck asks, choose to run it.
3. Restart Steam, start OpenCNC3D in Gaming Mode, and pick the OpenCNC3D layout under the
   game's controller settings, Templates.

The installer needs no password. It puts the game in `~/Games/OpenCNC3D`, downloads the game
data (2.1 GB, from the original project's site; 7 GB of free space while it installs) and
adds the game to Steam. To update, install a newer release the same way; settings and saves
stay. Music, movies and Red Alert's data come through the OpenCNC3D Launcher in the desktop's
menu.

To build it yourself on a Mac or a Linux machine (on a Mac, first `brew install zig cmake
ninja llvm`): `tools/linux/package-deck.sh 2` makes the same download in `build/release/`.

The **[Steam Deck guide](platforms/steamdeck/README.md)** has every button, the wheels, the
layout, HDR and the settings.

## About OpenCNC3D

**Command & Conquer from 1995, in 3D, on your own computer.**

OpenCNC3D rebuilds the Nintendo 64 look of Command & Conquer for PC. It runs the original
Tiberian Dawn game code, uses the N64's 3D models, and draws them with a new renderer.
Red Alert is supported too.

It runs on **Linux, Windows 10/11 (64-bit) and macOS**.

[Play on Linux](#play-on-linux) · [Windows and macOS](#windows-and-macos) ·
[Multiplayer](#multiplayer) · [Build it yourself](#build-it-yourself) ·
[Licence](#licence)

## Play on Linux

### The easy way: AppImage

One file. Nothing to install.

1. Download `OpenCNC3D-…-x86_64.AppImage` from the project's **Releases** page.
   No Linux release yet? [Build it yourself](#build-it-yourself), it is one command.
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

### Steam Deck and Bazzite

Download `OpenCNC3D-…-steamdeck-bazzite.tar.gz`, unpack it in Desktop Mode and double-click
**Install OpenCNC3D**. The game then shows up in Steam and plays with the controller: a
selection frame instead of a mouse arrow, and wheels for orders and building.
[The guide](platforms/steamdeck/README.md) has the buttons. The controller works on every
system. This part was made by [hendriknaether](https://github.com/hendriknaether/OpenCNC3D-steam-deck).

### The first start

The launcher downloads the game for you and asks what you want:

| | Download |
|---|---|
| Tiberian Dawn or Red Alert | about 2 GB each |
| Movies (optional) | about 660 MB |
| Music (optional) | about 80 MB |

Keep about 5 GB of disk space free for each game.

## Windows and macOS

Download the zip from the **Releases** page and unpack it.

| | File | Start |
|---|---|---|
| Windows 10/11 | `OpenCNC3D-…-windows-x86_64.zip` | `OpenCNC3D.exe` |
| macOS 14 or newer | `OpenCNC3D-…-macos.zip` | `OpenCNC3D.app` |

The programs are not signed, so both systems warn you the first time. On a Mac, read
`READ-ME.txt` in the zip. The launcher then downloads the game, as described above.

The game data goes in your own user folder, not beside the programs. To update, unpack the
new zip and throw the old folder away; the game is not downloaded again.

The original author's installers are on [opencnc3d.com](https://www.opencnc3d.com).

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

**This repository is a snapshot.** Each release replaces everything in it, so clone it again
for a new version instead of pulling.

## Licence

**GPL version 3**, see [LICENSE](LICENSE). The game logic in `brain/vanilla/` is EA's own
GPL release from 2020. [NOTICE.md](NOTICE.md) lists what comes from where and what was
changed.

This is an unofficial fan project. It is not affiliated with or endorsed by Electronic Arts.
