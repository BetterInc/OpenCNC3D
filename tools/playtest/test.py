#!/usr/bin/env python3
"""Start the game and play a little, to prove that a build works on this system.

    OPENCNC3D_BIN=<programs> OPENCNC3D_DATA=<game data> python3 tools/playtest/test.py [pictures]

It opens the menu, clicks through it with the mouse, and runs the first mission of both
sides twice: the same mission has to give the same result each time. The pictures it takes
go to the folder that is named.
With CI set it also starts the launcher the way a new player has it. That writes in the
player's own folder, so it is not done on somebody's computer.
"""
import os, pathlib, re, shutil, subprocess, sys, zlib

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


def controller():
    """The controller's selection frame and wheels, which the script can show without one."""
    mcp.start_mission('SCG01EA')
    mcp.verbs('tick 300')        # the landing craft brings the soldiers
    for name, line, answer in [
            ('small frame', 'padframe at E1 0 0', r'PADFRAME\|.*\|on=1\|'),
            ('large frame', 'padframe at E1 0 200', r'PADFRAME\|.*\|inside=[1-9]'),
            ('frame selects', 'padframe take', r'PADFRAME\|took=[1-9]'),
            ('order wheel', 'padwheel order 1', r'PADWHEEL\|show\|order\|on=[01]*1'),
            ('build wheel', 'padwheel build 0 0', r'PADWHEEL\|page\||^\s*$|no output')]:
        out = mcp.verbs(line)[0]
        check('controller: ' + name, re.search(answer, out), out[-2000:])
        if name in ('large frame', 'order wheel'):
            save('pad-' + name.split()[0], mcp.look()[-1])
    mcp.stop()


def wasd():
    """With "WASD scrolls map" on, the orders on those keys move to keys that are free."""
    mcp.start_mission('SCG01EA')
    mcp.verbs('tick 300')

    def keys():
        return dict(re.findall(r'KEYS\|bind\|cmd=(\w+)\|key=([^|]*)', mcp.verbs('keys')[0]))

    before = keys()
    check('WASD off: the usual keys', [before.get(k) for k in ('attackmove', 'stop', 'rebuild')] == ['A', 'S', 'D'], before)
    mcp.verbs('gfx wasd_scroll 1')
    on = keys()
    check('WASD on: attack-move, stop and rebuild have a key of their own',
          [on.get(k) for k in ('attackmove', 'stop', 'rebuild')] == ['Q', 'F', 'R'], on)
    check('WASD on: no key does two things', len(set(on.values())) == len(on), on)
    check('WASD on: the other keys stay', {k for k in on if on[k] != before[k]} == {'attackmove', 'stop', 'rebuild'}, on)
    for name, answer in [('Q', 'attackmove'), ('F', 'stop'), ('R', 'rebuild'), ('E', 'selectview')]:
        out = mcp.verbs('keypress ' + name)[0]
        check('WASD on: %s is %s' % (name, answer), 'cmd=' + answer in out, out[-2000:])
    out = mcp.verbs('keybind guard S')[0]
    check('WASD on: a command cannot take S', 'KEYBIND|refused' in out, out[-2000:])
    mcp.verbs('gfx wasd_scroll 0')
    check('WASD off again: the usual keys are back', keys() == before, keys())
    mcp.stop()


def wishes():
    """Health bars on everything, and a route of several points without a word on the way."""
    mcp.start_mission('SCG01EA')
    mcp.verbs('tick 300')

    def bars(mode):
        out = mcp.verbs('gfx hb_mode %d\nhbdump' % mode)[0]
        return re.findall(r'^HB\|.*', out, re.M)

    none, chosen, always = bars(0), bars(1), bars(3)
    check('health bars: off, selected and always', not none and len(always) > len(chosen), (none, chosen, always))
    check('health bars: always shows unhurt units too', any('ratio=0x100' in b and 'sel=0' in b for b in always), always)
    bars(1)

    def route(quiet):
        out = mcp.verbs('\n'.join(['gfx enabled 1', 'gfx quiet_queue %d' % quiet, 'lclickobj E1:GoodGuy 0',
                                   'actcell 56 52 s', 'actcell 54 52 s', 'actcell 57 54 s']))[0]
        for _ in range(8):
            out += '\n' + mcp.verbs('tick 60')[0]
        return re.findall(r'^QUEUE\|.*', out, re.M)

    for name, quiet, held in (('off', 0, 0), ('on', 1, 2)):
        lines = route(quiet)
        check('silent waypoints %s: the soldier goes to all three points' % name,
              sum(l.startswith('QUEUE|issue') for l in lines) == 3, lines)
        check('silent waypoints %s: %d answers held back' % (name, held),
              sum(l.startswith('QUEUE|hush') for l in lines) == held, lines)
    mcp.stop()


def scrolling():
    """The map moves as fast in a large window as in a small one, and Classic shows more of it."""
    def speed(verb):
        out = mcp.verbs(verb)[0]
        xs = [float(x) for x in re.findall(r'^CAM\|[^|]*\|x=([-\d.]+)', out, re.M)]
        return (xs[0] - xs[-1]) * 10        # cells per second, over six frames of 1/60

    seen = {}
    # Elsewhere the desktop may be smaller than the large window.
    sizes = [(1280, 720), (2560, 1440)] if sys.platform.startswith('linux') else [(1280, 720)]
    for w, h in sizes:
        mcp.start_mission('SCG01EA', (w, h))
        mcp.verbs('tick 300\nscrollspeeds 3 3 3')
        for mode, name in enumerate(['Classic', 'N64', 'Enhanced']):
            mcp.verbs('gfxmode %d' % mode)
            edge = speed('cam 60 50\nedge L 6')
            push = speed('cam 60 50\nrdown %d %d\nrmove %d %d\nrpush 6' % (w * .4, h / 2, w * .1, h / 2))
            mcp.verbs('rup %d %d' % (w * .1, h / 2))
            check('%s at %d rows: the edge and the right button move the map' % (name, h), edge > 5 and push > 5, (edge, push))
            seen.setdefault(name, []).append((edge, push))
        mcp.verbs('gfxmode 0\ngfx classic_large 0\ncam 50 50')
        save('classic-usual-%d' % h, mcp.look()[-1])
        mcp.verbs('gfx classic_large 1\ncam 50 50')
        save('classic-larger-%d' % h, mcp.look()[-1])
        out = mcp.verbs('lclickobj E1:GoodGuy 0')[0]
        check('the larger Classic view at %d rows: a click finds the soldier' % h, 'type=E1' in out and 'selected' in out, out)
        mcp.stop()
    for name, v in seen.items():
        check('%s: the same speed in every window' % name,
              all(abs(a - b) < .1 * b for other in v for a, b in zip(other, v[0])), v)


def explanations():
    """The pointer on the power meter gives the numbers, on something to build what it is for."""
    w, h = 1280, 720
    mcp.start_mission('SCG05EA', (w, h))
    mcp.verbs('tick 2\npowerforce 200 250')
    for mode, name in ((0, 'Classic'), (1, 'N64'), (2, 'Enhanced')):
        mcp.verbs('gfxmode %d' % mode)
        spots = [(x, y) for x in range(w - 270, w - 4, 8) for y in range(h // 2, h - 60, 50)]
        text = ''
        for i in range(0, len(spots), 40):      # one answer has room for about this many
            text += mcp.verbs('\n'.join('sbhit %d %d' % q for q in spots[i:i + 40]))[0] + '\n'
        hits = {}
        for x, y, what in re.findall(r'^SBHIT\|(\d+),(\d+)\|(\w+)', text, re.M):
            hits.setdefault(what, (int(x), int(y)))
        check('%s: the sidebar has a power meter' % name, 'meter' in hits, hits)
        out = mcp.verbs('cursor %d %d\nsbtip' % hits.get('meter', (0, 0)))[0]
        check('%s: the power meter gives its numbers' % name, 'Made: 200/Used: 250/Short: 50' in out, out)
        if 'locked' in hits:
            out = mcp.verbs('cursor %d %d\nsbtip' % hits['locked'])[0]
            check('%s: a building says what it is for' % name, 'SBTIPHELP|' in out, out)
            out = mcp.verbs('gfx hover_help 0\nsbtip\ngfx hover_help 1')[0]
            check('%s: the explanations can be switched off' % name,
                  'SBTIPHELP|' not in out and 'name=-' not in out, out)
    check('Enhanced shows things that cannot be built yet', 'locked' in hits, hits)
    mcp.stop()


def launcher():
    """A new player has the unpacked programs and an empty folder of their own."""
    programs, data = mcp.find_programs(), mcp.find_data('td')
    exe = programs / ('OpenCNC3D.exe' if os.name == 'nt' else 'opencnc3d-launcher')
    own = mcp.user_folders()[0]
    own.mkdir(parents=True, exist_ok=True)
    shutil.copy(data / 'dosmenu.pack', own)     # the launcher's first, small download

    def run(*args, before=(), **env):
        p = subprocess.run([*before, str(exe)] + [str(a) for a in args], stdin=subprocess.DEVNULL,
                           stdout=subprocess.PIPE, stderr=subprocess.STDOUT, timeout=120,
                           env=dict(os.environ, **env))
        text = p.stdout
        # Without a console the Windows launcher writes what it has to say beside itself.
        for log in programs.glob('opencnc3d-launcher-log.txt'):
            text += log.read_bytes()
        return p.returncode, text.decode('utf-8', 'replace')

    code, out = run('--check', SDL_VIDEODRIVER='dummy')
    print(out, flush=True)
    check('the launcher keeps the game data in the folder of the player', str(own) in out, out)
    check('the site has the data of this version, for both games',
          code == 0 and 'both games can be installed' in out, out)

    # The data packages bring programs of their own. Put something in their place that
    # cannot run: the launcher has to start the game that came with it.
    names = ['opencnc3d-game.exe', 'opencnc3d', 'TiberianDawn.dll', 'TiberianDawn.dylib']
    aside = [n for n in names if (data / n).exists()]
    for n in aside:
        (data / n).rename(data / (n + '.aside'))
    OUT.mkdir(parents=True, exist_ok=True)
    shot = (OUT / 'launched').resolve()           # the game adds _join.png and more
    try:
        for n in names:
            (data / n).write_bytes(b'not a program')
        screen = ['xvfb-run', '-a'] if sys.platform.startswith('linux') else []
        code, out = run('--dir', data, '--play', '--', '--mpshot', shot, before=screen)
        for _ in range(60):
            if list(OUT.glob('launched_*.png')):
                break
            mcp.time.sleep(1)
        check('the launcher starts the game that came with it', list(OUT.glob('launched_*.png')), 'exit %s\n%s' % (code, out))
    finally:
        for n in names:
            (data / n).unlink()
        for n in aside:
            (data / (n + '.aside')).rename(data / n)


def main():
    steps = [menu, lambda: mission('SCG01EA'), lambda: mission('SCB01EA'), controller, wasd, wishes, scrolling, explanations]
    if os.environ.get('CI'):
        steps.append(launcher)
    for step in steps:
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
