#!/bin/sh
# Test the launcher's own update with a pretend GitHub on this computer.
set -eu
cd "$(dirname "$0")/../.."
W=$(mktemp -d); trap 'kill $SERVER 2>/dev/null || true; rm -rf "$W"' EXIT
SERVER=
# shellcheck disable=SC2046
${CC:-cc} -std=gnu99 -Wall -Wextra -Ilauncher -Igame -Imenu -Ivideo $(sdl2-config --cflags) -o "$W/t" \
    tests/self/test.c launcher/lself.c launcher/ljson.c launcher/lzip.c launcher/lnet.c \
    $(sdl2-config --libs) -lcurl -lz
"$W/t"
python3 -I - "$W" <<'P'
import hashlib, io, json, os, sys, tarfile, zipfile
w = sys.argv[1]; os.makedirs(w + '/www')
def pack(name, data, bad=False):
    open(f'{w}/www/{name}', 'wb').write(data)
    return dict(name=name, size=len(data), digest='sha256:' + hashlib.sha256(data + b'x' * bad).hexdigest())
t = io.BytesIO()
with tarfile.open(fileobj=t, mode='w:gz') as f:
    for n, b in (('programs/start.sh', b'new'), ('programs/lib/a.so', b'new lib'), ('programs/added', b'added'), ('install.sh', b'no')):
        i = tarfile.TarInfo('OpenCNC3D-2/' + n); i.size = len(b); i.mode = 0o755; f.addfile(i, io.BytesIO(b))
z = io.BytesIO()
with zipfile.ZipFile(z, 'w') as f:
    f.writestr('OpenCNC3D-2/OpenCNC3D.exe', 'new'); f.writestr('OpenCNC3D-2/lib/a.so', 'new lib'); f.writestr('OpenCNC3D-2/added', 'added')
json.dump([pack('o-2-steamdeck-bazzite.tar.gz', t.getvalue()), pack('o-2-windows-x86_64.zip', z.getvalue()), pack('o-2-x86_64.AppImage', b'new image')], open(w + '/good', 'w'))
P
cat > "$W/serve.py" <<'P'
import http.server, json, os, sys
w = sys.argv[1]
class H(http.server.BaseHTTPRequestHandler):
    def do_GET(self):
        if self.path == '/latest':
            a = json.load(open(w + '/good'))
            for x in a:
                x['browser_download_url'] = 'http://127.0.0.1:%d/%s' % (self.server.server_port, x['name'])
                if os.path.exists(w + '/bad'): x['digest'] = 'sha256:' + '0' * 64
            b = json.dumps(dict(tag_name='v0.9.12+betterinc.10', assets=a)).encode()
        else:
            b = open(w + '/www/' + os.path.basename(self.path), 'rb').read()
        self.send_response(200); self.send_header('Content-Length', str(len(b))); self.end_headers(); self.wfile.write(b)
    def log_message(self, *a): pass
s = http.server.HTTPServer(('127.0.0.1', 0), H)
open(w + '/port.new', 'w').write(str(s.server_port)); os.rename(w + '/port.new', w + '/port'); s.serve_forever()
P
python3 -I "$W/serve.py" "$W" & SERVER=$!
for _ in 1 2 3 4 5 6 7 8 9 10; do [ -f "$W/port" ] && break; sleep 0.3; done
OPENCNC3D_SELF_TEST="http://127.0.0.1:$(cat "$W/port")/"; export OPENCNC3D_SELF_TEST
say() { echo "ok      $1"; }
for kind in 1 3; do
    D="$W/my games $kind"; mkdir -p "$D/lib"; echo old > "$D/start.sh"; echo old > "$D/OpenCNC3D.exe"; echo old > "$D/lib/a.so"; echo mine > "$D/save"
    cp -R "$D" "$W/before"
    : > "$W/bad"
    "$W/t" $kind "$D" 0.9.12+betterinc.9 && exit 1
    diff -r "$D" "$W/before"; say "kind $kind: a wrong hash changes nothing"
    rm "$W/bad"
    mkdir "$D/added"; : > "$D/added/x"; chmod 555 "$D/lib"   # lib cannot be written: half way it fails
    if [ "$(id -u)" != 0 ]; then
        "$W/t" $kind "$D" 0.9.12+betterinc.9 && exit 1
        chmod 755 "$D/lib"; rm -r "$D/added"
        diff -r "$D" "$W/before"; say "kind $kind: a failure puts the old files back"
    else chmod 755 "$D/lib"; rm -r "$D/added"; fi
    "$W/t" $kind "$D" 0.9.12+betterinc.9
    [ "$(cat "$D/lib/a.so")" = "new lib" ]; [ "$(cat "$D/added")" = added ]; [ "$(cat "$D/save")" = mine ]
    [ ! -e "$D/install.sh" ]; [ ! -e "$D/opencnc3d-update" ]; [ "$(cat "$D/lib/a.so.before-update")" = old ]
    say "kind $kind: the new files are in place, the save is still there"
    rm -rf "$W/before"
done
echo old > "$W/game.AppImage"; "$W/t" 2 "$W/game.AppImage" 0.9.12+betterinc.9
[ "$(cat "$W/game.AppImage")" = "new image" ] && [ -x "$W/game.AppImage" ]; say "the AppImage is replaced"
"$W/t" 2 "$W/game.AppImage" 0.9.12+betterinc.10 && exit 1
say "nothing happens when this is the newest version"
echo "ALL PASSED"
