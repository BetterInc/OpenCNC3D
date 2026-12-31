"""The renderer's source as text, for the tests and tools that look something up in it.

The renderer was one file, game/cnc_eyes.cpp, that included its headers, and nearly everything
in it was static. It is now the files on game/eyes_sources.txt: a header only declares most
functions and variables, and an eyes_*.cpp defines them. A test that takes a function out of
the source to try it alone should not need to know where it went:

    text(repo)          game/cnc_eyes.cpp in the old form: every definition back in the place
                        where it is now declared, and static again
    header(repo, name)  the same for one header, such as game/water_mod.h
    tree(repo, out)     a copy of game/ in the old form, for a test that compiles headers
    paths(repo)         the files as they are, for a checksum
    holding(...)        the one file to change

A tree without the list is an older one, and its files are returned untouched.
"""
from bisect import bisect_left
from functools import lru_cache
from pathlib import Path
import os
import re
import shutil

LIST = "game/eyes_sources.txt"
_TOKEN = re.compile(r'//[^\n]*|/\*.*?\*/|R"(\w*)\(.*?\)\1"|"(?:\\.|[^"\\\n])*"|\'(?:\\.|[^\'\\\n])+\''
                    r'|^[ \t]*#(?:\\\n|/\*.*?\*/|[^\n])*|[{}();]', re.S | re.M)
_NOISE = re.compile(r'//[^\n]*|/\*.*?\*/', re.S)
_ORIGIN = re.compile(r"^/\* -{10} (\S+) -{10} \*/", re.M)   # in the parts, the file that the code came from
_INCLUDE = re.compile(r'^[ \t]*#[ \t]*include[ \t]*"([^"]+)"', re.M)


def paths(repo):
    """The renderer's files, relative to the repository."""
    listing = Path(repo) / LIST
    if not listing.is_file():
        return ["game/cnc_eyes.cpp"]
    lines = (line.split("#")[0].strip() for line in listing.read_text().splitlines())
    return [line for line in lines if line]


def _read(path):
    """A file, with what only the parts see (OPENCNC3D_EYES_PARTS) left out."""
    text = Path(path).read_text(encoding="utf-8", errors="surrogateescape")
    if "#ifdef OPENCNC3D_EYES_PARTS" not in text:
        return text
    out, depth, state = [], 0, None
    for line in text.split("\n"):
        word = re.match(r"\s*#\s*(if|else|endif)", line)
        word = word and word[1]
        if state is None:
            if line.strip() == "#ifdef OPENCNC3D_EYES_PARTS":
                state, depth = "parts", 0
            else:
                out.append(line)
            continue
        if not depth and word in ("else", "endif"):
            state = "others" if word == "else" else None
            continue
        depth += (word == "if") - (word == "endif")
        if state == "others":
            out.append(line)
    return "\n".join(out)


def _statements(text):
    """The statements at file level as (start, end, brace): brace is where a function's body
    starts and -1 for anything else. Comments and # lines between them are in none."""
    out = []
    for start, end, brace in _top_level(text):
        if brace >= 0 and re.match(r"namespace\b", text[start:brace]):
            out += [(a + brace + 1, b + brace + 1, c + brace + 1 if c >= 0 else -1)
                    for a, b, c in _statements(text[brace + 1:end - 1])]
        else:
            out.append((start, end, brace))
    return out


def _top_level(text):
    out, start, pos, braces, parens, brace = [], None, 0, 0, 0, -1
    for m in _TOKEN.finditer(text):
        token = m[0]
        if start is None:
            code = re.search(r"\S", text[pos:m.start()])
            if code:
                start, brace = pos + code.start(), -1
        if token.lstrip()[0] in "/#\"'R":
            if start is None:
                pos = m.end()
            continue
        if start is None:
            start, brace = m.start(), -1
        if token == "(":
            parens += 1
        elif token == ")":
            parens -= 1
        elif token == "{":
            if not braces and not parens and brace < 0:
                brace = m.start()
            braces += 1
        elif token == "}":
            braces -= 1
            if not braces and not parens and brace >= 0 and re.search(
                    r"\)\s*(const\s*)?$|^\s*(namespace\b|extern\s*\"\")", _NOISE.sub("", text[start:brace])):
                out.append((start, m.end(), brace))
                start, pos = None, m.end()
        elif token == ";" and not braces and not parens:
            out.append((start, m.end(), -1))
            start, pos = None, m.end()
    return out


def _function(head):
    """(name, parameter types) of a function's head, or None. Names and defaults of the
    parameters may differ between a declaration and the definition."""
    head = " ".join(_NOISE.sub(" ", head).split())
    m = re.match(r"[^=]*?([A-Za-z_]\w*) ?\((.*)\)[^()]*$", head)
    if not m or head.startswith(("typedef", "using", "struct {", "#")):
        return None
    depth, count = 0, 0 if m[2].strip() in ("", "void") else 1
    for c in m[2]:
        depth += (c in "(<{[") - (c in ")>}]")
        count += c == "," and depth == 0
    return m[1], count


def _variable(statement):
    """The first name that a variable statement declares, or None."""
    code = _NOISE.sub(" ", statement)
    pointer = re.match(r"[^=(]*\(\s*\*\s*(\w+)[^=;]*?\)\s*\(", code)
    if pointer:
        return pointer[1]
    code = re.split(r"[=;{]", code, maxsplit=1)[0]
    first = re.split(r",(?![^<]*>)", code)[0]
    m = re.search(r"(\w+)\s*(?:\[[^\]]*\]\s*)*$", first) or re.search(r"\(\s*\*\s*(\w+)", first)
    return m[1] if m else None


@lru_cache(maxsize=None)
def _unit(repo):
    """Every file of the renderer in the old form, by path, and the old cnc_eyes.cpp."""
    repo = Path(repo)
    functions, variables, parts = {}, {}, []
    for p in paths(repo):
        if p == "game/cnc_eyes.cpp":
            continue
        text, last = _read(repo / p), 0
        origins = [(0, None)] + [(m.start(), m[1]) for m in _ORIGIN.finditer(text)]
        sections = [(origin, []) for _, origin in origins]
        for start, end, brace in _statements(text):
            statement = text[start:end]
            if brace >= 0:
                key = _function(text[start:brace])
                if key:
                    # The comment above it moved along.
                    above = re.search(r"((?:/\*(?:(?!\*/).)*\*/\s*?\n\s*|//[^\n]*\n\s*)*)$", text[last:start], re.S)[1]
                    above = _ORIGIN.split(above)[-1].lstrip("\n")
                    if "One part of the game view" in above:
                        above = ""
                    functions.setdefault(key, []).append((above, statement))
                    sections[bisect_left(origins, (start, "")) - 1][1].append(("f", key))
            elif not statement.startswith("static"):
                name = _variable(statement)
                if name:
                    variables.setdefault(name, []).append(("", statement))
                    sections[bisect_left(origins, (start, "")) - 1][1].append(("v", name))
            last = end
        parts += [section for section in sections if section[1]]

    # The files in the order in which the compiler meets them. A position is (piece, offset),
    # where a file is cut into pieces by its includes.
    order, seen, pieces = [], set(), []

    def visit(path):
        if path in seen or not (repo / path).is_file():
            return
        seen.add(path)
        text, last = _read(repo / path), 0
        order.append((path, text))
        for m in _INCLUDE.finditer(text):
            near = os.path.normpath(os.path.join(os.path.dirname(path), m[1]))
            if near.startswith("game/") and near.endswith(".h") and near not in seen:
                pieces.append((path, last, m.start()))
                last = m.start()
                visit(near)
        pieces.append((path, last, len(text) + 1))
    visit("game/eyes_internal.h")
    texts = dict(order)
    view = [os.path.normpath("game/" + m[1]) for m in _INCLUDE.finditer(texts["game/eyes_internal.h"])]

    # A function may be declared several times. The definition used to come after the
    # declarations, so the last of them is where to look for its old place.
    places, declared, externs = {}, [], {}
    found = {path: _statements(text) for path, text in order}
    for index, (path, first, stop) in enumerate(pieces):
        text = texts[path]
        for start, end, brace in found[path]:
            if not first <= start < stop or brace >= 0:
                continue
            statement = text[start:end]
            if statement.startswith("extern"):
                for name in re.findall(r"(g_\w+)\s*(?:\[[^\]]*\]\s*)*(?=[,;])", statement):
                    externs[name] = index, path, start, end
                name = _variable(statement[6:])
                if name in variables:
                    places["v", name] = index, path, start, end
            elif statement.startswith("static"):
                name = _function(statement[:-1])
                name = name and name[0]
                if name and "g_" not in statement and not re.search(r"\b%s\([^;{}]*\)\s*\{" % re.escape(name), text):
                    externs[name] = index, path, start, end     # its body is in another file
            elif not statement.startswith("typedef"):
                key = _function(statement[:-1])
                if key in functions:
                    places["f", key] = index, path, start, end
                    declared.append((path, start, end, key))

    edits = {}
    for (kind, name), (index, path, start, end) in places.items():
        if kind == "v":
            edits.setdefault(path, []).append((start, end, 0, [s for _, s in variables[name]], ""))
    # Not always, though: some were only declared early on and lost the second declaration.
    # Each part has its functions in the old order and names the file they came from, so one
    # that does not fit goes after the function before it, and its declaration stays.
    moved = set()
    for origin, keys in parts:
        keys = list(dict.fromkeys(keys))
        spots = [places.get(k) for k in keys]
        if origin is None:
            known = [spot[1] for spot in spots if spot]
            origin = max(known, key=known.count) if known else view[-1]
        elif origin == "cnc_eyes.cpp":
            origin = view[0]
        else:
            origin = "game/" + origin
        home = view if origin in view else [origin]
        good = _rising([spot if spot and spot[1] in home else None for spot in spots])
        before, count = None, 0
        for n, (kind, key) in enumerate(keys):
            if kind == "v":     # already in its place, it only shows where the functions go
                if n in good:
                    before, count = spots[n], 0
                continue
            if n in good:
                index, path, start, end = before = spots[n]
                moved.add((path, start))
                count = 0
                if "=" in texts[path][start:end]:   # the defaults stand in the declaration only
                    head = texts[path][start:end - 1]
                    functions[key] = [(above, re.sub(r"^.*?\)\s*(?=\{)", lambda _: head + "\n", body, count=1, flags=re.S))
                                      for above, body in functions[key]]
            elif before:
                # behind the function before it and behind the variables and prototypes it uses
                used = {externs.get(w) for _, body in functions[key] for w in re.findall(r"\w+", body)} - {None}
                used = {u for u in used if u[1] == before[1]}
                later = max([before, *used])
                before, count = later, count + 1 if later == before else 0
                index, path, start, end = before
                start = end
            elif good:
                index, path, start, end = spots[min(good)]
                end, count = start, n - len(keys)
            else:
                path = home[-1] if home[-1] in texts else view[-1]
                guard = list(re.finditer(r"^#endif", texts[path], re.M))
                start = end = guard[-1].start() if guard and texts[path].count("_H") > 1 else len(texts[path])
                count = n
            for above, body in functions[key]:
                edits.setdefault(path, []).append((start, end, count, [body], above))
    for path, start, end, key in declared:
        if (path, start) not in moved:
            edits.setdefault(path, []).append((start, end, 0, [texts[path][start:end]], ""))
    out = {}
    for path, text in order:
        done, last = [], 0
        for start, end, count, statements, above in sorted(edits.get(path, []), key=lambda e: e[:3]):
            done += [text[last:start], "\n" if start == end else "", above, "\n".join(_static(s) for s in statements), "\n" if start == end else ""]
            last = max(last, end)
        out[path] = re.sub(r"^inline (?!static)", "static ", "".join(done + [text[last:]]), flags=re.M)
        # fx_state.h brings its functions along for other programs; here they are in place.
        out[path] = re.sub(r'^#include "eyes_\w+\.cpp"\n', "", out[path], flags=re.M)
    out["game/cnc_eyes.cpp"] = "\n".join([out[n] for n in view] + [_read(repo / "game/cnc_eyes.cpp")])
    return out, functions, variables, places


def _rising(places):
    """The indexes of the longest run of places, gaps allowed, that only goes forward."""
    tails, back = [], {}
    for n, place in enumerate(places):
        if place is None:
            continue
        key = place[0], place[2]
        low = bisect_left([t[0] for t in tails], key)
        back[n] = tails[low - 1][1] if low else None
        tails[low:low + 1] = [(key, n)]
    out, n = set(), tails[-1][1] if tails else None
    while n is not None:
        out.add(n)
        n = back[n]
    return out


def _static(statement):
    # The functions that the menu calls were never static.
    if statement.startswith(("static", "extern", "inline", "template")) or re.match(r"[^({=;]*\bgame_\w+\s*\(", statement):
        return statement
    return "static " + statement


def text(repo, encoding=None, errors=None):
    return header(repo, "game/cnc_eyes.cpp", encoding, errors)


def header(repo, name, encoding=None, errors=None):
    """One file of the old source; name is relative to the repository."""
    if (Path(repo) / LIST).is_file():
        found = _unit(str(Path(repo).resolve()))[0].get(name)
        if found is not None:
            return found
    return (Path(repo) / name).read_text(encoding=encoding, errors=errors)


def tree(repo, out, *files):
    """Copy the sources in game/ to out/game in the old form and return out. Files, such as a
    C++ test that includes "../game/x.h", are copied to the same place below out."""
    repo, out = Path(repo), Path(out)
    (out / "game").mkdir(parents=True, exist_ok=True)
    for f in sorted((repo / "game").iterdir()):
        if f.suffix in (".h", ".c", ".cpp", ".inc") and not f.name.startswith("eyes_"):
            shutil.copy2(f, out / "game" / f.name)
    if (repo / LIST).is_file():
        for name, source in _unit(str(repo.resolve()))[0].items():
            if not Path(name).name.startswith("eyes_"):
                (out / name).write_text(source, encoding="utf-8", errors="surrogateescape")
    for other in ("app", "audio", "launcher", "menu", "net", "sidebar", "video"):
        # what the headers include from beside game/
        if not (out / other).exists() and (repo / other).is_dir():
            shutil.copytree(repo / other, out / other, ignore=lambda d, names: [
                n for n in names if not n.endswith((".h", ".inc")) and not (Path(d) / n).is_dir()])
    for f in files:
        f = Path(f).resolve().relative_to(repo.resolve())
        (out / f).parent.mkdir(parents=True, exist_ok=True)
        shutil.copy2(repo / f, out / f)
    return out


def holding(repo, marker, encoding=None):
    """The one renderer file, a .cpp or a header, that contains marker."""
    files = paths(repo) + sorted("game/" + p.name for p in (Path(repo) / "game").glob("*.h"))
    found = [p for p in files if marker in (Path(repo) / p).read_text(encoding=encoding, errors="surrogateescape")]
    if len(found) != 1:
        raise ValueError("%r is in %d renderer files, not in one" % (marker, len(found)))
    return Path(repo) / found[0]


def function(source, name):
    """The definition of a function in text(), from the start of its line to its last brace."""
    for m in re.finditer(r"^[A-Za-z_][^\n;{}=]*\b" + re.escape(name) + r"\([^;{}]*\)\s*\{", source, re.M):
        depth, i = 1, m.end()
        while depth:
            depth += (source[i] == "{") - (source[i] == "}")
            i += 1
        return source[m.start():i]
    raise ValueError("no definition of " + name)


def read(path):
    """header() for a path such as /somewhere/game/water_mod.h."""
    path = Path(path).resolve()
    return header(path.parent.parent, "%s/%s" % (path.parent.name, path.name))
