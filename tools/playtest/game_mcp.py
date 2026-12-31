#!/usr/bin/env python3
"""An MCP server that plays OpenCNC3D, so that an AI assistant can test it.

It starts the game on a virtual screen, and gives the assistant tools to look, click,
type and run the game's own script verbs. A person can watch in a browser: the live view
is on http://127.0.0.1:8717 while a game runs. Nothing opens on the real desktop.

    claude mcp add opencnc3d -- python3 /path/to/tools/playtest/game_mcp.py

Linux only. Needs Xvfb, ffmpeg and libXtst, and gdb for crash reports. Python's standard
library is enough. See README.md in this folder.
"""
import base64, ctypes, http.server, json, os, pathlib, pty, re, shutil, signal
import subprocess, sys, tempfile, threading, time

REPO = pathlib.Path(__file__).resolve().parents[2]
PORT = int(os.environ.get('OPENCNC3D_VIEW_PORT', '8717'))
SIZE = (1280, 720)


def find_programs():
    for d in (os.environ.get('OPENCNC3D_BIN'), REPO / 'build/linux', '/usr/lib/opencnc3d'):
        if d and (pathlib.Path(d) / 'cnc_eyes').is_file():
            return pathlib.Path(d)
    raise RuntimeError('no game programs: build them, install the package, or set OPENCNC3D_BIN')


def find_data(module):
    menu = 'ra3d/dosmenu.pack' if module == 'ra3d' else 'dosmenu.pack'
    share = pathlib.Path(os.environ.get('XDG_DATA_HOME') or pathlib.Path.home() / '.local/share')
    for d in (os.environ.get('OPENCNC3D_DATA'), share / 'OpenCNC3D',
              share / 'Slipgate Ironworks/OpenCNC3D'):
        if d and (pathlib.Path(d) / menu).is_file():
            return pathlib.Path(d)
    raise RuntimeError('no game data for this game: install it with the launcher, or set OPENCNC3D_DATA')


class Screen:
    """A virtual X display, with a mouse and a keyboard."""

    def __init__(self):
        r, w = os.pipe()
        # Xvfb picks a free display itself and writes its number to the pipe.
        self.proc = subprocess.Popen(
            ['Xvfb', '-displayfd', str(w), '-screen', '0', '%dx%dx24' % SIZE, '+extension', 'GLX',
             '-nolisten', 'tcp'], pass_fds=[w], stdin=subprocess.DEVNULL,
            stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        os.close(w)
        with os.fdopen(r) as f:
            self.name = ':' + f.readline().strip()
        if self.name == ':':
            raise RuntimeError('Xvfb did not start')
        self.x = ctypes.CDLL('libX11.so.6')
        self.t = ctypes.CDLL('libXtst.so.6')
        self.x.XOpenDisplay.restype = ctypes.c_void_p
        self.x.XStringToKeysym.restype = ctypes.c_ulong
        self.d = ctypes.c_void_p(self.x.XOpenDisplay(self.name.encode()))

    def _sync(self, pause=0.1):
        self.x.XSync(self.d, 0)
        time.sleep(pause)

    def move(self, x, y):
        self.t.XTestFakeMotionEvent(self.d, -1, int(x), int(y), ctypes.c_ulong(0))
        self._sync()

    def button(self, n, down):
        self.t.XTestFakeButtonEvent(self.d, n, int(down), ctypes.c_ulong(0))
        self._sync()

    def key(self, name):
        sym = self.x.XStringToKeysym(name.encode())
        if not sym:
            raise ValueError('unknown key %r: use X names such as Escape, Return, space, a' % name)
        code = self.x.XKeysymToKeycode(self.d, ctypes.c_ulong(sym))
        for down in (1, 0):
            self.t.XTestFakeKeyEvent(self.d, code, down, ctypes.c_ulong(0))
            self._sync()

    def picture(self):
        return subprocess.run(
            ['ffmpeg', '-v', 'error', '-f', 'x11grab', '-video_size', '%dx%d' % SIZE, '-i',
             self.name, '-frames:v', '1', '-f', 'image2pipe', '-c:v', 'png', '-'],
            stdout=subprocess.PIPE, stderr=subprocess.DEVNULL, timeout=20).stdout

    def close(self):
        self.x.XCloseDisplay(self.d)
        self.proc.terminate()
        self.proc.wait()


class Game:
    """One running game. mode is 'menu' (the whole program, in real time) or 'mission'
    (one mission that moves only when a script verb tells it to, so runs repeat exactly)."""

    def __init__(self, mode, scenario=None, classic=True, module='td'):
        self.mode = mode
        self.work = pathlib.Path(tempfile.mkdtemp(prefix='opencnc3d-test-'))
        self.log = []
        self.last = b''
        self.n = 0
        self.fifo = None
        programs, data = find_programs(), find_data(module)
        self.screen = Screen()
        env = dict(os.environ, DISPLAY=self.screen.name, SDL_VIDEODRIVER='x11',
                   SDL_AUDIODRIVER='dummy', LIBGL_ALWAYS_SOFTWARE='1', LP_NUM_THREADS='4',
                   HOME=str(self.work), XDG_DATA_HOME=str(self.work / 'share'))
        env.pop('WAYLAND_DISPLAY', None)
        if mode == 'menu':
            cmd = [programs / 'opencnc3d', '--no-movies'] + (['--classic'] if classic else [])
            if module != 'td':
                cmd += ['--module', module]
        else:
            path = self.work / 'verbs'
            os.mkfifo(path)
            cmd = [programs / 'cnc_eyes', '--scen', scenario, '--script', path]
            if (data / (scenario + '.pack')).is_file():
                cmd += ['--pack', scenario + '.pack']
        cmd = [str(c) for c in cmd]
        if shutil.which('gdb'):
            # Quiet unless the game crashes, and then the place in the code.
            cmd = ['gdb', '-q', '-batch', '-iex', 'set debuginfod enabled off',
                   '-ex', 'set print thread-events off', '-ex', 'handle SIGPIPE nostop noprint',
                   '-ex', 'run', '-ex', 'bt 25', '-ex', 'kill', '--args'] + cmd
        # A terminal, not a pipe: the game would hold its output back in a pipe.
        master, slave = pty.openpty()
        self.proc = subprocess.Popen(cmd, cwd=data, env=env, stdin=subprocess.DEVNULL,
                                     stdout=slave, stderr=slave, start_new_session=True)
        os.close(slave)
        threading.Thread(target=self._read, args=(master,), daemon=True).start()
        if mode == 'mission':
            # Opening it waits for the game to open its end, so ask without waiting.
            end = time.time() + 60
            while self.fifo is None:
                try:
                    self.fifo = os.open(path, os.O_WRONLY | os.O_NONBLOCK)
                    os.set_blocking(self.fifo, True)
                except OSError:
                    if self.proc.poll() is not None or time.time() > end:
                        text = self.tail(30)
                        self.close()
                        raise RuntimeError('the mission did not start:\n' + text)
                    time.sleep(0.1)

    def _read(self, fd):
        with os.fdopen(fd, 'r', errors='replace') as f:
            try:
                for line in f:
                    self.log.append(line.rstrip('\r\n'))
            except OSError:
                pass            # how a terminal says that the program is gone

    def tail(self, n, pattern=None):
        lines = self.log
        if pattern:
            lines = [l for l in lines if re.search(pattern, l, re.I)]
        return '\n'.join(lines[-n:])

    def running(self):
        return self.proc.poll() is None

    def verbs(self, text, timeout=60):
        """Run script verbs, and return what the game printed for them."""
        if self.mode != 'mission':
            raise RuntimeError('script verbs need start_mission')
        self.n += 1
        mark, start = 'DONE-%d' % self.n, len(self.log)
        try:
            os.write(self.fifo, (text.strip() + '\necho ' + mark + '\n').encode())
        except BrokenPipeError:
            pass
        end = time.time() + timeout
        while time.time() < end:
            for i, line in enumerate(self.log[start:], start):
                if mark in line:
                    return '\n'.join(self.log[start:i])
            if not self.running():
                return '\n'.join(self.log[start:]) + '\nTHE GAME HAS STOPPED'
            time.sleep(0.02)
        return '\n'.join(self.log[start:]) + '\nNO ANSWER within %d s' % timeout

    def picture(self):
        if self.mode == 'mission':
            path = self.work / ('shot%d.png' % (self.n + 1))
            out = self.verbs('shot %s' % path)
            if not path.is_file():
                raise RuntimeError('no picture:\n' + out[-1500:])
            self.last = path.read_bytes()
            path.unlink()
        else:
            self.last = self.screen.picture()
        return self.last

    def close(self):
        if self.fifo is not None:
            os.close(self.fifo)
        if self.running():
            os.killpg(self.proc.pid, signal.SIGTERM)
            try:
                self.proc.wait(5)
            except subprocess.TimeoutExpired:
                os.killpg(self.proc.pid, signal.SIGKILL)
                self.proc.wait()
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


def start_mission(scenario='SCG01EA'):
    if not re.fullmatch(r'[A-Za-z0-9]{4,12}', scenario):
        raise ValueError('a scenario is a name such as SCG01EA (GDI 1) or SCB01EA (Nod 1)')
    g = replace(mode='mission', scenario=scenario)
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
    s = need().screen
    n = {'left': 1, 'middle': 2, 'right': 3}[button]
    s.move(x, y)
    s.button(n, True)
    if to_x is not None and to_y is not None:
        s.move((x + to_x) / 2, (y + to_y) / 2)
        s.move(to_x, to_y)
    s.button(n, False)
    time.sleep(min(float(wait), 30))
    return look()


def key(name, wait=1.0):
    need().screen.key(name)
    time.sleep(min(float(wait), 30))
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
    'look': (look, 'Take a picture of the game (1280x720).', schema()),
    'mouse': (mouse, 'Click at x,y in a start_game game, or drag to to_x,to_y. Returns a picture.',
              schema(x=dict(NUM, required=True), y=dict(NUM, required=True),
                     button={'type': 'string', 'enum': ['left', 'middle', 'right']},
                     to_x=dict(NUM), to_y=dict(NUM), wait=dict(NUM))),
    'key': (key, 'Press a key, by its X name: Escape, Return, space, a. Returns a picture.',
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
