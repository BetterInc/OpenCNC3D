# Let an AI assistant play the game

`game_mcp.py` is an MCP server. It starts OpenCNC3D on a virtual screen and lets an
assistant such as Claude look at it, click, type, and run the game's own test commands. It
does not change the game, and nothing opens on your desktop.

**Watch along:** open <http://127.0.0.1:8717> in a browser while a game runs. Only your own
computer can open it.

## Set it up

Linux only. You need the game data (start the launcher once) and these programs:

```sh
sudo apt install xvfb ffmpeg libxtst6 gdb
claude mcp add opencnc3d -- python3 "$PWD/tools/playtest/game_mcp.py"
```

`gdb` is optional. With it, a crash shows where in the code it happened. The packages carry no function names, so use your own build
in `build/linux` for that.

The game is taken from `build/linux`, or else from the installed package. To use other
places, set `OPENCNC3D_BIN` (the programs), `OPENCNC3D_DATA` (the game data) or
`OPENCNC3D_VIEW_PORT` (the live view).

## Two ways to play

| Start with | What it is for |
|---|---|
| `start_game` | the whole program from its main menu, in real time, for Tiberian Dawn or Red Alert: `mouse`, `key`, `look` |
| `start_mission` | one Tiberian Dawn mission where time stands still between commands, so that a bug can be repeated exactly: `run_verbs`, `list_verbs`, `look` |

`log` shows what the game printed, and `stop` ends it. In a mission, the live view shows
the last picture that was taken.
