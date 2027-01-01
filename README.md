# OpenCNC3D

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
