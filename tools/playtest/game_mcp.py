#!/usr/bin/env python3
"""An MCP server that plays OpenCNC3D, so that an AI assistant can test it.

It starts the game out of sight, and gives the assistant tools to look, click,
type and run the game's own script verbs. A person can watch in a browser: the live view
is on http://127.0.0.1:8717 while a game runs. No window opens.

Any assistant whose app supports MCP can use it. README.md in this folder says how.

For Linux, Windows and macOS, with nothing but Python's standard library. Linux also needs
Xvfb. With gdb a crash comes with a backtrace. See README.md in this folder.
"""
import base64, http.server, json, os, pathlib, re, shutil, signal, struct
import subprocess, sys, tempfile, threading, time, zlib

REPO = pathlib.Path(__file__).resolve().parents[2]
PORT = int(os.environ.get('OPENCNC3D_VIEW_PORT', '8717'))


def first(folders, *names):
    for d in folders:
        if d and any((pathlib.Path(d) / n).is_file() for n in names):
            return pathlib.Path(d).resolve()


def user_folders():
    home = pathlib.Path.home()
    if os.name == 'nt':
        local = pathlib.Path(os.environ.get('LOCALAPPDATA') or home / 'AppData/Local')
        roaming = pathlib.Path(os.environ.get('APPDATA') or home / 'AppData/Roaming')
        return [roaming / 'OpenCNC3D', local / 'OpenCNC3D', local / 'Programs/OpenCNC3D']
    if sys.platform == 'darwin':
        return [home / 'Library/Application Support/OpenCNC3D']
    share = pathlib.Path(os.environ.get('XDG_DATA_HOME') or home / '.local/share')
    return [share / 'OpenCNC3D', share / 'Slipgate Ironworks/OpenCNC3D']


def find_programs():
    d = first([os.environ.get('OPENCNC3D_BIN'), REPO / 'build/linux', REPO / 'build/win',
               REPO / 'build/mac', '/usr/lib/opencnc3d'] + user_folders(),
              'cnc_eyes', 'cnc_eyes.exe')
    if d:
        return d
    raise RuntimeError('no game programs: build them, install the package, or set OPENCNC3D_BIN')


def find_data(module):
    d = first([os.environ.get('OPENCNC3D_DATA')] + user_folders(),
              'ra3d/dosmenu.pack' if module == 'ra3d' else 'dosmenu.pack')
    if d:
        return d
    raise RuntimeError('no game data for this game: install it with the launcher, or set '
                       'OPENCNC3D_DATA')


def find_exe(folder, name):
    # Windows calls the game opencnc3d-game.exe, because OpenCNC3D.exe is the launcher.
    for n in (name + '-game.exe', name + '.exe', name) if os.name == 'nt' else (name,):
        if (folder / n).is_file():
            return folder / n
    raise RuntimeError('no %s in %s' % (name, folder))


class Screen:
    """Linux only: a virtual X display, so that it works without a desktop. On Windows and
    macOS the game draws into a hidden window instead."""

    def __init__(self, size):
        r, w = os.pipe()
        # Xvfb picks a free display itself and writes its number to the pipe.
        self.proc = subprocess.Popen(
            ['Xvfb', '-displayfd', str(w), '-screen', '0', '%dx%dx24' % size, '+extension', 'GLX',
             '-nolisten', 'tcp'], pass_fds=[w], stdin=subprocess.DEVNULL,
            stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        os.close(w)
        with os.fdopen(r) as f:
            self.name = ':' + f.readline().strip()
        if self.name == ':':
            raise RuntimeError('Xvfb did not start')

    def close(self):
        self.proc.terminate()
        self.proc.wait()


def png(ppm):
    """The game writes the plainest picture there is. Make a PNG of it."""
    _, size, _, px = ppm.split(b'\n', 3)
    w, h = map(int, size.split())
    rows = b''.join(b'\0' + px[y * w * 3:(y + 1) * w * 3] for y in range(h))

    def chunk(kind, data):
        return (struct.pack('>I', len(data)) + kind + data
                + struct.pack('>I', zlib.crc32(kind + data)))
    return (b'\x89PNG\r\n\x1a\n' + chunk(b'IHDR', struct.pack('>IIBBBBB', w, h, 8, 2, 0, 0, 0))
            + chunk(b'IDAT', zlib.compress(rows, 1)) + chunk(b'IEND', b''))


class Game:
    """One running game, driven over its standard input. mode is 'menu' (the whole program, in
    real time) or 'mission' (one mission that moves only when a script verb tells it to, so
    runs repeat exactly)."""

    def __init__(self, mode, scenario=None, classic=True, module='td',
                 size=(1280, 720)):
        self.mode = mode
        self.log = []
        self.last = b''
        self.n = 0
        programs, data = find_programs(), find_data(module)
        self.work = pathlib.Path(tempfile.mkdtemp(prefix='opencnc3d-test-'))
        self.screen = Screen(size) if sys.platform.startswith('linux') else None
        env = dict(os.environ, SDL_AUDIODRIVER='dummy')
        # Its own empty home, so that a test never touches the player's saves and settings.
        for k in ('HOME', 'XDG_DATA_HOME', 'XDG_CONFIG_HOME', 'APPDATA', 'LOCALAPPDATA',
                  'USERPROFILE'):
            env[k] = str(self.work)
        if self.screen:
            env.update(DISPLAY=self.screen.name, SDL_VIDEODRIVER='x11',
                       LIBGL_ALWAYS_SOFTWARE='1', LP_NUM_THREADS='4')
            env.pop('WAYLAND_DISPLAY', None)
        if mode == 'menu':
            cmd = [find_exe(programs, 'opencnc3d'), '--remote', '--no-movies']
            cmd += ['--classic'] if classic else []
            cmd += ['--module', module] if module != 'td' else []
        else:
            cmd = [find_exe(programs, 'cnc_eyes'), '--scen', scenario, '--script', '-',
                   '--w', size[0], '--h', size[1]]
            if (data / (scenario + '.pack')).is_file():
                cmd += ['--pack', scenario + '.pack']
        cmd = [str(c) for c in cmd]
        if os.name != 'nt' and shutil.which('gdb'):
            # Quiet unless the game crashes, and then the place in the code.
            # The echo is there because newer versions of gdb exit with 1 when their last command
            # fails, and bt fails when the game has ended normally.
            cmd = ['gdb', '-q', '-batch', '-return-child-result', '-iex', 'set debuginfod enabled off',
                   '-ex', 'set print thread-events off', '-ex', 'handle SIGPIPE nostop noprint',
                   '-ex', 'run', '-ex', 'bt 25', '-ex', 'echo \\n', '--args'] + cmd
        how = {'start_new_session': True} if os.name != 'nt' else {}
        self.proc = subprocess.Popen(cmd, cwd=str(data), env=env, stdin=subprocess.PIPE,
                                     stdout=subprocess.PIPE, stderr=subprocess.STDOUT, **how)
        self.reader = threading.Thread(target=self._read, daemon=True)
        self.reader.start()
        out = self.send([], 90)
        if not self.running() or 'NO ANSWER' in out[-60:]:
            text = self.tail(30)
            self.close()
            raise RuntimeError('the game did not start:\n' + text)

    def _read(self):
        for line in self.proc.stdout:
            self.log.append(line.decode('utf-8', 'replace').rstrip('\r\n'))

    def tail(self, n, pattern=None):
        lines = self.log
        if pattern:
            lines = [l for l in lines if re.search(pattern, l, re.I)]
        return '\n'.join(lines[-n:])

    def running(self):
        return self.proc.poll() is None

    def send(self, lines, timeout=60):
        """Send commands, wait until the game has done them, return what it printed."""
        self.n += 1
        mark, start = 'DONE-%d.' % self.n, len(self.log)
        echo = 'echo ' if self.mode == 'mission' else 'say '
        try:
            self.proc.stdin.write(('\n'.join(list(lines) + [echo + mark]) + '\n').encode())
            self.proc.stdin.flush()
        except OSError:
            pass                # it has gone: said below
        end, seen = time.time() + timeout, start
        while time.time() < end:
            gone = not self.running()
            if gone:
                self.reader.join(2)
            while seen < len(self.log):
                if mark in self.log[seen]:
                    return '\n'.join(self.log[start:seen])
                seen += 1
            if gone:
                return '\n'.join(self.log[start:]) + '\nTHE GAME HAS STOPPED'
            time.sleep(0.01)
        return '\n'.join(self.log[start:]) + '\nNO ANSWER within %d s' % timeout

    def verbs(self, text, timeout=60):
        if self.mode != 'mission':
            raise RuntimeError('script verbs need start_mission')
        return self.send(text.strip().splitlines(), timeout)

    def play(self, *lines):
        if self.mode != 'menu':
            raise RuntimeError('the mouse and the keys need start_game')
        return self.send(lines, 90)

    def picture(self):
        path = self.work / ('shot%d.%s' % (self.n, 'png' if self.mode == 'mission' else 'ppm'))
        out = self.send(['shot %s' % path])
        if not path.is_file():
            raise RuntimeError('no picture:\n' + out[-1500:])
        data = path.read_bytes()
        path.unlink()
        self.last = data if self.mode == 'mission' else png(data)
        return self.last

    def close(self):
        try:
            self.proc.stdin.close()     # the game quits at the end of its input
        except OSError:
            pass
        try:
            self.proc.wait(5)
        except subprocess.TimeoutExpired:
            if os.name == 'nt':
                self.proc.kill()
            else:
                os.killpg(self.proc.pid, signal.SIGKILL)
            self.proc.wait()
        if self.screen:
            self.screen.close()
        shutil.rmtree(self.work, ignore_errors=True)


GAME = None
LOCK = threading.RLock()

PAGE = b'''<!doctype html><title>OpenCNC3D live view</title>
<style>body{background:#111;color:#ccc;font:14px sans-serif;margin:16px}
img{max-width:100%;border:1px solid #333}pre{white-space:pre-wrap;color:#8a8}</style>
<h3>OpenCNC3D live view</h3><img id=i><pre id=l></pre><script>
async function f(){try{let r=await fetch('/frame');if(r.ok&&r.status==200){
let u=URL.createObjectURL(await r.blob()),o=i.src;i.src=u;if(o)URL.revokeObjectURL(o)}
l.textContent=await(await fetch('/log')).text()}catch(e){}setTimeout(f,700)}f()</script>'''


class View(http.server.BaseHTTPRequestHandler):
    def do_GET(self):
        # Only this machine's own browser, under its own name: a web page elsewhere that
        # points a name at 127.0.0.1 is refused.
        if self.headers.get('Host') not in ('127.0.0.1:%d' % PORT, 'localhost:%d' % PORT):
            return self.send_error(403)
        game, kind, body = GAME, 'text/plain; charset=utf-8', b''
        if self.path == '/':
            kind, body = 'text/html', PAGE
        elif self.path == '/log':
            body = (game.tail(12) if game else 'no game is running').encode()
        elif self.path == '/frame':
            if game and game.mode == 'menu' and game.running() and LOCK.acquire(timeout=0.2):
                try:
                    game.picture()
                except Exception:
                    pass
                finally:
                    LOCK.release()
            # A mission is shown as of its last picture: taking one would run a verb.
            kind, body = 'image/png', game.last if game else b''
        else:
            return self.send_error(404)
        self.send_response(200 if body else 204)
        self.send_header('Content-Type', kind)
        self.send_header('Content-Length', str(len(body)))
        self.end_headers()
        self.wfile.write(body)

    def log_message(self, *a):
        pass


def need():
    if GAME is None:
        raise RuntimeError('no game is running: use start_game or start_mission')
    return GAME


def replace(**kw):
    global GAME
    stop()
    GAME = Game(**kw)
    return GAME


def start_game(classic=True, module='td'):
    g = replace(mode='menu', classic=classic, module=module)
    end = time.time() + 40
    while time.time() < end and g.running() and not g.tail(1, r'APP\|state\|'):
        time.sleep(0.2)
    time.sleep(2)
    return [g.tail(5), g.picture()]


def start_mission(scenario='SCG01EA', size=(1280, 720)):
    if not re.fullmatch(r'[A-Za-z0-9]{4,12}', scenario):
        raise ValueError('a scenario is a name such as SCG01EA (GDI 1) or SCB01EA (Nod 1)')
    g = replace(mode='mission', scenario=scenario, size=size)
    g.verbs('tick 1')
    return [g.tail(3), g.picture()]


def stop():
    global GAME
    if GAME is None:
        return ['no game was running']
    game, GAME = GAME, None
    game.close()
    return ['stopped']


def look():
    return [need().picture()]


def mouse(x, y, button='left', to_x=None, to_y=None, wait=1.0):
    n = {'left': 1, 'middle': 2, 'right': 3}[button]
    todo = ['move %d %d' % (x, y), 'wait 100', 'down %d' % n, 'wait 100']
    if to_x is not None and to_y is not None:
        todo += ['move %d %d' % ((x + to_x) / 2, (y + to_y) / 2), 'wait 100',
                 'move %d %d' % (to_x, to_y), 'wait 100']
    need().play(*todo, 'up %d' % n, 'wait %d' % (min(float(wait), 30) * 1000))
    return look()


def key(name, wait=1.0):
    out = need().play('key ' + name, 'wait %d' % (min(float(wait), 30) * 1000))
    if 'REMOTE|unknown key' in out:
        raise ValueError('unknown key %r: use SDL names such as Escape, Return, Space, A' % name)
    return look()


def verbs(text, picture=False):
    out = need().verbs(text)
    if len(out) > 20000:
        out = out[:10000] + '\n... cut ...\n' + out[-10000:]
    return [out or '(no output)'] + (look() if picture and GAME.running() else [])


def log(lines=60, pattern=None):
    g = need()
    state = 'running' if g.running() else 'STOPPED, exit %s' % g.proc.returncode
    return ['%s, %s\n%s' % (g.mode, state, g.tail(min(int(lines), 500), pattern))]


def verb_list(pattern=''):
    text = (REPO / 'game/cnc_eyes.cpp').read_text(errors='replace')
    found = sorted(set(re.findall(r'!strcmp\(cmd, "(\w+)"\)', text)))
    return [' '.join(v for v in found if re.search(pattern, v, re.I))]


def schema(**props):
    need_ = [k for k, v in props.items() if v.pop('required', False)]
    return {'type': 'object', 'properties': props, 'required': need_}


NUM, STR, BOOL = {'type': 'number'}, {'type': 'string'}, {'type': 'boolean'}
TOOLS = {
    'start_game': (start_game, 'Start the whole game at its main menu, in real time, for clicking '
                   'through it. classic=false uses the Enhanced graphics, which are very slow here. '
                   'module=ra3d is Red Alert.',
                   schema(classic=dict(BOOL), module={'type': 'string', 'enum': ['td', 'ra3d']})),
    'start_mission': (start_mission, 'Start one Tiberian Dawn mission for run_verbs. Time stands still between '
                      'verbs, so a bug can be repeated exactly.', schema(scenario=dict(STR))),
    'stop': (stop, 'Stop the game.', schema()),
    'look': (look, 'Take a picture of the game. mouse uses its pixels.', schema()),
    'mouse': (mouse, 'Click at x,y in a start_game game, or drag to to_x,to_y. Returns a picture.',
              schema(x=dict(NUM, required=True), y=dict(NUM, required=True),
                     button={'type': 'string', 'enum': ['left', 'middle', 'right']},
                     to_x=dict(NUM), to_y=dict(NUM), wait=dict(NUM))),
    'key': (key, 'Press a key, by its SDL name: Escape, Return, Space, A. Returns a picture.',
            schema(name=dict(STR, required=True), wait=dict(NUM))),
    'run_verbs': (verbs, "Run the game's script verbs in a start_mission game, one per line, and "
                  'return their output. For example "tick 60", "dumpobj", "cam 30 40".',
                  schema(text=dict(STR, required=True), picture=dict(BOOL))),
    'list_verbs': (verb_list, 'List the script verbs, optionally only those matching a pattern. '
                   'Their code is in script_line and its parts in game/cnc_eyes.cpp.',
                   schema(pattern=dict(STR))),
    'log': (log, "Read the end of the game's log. After a crash it holds the backtrace.",
            schema(lines=dict(NUM), pattern=dict(STR))),
}


def content(parts):
    return [{'type': 'text', 'text': p} if isinstance(p, str) else
            {'type': 'image', 'mimeType': 'image/png', 'data': base64.b64encode(p).decode()}
            for p in parts if p]


def answer(method, params):
    if method == 'initialize':
        return {'protocolVersion': params.get('protocolVersion', '2025-06-18'),
                'capabilities': {'tools': {}},
                'serverInfo': {'name': 'opencnc3d', 'version': '1.0'},
                'instructions': 'Plays OpenCNC3D on a virtual screen. A person can watch on '
                                'http://127.0.0.1:%d.' % PORT}
    if method == 'ping':
        return {}
    if method == 'tools/list':
        return {'tools': [{'name': n, 'description': d, 'inputSchema': s}
                          for n, (_, d, s) in TOOLS.items()]}
    if method == 'tools/call':
        if params.get('name') not in TOOLS:
            raise KeyError('unknown tool')
        try:
            with LOCK:
                return {'content': content(TOOLS[params['name']][0](**params.get('arguments') or {}))}
        except Exception as e:
            return {'content': content(['%s: %s' % (type(e).__name__, e)]), 'isError': True}
    raise KeyError('unknown method ' + method)


def main():
    signal.signal(signal.SIGTERM, lambda *a: sys.exit(0))
    sys.stdin.reconfigure(encoding='utf-8')
    sys.stdout.reconfigure(encoding='utf-8', newline='\n')
    try:
        view = http.server.ThreadingHTTPServer(('127.0.0.1', PORT), View)
        threading.Thread(target=view.serve_forever, daemon=True).start()
    except OSError as e:
        print('no live view: %s' % e, file=sys.stderr)
    try:
        for line in sys.stdin:
            if not line.strip():
                continue
            ask = json.loads(line)
            if 'id' not in ask:
                continue        # a notification wants no answer
            reply = {'jsonrpc': '2.0', 'id': ask['id']}
            try:
                reply['result'] = answer(ask.get('method', ''), ask.get('params') or {})
            except KeyError as e:
                reply['error'] = {'code': -32601, 'message': str(e.args[0])}
            print(json.dumps(reply), flush=True)
    finally:
        stop()


if __name__ == '__main__':
    main()
