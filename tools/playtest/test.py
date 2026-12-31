#!/usr/bin/env python3
"""Start the game and play a little, to prove that a build works on this system.

    OPENCNC3D_BIN=<programs> OPENCNC3D_DATA=<game data> python3 tools/playtest/test.py [pictures]

It opens the menu, clicks through it with the mouse, and runs the first mission of both
sides twice: the same mission has to give the same result each time. The pictures it takes
go to the folder that is named.
"""
import pathlib, re, sys, zlib

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))
import game_mcp as mcp

OUT = pathlib.Path(sys.argv[1] if len(sys.argv) > 1 else 'playtest-pictures')
FAILED = []


def check(what, good, detail=''):
    print('%s  %s' % ('ok    ' if good else 'FAILED', what), flush=True)
    if not good:
        FAILED.append(what)
        print(detail, flush=True)


def colours(png):
    """How many different byte values the picture has: a blank one has a few."""
    data, i = b'', 8
    while i < len(png):
        n = int.from_bytes(png[i:i + 4], 'big')
        if png[i + 4:i + 8] == b'IDAT':
            data += png[i + 8:i + 8 + n]
        i += n + 12
    return len(set(zlib.decompress(data)))


def save(name, png):
    OUT.mkdir(parents=True, exist_ok=True)
    (OUT / (name + '.png')).write_bytes(png)
    n = colours(png)
    check('%s: there is a picture (%d shades)' % (name, n), n > 40)


def menu():
    save('menu', mcp.start_game()[-1])
    game = mcp.GAME
    print(game.tail(2, r'^GL_(VERSION|RENDERER)'), flush=True)
    check('the main menu opens', game.tail(1, r'APP\|state\|MENU'), game.tail(40))
    w, h = (int(v) for v in re.search(r'shot\|ok\|(\d+)x(\d+)', game.tail(1, 'shot')).groups())
    # The first button, START NEW GAME, wherever the window size puts it.
    save('side', mcp.mouse(w // 2, h * 211 // 720, wait=3)[-1])
    check('a click on Start New Game works', game.tail(1, r'APP\|state\|SIDESELECT'), game.tail(20))
    mcp.stop()
    check('the game stops when it is told to', game.proc.returncode == 0,
          'exit %s\n%s' % (game.proc.returncode, game.tail(20)))


def mission(scenario):
    runs = []
    for n in (1, 2):
        mcp.start_mission(scenario)
        out = mcp.verbs('tick 300')[0]
        ticks = [l for l in out.splitlines() if l.startswith('TICK|')]
        check('%s run %d: 300 ticks' % (scenario, n), ticks, out[-3000:])
        runs.append([l for l in out.splitlines() if not re.search(r'ms\b', l)])
        if n == 1:
            save(scenario, mcp.look()[-1])
        mcp.stop()
    check('%s: both runs are the same' % scenario, runs[0] == runs[1],
          '\n'.join('%s\n%s' % p for p in zip(*runs) if p[0] != p[1])[:3000])


def main():
    for step in (menu, lambda: mission('SCG01EA'), lambda: mission('SCB01EA')):
        try:
            step()
        except Exception as e:
            check('%s' % type(e).__name__, False, str(e)[-4000:])
        finally:
            mcp.stop()
    print('%d failed' % len(FAILED) if FAILED else 'ALL PASSED')
    return 1 if FAILED else 0


if __name__ == '__main__':
    sys.exit(main())
