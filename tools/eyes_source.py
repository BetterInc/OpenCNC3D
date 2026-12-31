"""The renderer's source as text, for the tests and tools that look something up in it.

The renderer was one file, game/cnc_eyes.cpp, where nearly everything was static. It is now
the files on game/eyes_sources.txt, and what they share lost its static. A test that takes a
function out of the source to try it alone should not need to know either of those things:

    text(repo)     all files in one string, with static back in front of what is defined at
                   the start of a line, except the game_ functions that the menu calls
    paths(repo)    the files as they are, for a checksum
    holding(...)   the one file to change

The shared headers (eyes_decl_*.h) come last in text(), so that a search meets a function
before its declaration. A tree without the list is an older one, where game/cnc_eyes.cpp is
returned untouched.
"""
from pathlib import Path
import re

LIST = "game/eyes_sources.txt"
_DEFINITION = re.compile(
    r"^(?!static\b|extern\b|typedef\b|using\b|namespace\b|template\b|struct\s+\w+\s*[{;]|class\b|enum\b|union\b"
    r"|return\b|else\b|case\b|default\b|public\b|private\b|goto\b|inline\s+static\b)"
    r"(?=[A-Za-z_][\w:<>,*& ]*?[\s*&](?!game_)\w+\s*(?:\(|\[|=|;))", re.M)


def paths(repo):
    """The renderer's files, relative to the repository."""
    listing = Path(repo) / LIST
    if not listing.is_file():
        return ["game/cnc_eyes.cpp"]
    lines = (line.split("#")[0].strip() for line in listing.read_text().splitlines())
    return [line for line in lines if line]


def text(repo, encoding=None, errors=None):
    repo = Path(repo)
    if not (repo / LIST).is_file():
        return (repo / "game/cnc_eyes.cpp").read_text(encoding=encoding, errors=errors)
    files = [repo / p for p in paths(repo)]
    parts = [_DEFINITION.sub("static ", f.read_text(encoding=encoding, errors=errors)) for f in files]
    parts += [f.read_text(encoding=encoding, errors=errors) for f in sorted((repo / "game").glob("eyes_decl_*.h"))]
    return "\n".join(parts)


def holding(repo, marker, encoding=None):
    """The one renderer file that contains marker."""
    found = [p for p in paths(repo) if marker in (Path(repo) / p).read_text(encoding=encoding)]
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
