#!/usr/bin/env python3
"""The faceplates and key maps come from the same commits as the cores (cores/cores.ini).

Every file of a family's faceplate folder, in the app and in the Photo Faceplates package, whose
name is a file under skins/ of that core is that file. A faceplate that includes a file the
folder does not have gets it too.

  tools/skins.py verify   the folders hold exactly the files of the pinned commits
  tools/skins.py update   copy them

The repositories are found as tools/cores.py finds them (EMU48PLUS_REPO and so on).
"""
import os
import re
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import cores  # noqa: E402

FAMILY = {"emu28plus": "f28", "emu42plus": "f42", "emu48plus": "f48", "emu71plus": "f71"}
REF = re.compile(rb'^\s*(?:Include|Bitmap|Icon|Face|AlternateFace|Font\s+\w+|font\s+\w+)\s+"([^"]+)"', re.I | re.M)


def folders(family):
    return [os.path.join(cores.ROOT, family, "app", "src", "main", "assets", "calculators"),
            os.path.join(cores.ROOT, "photos", "src", "main", "assets", family, "calculators")]


def sources(repo, commit):
    """{lower-case file name: path under skins/}; one name must mean one content."""
    found = {}
    for line in cores.git(repo, "ls-tree", "-r", commit, "--", "skins").stdout.decode().splitlines():
        meta, path = line.split("\t", 1)
        name = path.rsplit("/", 1)[1].lower()
        blob = meta.split()[2]
        if name in found and found[name][1] != blob:
            blob = None             # two different files of one name: an error if one is wanted
        found[name] = (path, blob)
    return found


def plan(cp, core):
    """[(destination, bytes)] for every file that comes from the core's skins."""
    repo = cores.upstream(cp, core)
    commit = cores.pin_of(cp, core)
    index = sources(repo, commit)
    out = []
    for folder in folders(FAMILY[core]):
        if not os.path.isdir(folder):
            continue
        todo = sorted(os.listdir(folder))
        seen = {n.lower() for n in todo}
        while todo:
            name = todo.pop(0)
            if name.lower() not in index:
                continue
            path, blob = index[name.lower()]
            if blob is None:
                cores.die("%s: two different files under skins/ are named %s" % (repo, name))
            data = cores.show(repo, commit, path)
            out.append((os.path.join(folder, name), data))
            if name.lower().endswith((".kml", ".kmi", ".face")):
                for ref in REF.findall(data):
                    wanted = ref.decode("latin-1")
                    if wanted.lower() not in seen and wanted.lower() in index:
                        seen.add(wanted.lower())
                        todo.append(wanted)
    return out


def main():
    mode = sys.argv[1] if len(sys.argv) == 2 else ""
    if mode not in ("verify", "update"):
        sys.exit("usage: tools/skins.py verify | update")
    cp = cores.load_conf()
    bad = 0
    for core in cores.CORES:
        files = plan(cp, core)
        changed = []
        for path, data in files:
            old = open(path, "rb").read() if os.path.exists(path) else None
            if old != data:
                changed.append(os.path.relpath(path, cores.ROOT))
                if mode == "update":
                    with open(path, "wb") as f:
                        f.write(data)
        print("%s: %d faceplate files from the core, %d %s" %
              (core, len(files), len(changed), "updated" if mode == "update" else "differ"))
        if mode == "verify":
            for name in changed:
                print("   " + name)
            bad += len(changed)
    sys.exit(1 if bad else 0)


if __name__ == "__main__":
    main()
