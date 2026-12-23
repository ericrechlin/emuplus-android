#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Comments without references that lead nowhere for a reader: numbers of issues and items of private lists.

  tools/plain_comments.py [--write]    list (or rewrite) the lines of this repository that still have one

tools/cores.py runs the files it takes from the Windows repositories through plain(), and tools/source-zip.py stops
when a file still has such a reference. Only words inside a line change, never the number of lines.
"""
import os, re, subprocess, sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
REF = (r"(?:(?:(?:#\d\d|[Ii]ssue[ -]\d+|0\.\d\d|Android),? )?items? \d+(?:\.\d+)?(?:, \d+)*|[a-z]+-[a-z]+, after pm \d+"
       r"|(?:0\.\d+ )?pm \d+|#\d\d round \d|[Ii]ssue[ -]\d+|#(?:16|20|27|48|5\d|60)(?![\d-]))")
# lines whose sentence needs other words
SENTENCES = [(re.compile(a), b) for a, b in (
    (r"is pm \d+'s, for SVG paths", "is for SVG paths"),
    (r"Since issue \d+ a script can name", "A script can also name"),
    (r"^Issue \d+ came in two phases", "Faces came in two phases"),
    (r"repaint code of issue \d+ find", "repaint code of the scaled window find"),
    (r"\| before issue \d+ \|", "| before faces |"),
    (r"with Lanczos as issue \d+ does", "with Lanczos as the scaled window does"),
    (r"the window of issue \d+ on the host", "the scaled window on the host"),
    (r"\(medium: 0\.\d+ item \d+,", "(medium:"),
    (r"^(\s*\*) \(item \d+\)\. \*/", r"\1/"),
    (r"^(\s*\*) item \d+\): pressing", r"\1 right of the printer): pressing"),
    (r"exactly square \(0\.\d+ pm \d+:", "exactly square (for"),
    (r"^// \(issue \d+\)\. The glyphs", "// itself. The glyphs"),
)]
RULES = [(re.compile(a), b) for a, b in (
    (r"^(\s*(?:/\*|\*|//)\s*?)\s?\(" + REF + r"\)(?=\r?$)", r"\1"),
    (r" \(" + REF + r"\)", ""),
    (r"\(" + REF + r"[:,;] ?", "("),
    (r"[;,] " + REF + r"(?=[):])", ""),
)]
START = re.compile(r"((?:^\s*(?:/\*|\*|//)|/\*)\s*)" + REF + r"[:,]? (\w+|\")")
HAS = re.compile(REF)
SKIP = re.compile(r"\.(kml|kmi|htm|html|svg|face|patch|tsv|txt)$|CHANGELOG|gradlew|^docs/|usbserial/|plain_comments", re.I)
SKIP_NOT = re.compile(r"CMakeLists\.txt$")


def line(s):
    if not HAS.search(s):
        return s
    for a, b in SENTENCES:
        s = a.sub(b, s)
    for a, b in RULES:
        s = a.sub(b, s)

    def begin(m):  # the sentence now starts here; a name of the code keeps its spelling
        w = m[2]
        return m[1] + (w if "_" in w or m.start() else w[0].upper() + w[1:])
    return START.sub(begin, s)


def plain(path, data):
    """The bytes of the file `path` with plain comments; other files come back as they are."""
    if (SKIP.search(path) and not SKIP_NOT.search(path)) or b"\0" in data[:8000]:
        return data
    return "\n".join(line(s) for s in data.decode("latin1").split("\n")).encode("latin1")


def main():
    names = subprocess.run(["git", "-C", ROOT, "ls-files", "-z"], check=True, capture_output=True).stdout.decode()
    bad = 0
    for n in names.split("\0"):
        f = os.path.join(ROOT, n)
        if not n or os.path.islink(f) or not os.path.isfile(f):
            continue
        old = open(f, "rb").read()
        new = plain(n, old)
        if new == old:
            continue
        for i, (a, b) in enumerate(zip(old.split(b"\n"), new.split(b"\n")), 1):
            if a != b:
                print("%s:%d\n  - %s\n  + %s" % (n, i, a.decode("latin1").strip(), b.decode("latin1").strip())); bad += 1
        if "--write" in sys.argv:
            open(f, "wb").write(new)
    sys.exit(1 if bad and "--write" not in sys.argv else 0)


if __name__ == "__main__":
    main()
