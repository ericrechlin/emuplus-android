#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Write emuplus-VERSION-source.zip, the whole source of one commit, to offer beside the packages of a release.

  tools/source-zip.py DIR [--commit HEAD] [--terms FILE]

The files are those of the commit, nothing from the working folder, so the same commit gives the same ZIP. The app
builds from the unpacked ZIP alone (README.md, Build); Git is not needed. The script stops when a file holds a path
of somebody's own computer, a key, a comment that names a private list or, with --terms, one of the words in FILE (one per line, # starts a comment).
"""
import argparse, hashlib, os, re, subprocess, sys, zipfile

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from plain_comments import plain

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
OWN_PATHS = re.compile(rb"/home/[a-z][\w.-]*/|/Users/[A-Za-z][\w.-]*/|[A-Za-z]:[\\\\/]+Users[\\\\/]+\w|/mnt/[a-z]/")
KEYS = re.compile(rb"-----BEGIN [A-Z ]*PRIVATE KEY-----")
KEY_FILES = (".jks", ".keystore", ".p12", ".pfx", ".pem")


def main():
    p = argparse.ArgumentParser(description="Write the source ZIP of a release.")
    p.add_argument("dir")
    p.add_argument("--commit", default="HEAD")
    p.add_argument("--terms")
    a = p.parse_args()

    def git(*args):
        return subprocess.run(["git", "-C", ROOT] + list(args), check=True, capture_output=True,
                              env=dict(os.environ, TZ="UTC")).stdout

    commit = git("rev-parse", "--verify", a.commit + "^{commit}").decode().strip()
    name = "emuplus-%s-source" % git("show", commit + ":VERSION").decode().strip()
    os.makedirs(a.dir, exist_ok=True)
    out = os.path.join(a.dir, name + ".zip")
    git("archive", "--format=zip", "-9", "--prefix=" + name + "/", "-o", os.path.abspath(out), commit)

    terms = []
    if a.terms:
        for line in open(a.terms, encoding="utf-8"):
            if line.strip() and not line.startswith("#"):
                terms.append(line.strip().lower().encode())
    listed = set(git("ls-tree", "-r", "--name-only", "-z", commit).decode().split("\0")) - {""}
    bad = 0
    with zipfile.ZipFile(out) as z:
        packed = {n[len(name) + 1:] for n in z.namelist() if not n.endswith("/")}
        if packed != listed:
            print("not the files of the commit:", sorted(packed ^ listed)[:10]); bad += 1
        for n in sorted(packed):
            data = z.read(name + "/" + n)
            found = OWN_PATHS.search(data) or KEYS.search(data)
            if found or n.lower().endswith(KEY_FILES):
                print("%s: %s" % (n, found.group().decode(errors="replace") if found else "a key file")); bad += 1
            if plain(n, data) != data:
                print("%s: a comment names an issue or item of a private list (tools/plain_comments.py)" % n); bad += 1
            low = (n.encode() + b"\n" + data).lower()
            for i, t in enumerate(terms, 1):
                if t in low:
                    print("%s: word %d of the list" % (n, i)); bad += 1
    if bad:
        os.remove(out)
        sys.exit("no ZIP written")
    print("%s  %s" % (hashlib.sha256(open(out, "rb").read()).hexdigest(), out))
    print("%d files of commit %s, %.1f MB" % (len(packed), commit, os.path.getsize(out) / 1e6))


if __name__ == "__main__":
    main()
