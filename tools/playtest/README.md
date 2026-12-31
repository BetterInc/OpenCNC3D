# Let the computer play the game

Works on Linux, Windows and macOS. Nothing opens on your screen, and your own saves and
settings are not touched.

You need Python 3 and the game data: start the launcher once. On Linux also install Xvfb:
`sudo apt install xvfb`.

## As a test

```sh
python3 tools/playtest/test.py
```

It opens the menu, clicks through it, and runs the first mission of both sides twice, to see
that they go the same way each time. It takes about a minute and leaves pictures in
`playtest-pictures`. GitHub Actions runs it on all three systems.

## With an AI assistant

`game_mcp.py` is an MCP server. MCP is an open standard, so any assistant whose app supports
it can look at the game, click, type, and run the game's own test commands.

Most apps take this in their MCP settings, with the full path to your copy:

```json
{
  "mcpServers": {
    "opencnc3d": {
      "command": "python3",
      "args": ["/path/to/OpenCNC3D/tools/playtest/game_mcp.py"]
    }
  }
}
```

On Windows the command is usually `python`.

**Watch along:** open <http://127.0.0.1:8717> in a browser while a game runs. Only your own
computer can open it.

| Start with | What it is for |
|---|---|
| `start_game` | the whole program from its main menu, in real time, for Tiberian Dawn or Red Alert: `mouse`, `key`, `look` |
| `start_mission` | one Tiberian Dawn mission where time stands still between commands, so that a bug can be repeated exactly: `run_verbs`, `list_verbs`, `look` |

`log` shows what the game printed, and `stop` ends it. In a mission, the live view shows the
last picture that was taken.

## Good to know

- **Which game it plays.** It looks in `build/linux`, `build/win` and `build/mac`, and then
  for an installed one. Set `OPENCNC3D_BIN` (the programs) or `OPENCNC3D_DATA` (the game data)
  to choose. `OPENCNC3D_VIEW_PORT` moves the live view.
- **Crashes.** On Linux and macOS, with `gdb` installed, the log shows where in the code it
  happened. The packages carry no function names, so use your own build for that.
- **How it works.** `opencnc3d --remote` reads mouse, key and picture commands from its
  standard input: see `menu/remote_play.h`. A mission is `cnc_eyes --script -`.
