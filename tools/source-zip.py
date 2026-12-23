#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Write emuplus-VERSION-source.zip, the whole source of one commit, to offer beside the packages of a release.

  tools/source-zip.py DIR [--commit HEAD] [--terms FILE]

The files are those of the commit, nothing from the working folder, so the same commit gives the same ZIP. Each file
carries the time (UTC) of the commit that last changed it, which needs the whole history of the repository;
file-times.txt, the only file added, lists these times for the build (gradle/file-times.gradle). The app
builds from the unpacked ZIP alone (README.md, Build); Git is not needed. The script stops when a file holds a path
of somebody's own computer, a key, a comment that names a private list or, with --terms, one of the words in FILE (one per line, # starts a comment).
"""
import argparse, hashlib, os, re, struct, subprocess, sys, time, zipfile

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from plain_comments import plain

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
OWN_PATHS = re.compile(rb"/home/[a-z][\w.-]*/|/Users/[A-Za-z][\w.-]*/|[A-Za-z]:[\\\\/]+Users[\\\\/]+\w|/mnt/[a-z]/")
KEYS = re.compile(rb"-----BEGIN [A-Z ]*PRIVATE KEY-----")
LIST = "file-times.txt"
KEY_FILES = (".jks", ".keystore", ".p12", ".pfx", ".pem")


def last_changes(git, commit, files):
    """The time of the last change of each file, in seconds since 1970."""
    if git("rev-parse", "--is-shallow-repository").strip() != b"false":
        sys.exit("this clone holds only a part of the history (git fetch --unshallow): no ZIP written")
    times, when = {}, 0
    # newest first; -c also names what a merge itself changed
    log = git("log", "--topo-order", "-c", "--no-renames", "--format=%x01%ct", "--name-only", "-z", commit)
    for part in log.decode().replace("\n", "\0").split("\0"):
        if part.startswith("\1"):
            when = int(part[1:])
        elif part in files:
            times.setdefault(part, when)
    missing = sorted(files - set(times))
    if missing:
        sys.exit("no commit in the history changed %s: no ZIP written" % ", ".join(missing[:5]))
    return times


def set_times(path, prefix, times):
    """Writes the ZIP again with those times: the DOS time in UTC, and the exact one unpackers prefer."""
    with zipfile.ZipFile(path) as old:
        entries = [(i, old.read(i)) for i in old.infolist() if not i.is_dir()]
        comment = old.comment
    names = zipfile.ZipInfo(prefix + LIST)
    names.compress_type = zipfile.ZIP_DEFLATED
    entries.append((names, "".join("%d\t%s\n" % (times[n], n) for n in sorted(times)).encode()))
    times = dict(times, **{LIST: max(times.values())})
    with zipfile.ZipFile(path, "w") as new:
        new.comment = comment
        for i, data in entries:
            when = times[i.filename[len(prefix):]]
            n = zipfile.ZipInfo(i.filename, time.gmtime(when)[:6])
            n.create_system, n.external_attr, n.compress_type = 3, i.external_attr or 0o100644 << 16, i.compress_type
            n.extra = struct.pack("<HHBi", 0x5455, 5, 1, when)
            new.writestr(n, data, compresslevel=9)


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
    listed = set(git("ls-tree", "-r", "--name-only", "-z", commit).decode().split("\0")) - {""}
    try:
        times = last_changes(git, commit, listed)
        set_times(out, name + "/", times)
    except BaseException:
        os.remove(out)
        raise

    terms = []
    if a.terms:
        for line in open(a.terms, encoding="utf-8"):
            if line.strip() and not line.startswith("#"):
                terms.append(line.strip().lower().encode())
    bad = 0
    with zipfile.ZipFile(out) as z:
        packed = {n[len(name) + 1:] for n in z.namelist() if not n.endswith("/")}
        if packed != listed | {LIST}:
            print("not the files of the commit:", sorted(packed ^ listed ^ {LIST})[:10]); bad += 1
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
    print("%d files of commit %s and file-times.txt, %.1f MB" % (len(listed), commit, os.path.getsize(out) / 1e6))
    day = lambda t: time.strftime("%Y-%m-%d %H:%M:%S", time.gmtime(t))
    print("last changed from %s to %s UTC, %d different times" % (day(min(times.values())), day(max(times.values())), len(set(times.values()))))


if __name__ == "__main__":
    main()
