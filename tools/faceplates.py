#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""The faceplates in the app are the released ones of emuplus-faceplates.

cores/faceplates.tsv lists the files of the two releases it names (family, file name, Git blob ID).
cores/faceplates-own.tsv lists the files of the app that are different on purpose, each with its reason.

  tools/faceplates.py verify             every faceplate file in the app is the listed one or a named exception,
                                         and no released faceplate is missing
  tools/faceplates.py verify --upstream  also: the list is what the releases hold now, and there is no newer one
  tools/faceplates.py update             write the list anew from the newest releases (the files are copied by hand)

--upstream and update read the clone EMUPLUS_FACEPLATES_REPO, with its tags fetched. Run verify --upstream before
each release of the app: a faceplate repaired there after it was copied here is found only that way.
"""
import fnmatch
import hashlib
import os
import re
import subprocess
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
LIST, OWN = (os.path.join(ROOT, "cores", n) for n in ("faceplates.tsv", "faceplates-own.tsv"))
FAMILIES = {"28": "emu28plus", "42": "emu42plus", "48": "emu48plus", "71": "emu71plus"}
KINDS = ("adaptive", "photo")
LAYOUTS = (".face", ".kml", ".kmi")


def rows(path):
    with open(path, encoding="utf-8") as f:
        return [line.rstrip("\n").split("\t") for line in f if line.strip() and not line.startswith("#")]


def git(*args):
    repo = os.environ.get("EMUPLUS_FACEPLATES_REPO")
    if not repo:
        sys.exit("set EMUPLUS_FACEPLATES_REPO to a clone of emuplus-faceplates with its tags")
    return subprocess.run(["git", "-C", repo, *args], check=True, stdout=subprocess.PIPE).stdout.decode()


def newest():
    """The newest release tag of each kind."""
    tags = {}
    for kind in KINDS:
        found = [t for t in git("tag", "--list", kind + "-*").split() if re.fullmatch(kind + r"-\d+(\.\d+)+", t)]
        if not found:
            sys.exit("no release tag %s-... in the clone" % kind)
        tags[kind] = max(found, key=lambda t: [int(n) for n in t[len(kind) + 1:].split(".")])
    return tags


def released():
    """The list as the newest releases give it: adaptive and shared files from the one, photo files from the other."""
    out = set()
    for kind, tag in newest().items():
        out.add(("release", tag, git("rev-parse", tag + "^{commit}").strip()))
        for line in git("ls-tree", "-r", tag).splitlines():
            meta, path = line.split("\t", 1)
            part = path.split("/")
            if len(part) > 2 and part[1] in FAMILIES and part[0] in ((kind, "shared") if kind == "adaptive" else (kind,)):
                if not re.search(r"\.(py|md)$", part[-1]):
                    out.add((part[0] + "/" + part[1], part[-1], meta.split()[2]))
    return sorted(out)


def in_app():
    """{(adaptive or photo, family, file name): Git blob ID}"""
    found = {}
    for number, core in FAMILIES.items():
        assets = ("f" + number, "app", "src", "main", "assets")
        for kind, folder in (("adaptive", assets + ("calculators",)),
                             ("adaptive", assets + ("f" + number, "calculators")),
                             ("photo", ("photos", "src", "main", "assets", "f" + number, "calculators"))):
            top = os.path.join(ROOT, *folder)
            for where, _, names in os.walk(top):
                for name in names:
                    with open(os.path.join(where, name), "rb") as f:
                        data = f.read()
                    found[kind, number, name] = hashlib.sha1(b"blob %d\0" % len(data) + data).hexdigest()
    return found


def verify(upstream):
    bad = []
    listed = {}
    for where, name, blob in rows(LIST):
        if where != "release":
            listed.setdefault((where.split("/")[1], name.lower()), {}).setdefault(blob, set()).add(where.split("/")[0])
    own = {(number, name): (blob, reason) for number, name, blob, reason in rows(OWN)}
    app, used, same = in_app(), set(), 0
    for (kind, number, name), blob in sorted(app.items()):
        if blob in listed.get((number, name.lower()), ()):
            same += 1
        elif own.get((number, name), ("",))[0] == blob:
            used.add((number, name))
        elif (number, name.lower()) in listed:
            bad.append("%s: %s is not the released file" % (FAMILIES[number], name))
        elif not re.search(r"\.(rom|bin)$", name, re.I):
            bad.append("%s: %s is in no release" % (FAMILIES[number], name))
    names = {(kind, number, name.lower()) for kind, number, name in app}
    for (number, name), blobs in sorted(listed.items()):
        for kind in KINDS:
            if name.endswith(LAYOUTS) and any(kind in kinds for kinds in blobs.values()) and (kind, number, name) not in names:
                left = [k for k in own if k[0] == number and own[k][0] == "-" and fnmatch.fnmatch(name, k[1].lower())]
                used.update(left)
                if not left:
                    bad.append("%s: the released %s is missing" % (FAMILIES[number], name))
    bad += ["%s: the exception for %s fits no file any more" % (FAMILIES[n], name) for n, name in sorted(set(own) - used)]
    if upstream and sorted(tuple(r) for r in rows(LIST)) != released():
        old, new = {tuple(r) for r in rows(LIST)}, set(released())
        bad += ["the releases now have %s" % " ".join(r) for r in sorted(new - old)]
        bad += ["the releases no longer have %s" % " ".join(r) for r in sorted(old - new)]
    print("faceplates: %d files as released, %d exceptions, %d wrong%s" %
          (same, len(used), len(bad), "" if upstream else " (list not compared with the releases)"))
    for line in bad:
        print("   " + line)
    return 1 if bad else 0


def main():
    args = sys.argv[1:]
    if args == ["update"]:
        with open(LIST, "w", encoding="utf-8") as f:
            f.write("# The faceplate files of the releases of emuplus-faceplates, written by tools/faceplates.py update.\n")
            f.writelines("\t".join(r) + "\n" for r in released())
        return 0
    if args in (["verify"], ["verify", "--upstream"]):
        return verify(len(args) == 2)
    sys.exit(__doc__)


if __name__ == "__main__":
    sys.exit(main())
