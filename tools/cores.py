#!/usr/bin/env python3
"""The four Windows cores (Emu28+, Emu42+, Emu48+, Emu71+) as this repository takes them.

third_party/emu*plus/core is the pinned upstream commit, file by file, plus the
changes kept as patch files, without the references to
private lists in comments (tools/plain_comments.py). This script keeps the three in step:

  tools/cores.py verify            offline: lists, patches and trees agree (static check)
  tools/cores.py verify --upstream also rebuild every tree from the pinned commits and compare
  tools/cores.py status [--to REF] what is new upstream since the pins, and how our changes would merge
  tools/cores.py update [--to REF] [--core emu42plus ...] [--write]
                                   move the pins (default REF: main) and merge our changes in;
                                   without --write nothing is changed
  tools/cores.py pins              "<core> <commit>" lines, for tools/vendor-sources.sh

Where the repositories are (one setting): cores/cores.ini, "base". A core can be
read from a local clone instead: EMU42PLUS_REPO=/path/to/emu42plus (same for the
others), or the base can be overridden for one run with EMUPLUS_CORES_BASE.
Fetched repositories are cached in $EMUPLUS_CORES_CACHE (default .cache/cores).

cores/<core>/files.txt     vendored path <TAB> path in the upstream repository, one line per file
cores/<core>/patches/*.patch  our changes: one `git diff` per file, against the pinned commit

An update merges each patched file with `git merge-file` (the pinned commit is the
base, the patched file ours, the new upstream file theirs). A conflict stops the
update before anything is written and names the files. GPL-2.0-or-later.
"""
import argparse, configparser, hashlib, os, shutil, subprocess, sys, tempfile

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from plain_comments import plain

ROOT = os.environ.get("EMUPLUS_ROOT") or os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
CONF = os.path.join(ROOT, "cores", "cores.ini")
MANIFEST = os.path.join(ROOT, "cores", "VENDOR-MANIFEST.txt")
CORES = ("emu28plus", "emu42plus", "emu48plus", "emu71plus")


def die(message):
    print("cores: " + message, file=sys.stderr)
    sys.exit(1)


def load_conf():
    cp = configparser.ConfigParser(interpolation=None)
    if not cp.read(CONF):
        die("missing " + CONF)
    return cp


def pin_of(cp, core):
    return cp[core]["commit"]


_CP = None


def vendored_dir(core):
    """Where the core is vendored in this repository (cores.ini: dir)."""
    global _CP
    if _CP is None:
        _CP = load_conf()
    return os.path.join(ROOT, _CP[core]["dir"])


def ignored(core, rel):
    """Files that sit in the vendored folder but are not the core's (cores.ini: ignore, comma separated globs)."""
    import fnmatch
    global _CP
    if _CP is None:
        _CP = load_conf()
    pats = [x.strip() for x in _CP[core].get("ignore", "").split(",") if x.strip()]
    return any(fnmatch.fnmatch(rel, p) or fnmatch.fnmatch(os.path.basename(rel), p) for p in pats)


def core_dir(core):
    return os.path.join(ROOT, "cores", core)


def git(repo, *args, check=True):
    p = subprocess.run(["git", "-C", repo, *args], capture_output=True)
    if check and p.returncode:
        die("git %s failed in %s: %s" % (" ".join(args), repo, p.stderr.decode(errors="replace").strip()))
    return p


# ---- where the upstream repository is -------------------------------------

def upstream(cp, core, fetch=True):
    """Path of a repository that has the core's history (a local clone, or the cached one)."""
    local = os.environ.get(core.upper() + "_REPO")
    if local:
        return local
    base = os.environ.get("EMUPLUS_CORES_BASE", cp["cores"]["base"]).rstrip("/")
    cache = os.environ.get("EMUPLUS_CORES_CACHE", os.path.join(ROOT, ".cache", "cores"))
    repo = os.path.join(cache, core + ".git")
    url = "%s/%s.git" % (base, core)
    if not os.path.isdir(repo):
        if not fetch:
            die("no cached copy of %s (run tools/cores.py status to fetch it)" % core)
        os.makedirs(cache, exist_ok=True)
        subprocess.run(["git", "clone", "--quiet", "--bare", url, repo], check=True)
    elif fetch:
        subprocess.run(["git", "-C", repo, "fetch", "--quiet", url, "+refs/heads/*:refs/heads/*"], check=True)
    return repo


def resolve(repo, ref):
    p = git(repo, "rev-parse", "--verify", "--quiet", ref + "^{commit}", check=False)
    if p.returncode:
        die("%s has no commit %s" % (repo, ref))
    return p.stdout.decode().strip()


def show(repo, commit, path):
    """An upstream file as this repository takes it: with plain comments (tools/plain_comments.py)."""
    p = git(repo, "show", "%s:%s" % (commit, path), check=False)
    return plain(path, p.stdout) if p.returncode == 0 else None


# ---- the lists and patches ------------------------------------------------

def read_files(core):
    out = []
    with open(os.path.join(core_dir(core), "files.txt"), encoding="utf-8") as f:
        for line in f:
            line = line.rstrip("\n")
            if line and not line.startswith("#"):
                v, u = line.split("\t")
                out.append((v, u))
    return out


def write_files(core, pairs):
    with open(os.path.join(core_dir(core), "files.txt"), "w", encoding="utf-8", newline="\n") as f:
        f.write("# vendored path (under third_party/%s)\\tpath in the upstream repository\n" % core)
        for v, u in sorted(pairs):
            f.write("%s\t%s\n" % (v, u))


def patch_name(vpath):
    return vpath.replace("/", "__") + ".patch"


def read_patches(core):
    d = os.path.join(core_dir(core), "patches")
    out = {}
    if os.path.isdir(d):
        for n in sorted(os.listdir(d)):
            if n.endswith(".patch"):
                out[n[:-6].replace("__", "/")] = os.path.join(d, n)
    return out


def make_patch(vpath, base, ours):
    """git diff of base -> ours for one file, as bytes ('' when they are equal)."""
    with tempfile.TemporaryDirectory() as t:
        os.makedirs(os.path.join(t, "a", os.path.dirname(vpath)))
        os.makedirs(os.path.join(t, "b", os.path.dirname(vpath)))
        open(os.path.join(t, "a", vpath), "wb").write(base)
        open(os.path.join(t, "b", vpath), "wb").write(ours)
        p = subprocess.run(["git", "diff", "--no-index", "--binary", "--no-color", "a/" + vpath, "b/" + vpath],
                           cwd=t, capture_output=True)
        # git names the files oddly with --no-index; write the usual a/ and b/ names
        out = []
        for line in p.stdout.split(b"\n"):
            if line.startswith(b"diff --git "):
                line = b"diff --git a/" + vpath.encode() + b" b/" + vpath.encode()
            elif line.startswith(b"--- ") and not out[-1:] == [b"@@"] and b"@@" not in b"".join(out[-1:]):
                line = b"--- a/" + vpath.encode()
            elif line.startswith(b"+++ ") and out and out[-1].startswith(b"--- a/"):
                line = b"+++ b/" + vpath.encode()
            out.append(line)
        return b"\n".join(out)


def apply_patch(patch_file, target_root):
    p = subprocess.run(["git", "apply", "--unsafe-paths", "--whitespace=nowarn", "-p1", "--directory=" + target_root,
                        patch_file], capture_output=True)
    if p.returncode:
        die("the patch %s does not apply: %s" % (patch_file, p.stderr.decode(errors="replace").strip()))


def materialize(cp, core, repo, commit, dest):
    """The vendored tree of `core` at `commit` with our patches applied, written to dest."""
    pairs = read_files(core)
    for v, u in pairs:
        data = show(repo, commit, u)
        if data is None:
            die("%s: %s is not in commit %s" % (core, u, commit[:12]))
        path = os.path.join(dest, v)
        os.makedirs(os.path.dirname(path), exist_ok=True)
        open(path, "wb").write(data)
    for v, pf in read_patches(core).items():
        apply_patch(pf, dest)


def tree_files(root, core=None):
    out = []
    for dp, _, fs in os.walk(root):
        for f in fs:
            rel = os.path.relpath(os.path.join(dp, f), root).replace(os.sep, "/")
            if core is None or not ignored(core, rel):
                out.append(rel)
    return sorted(out)


def tree_digest(root, core=None):
    """The digest tools/vendor-sources.sh records: sha256 of the sorted per-file sha256sum lines."""
    lines = []
    for rel in sorted(tree_files(root, core), key=lambda s: s.encode()):
        lines.append("%s  ./%s\n" % (hashlib.sha256(open(os.path.join(root, rel), "rb").read()).hexdigest(), rel))
    return hashlib.sha256("".join(lines).encode()).hexdigest()


# ---- commands -------------------------------------------------------------

def cmd_pins(cp, args):
    for core in CORES:
        print(core, pin_of(cp, core))


def cmd_verify(cp, args):
    bad = 0
    for core in CORES:
        vd = vendored_dir(core)
        listed = {v for v, _ in read_files(core)}
        have = set(tree_files(vd, core))
        for v in sorted(listed - have):
            print("%s: listed but missing: %s" % (core, v)); bad += 1
        for v in sorted(have - listed):
            print("%s: in the tree but not in files.txt: %s" % (core, v)); bad += 1
        for v in read_patches(core):
            if v not in have:
                print("%s: a patch for a file that is not in the tree: %s" % (core, v)); bad += 1
        if args.upstream:
            repo = upstream(cp, core, fetch=not args.offline)
            with tempfile.TemporaryDirectory() as t:
                materialize(cp, core, repo, pin_of(cp, core), t)
                if tree_digest(t) != tree_digest(vd, core):
                    for v in sorted(have & set(tree_files(t, core))):
                        if open(os.path.join(t, v), "rb").read() != open(os.path.join(vd, v), "rb").read():
                            print("%s: differs from pin + patches: %s" % (core, v))
                    bad += 1
                else:
                    print("%s: tree equals commit %s plus %d patches" % (core, pin_of(cp, core)[:9], len(read_patches(core))))
        else:
            print("%s: %d files, %d patches, lists agree with the tree" % (core, len(listed), len(read_patches(core))))
    sys.exit(1 if bad else 0)


def take_upstream(cp, core):
    return {x.strip() for x in cp[core].get("take_upstream", "").split(",") if x.strip()}


def conflict_dir(core):
    return os.path.join(os.environ.get("EMUPLUS_CORES_CACHE", os.path.join(ROOT, ".cache", "cores")), "conflicts", core)


def merge_core(cp, core, repo, new):
    """Plan the move of `core` to commit `new`. Returns (files {vpath: bytes}, report dict)."""
    old = pin_of(cp, core)
    pairs = read_files(core)
    patches = read_patches(core)
    vd = vendored_dir(core)
    out, rep = {}, dict(same=0, took=0, resolved=[], clean=[], redundant=[], conflict=[], gone=[], renamed=[])
    for v, u in pairs:
        theirs = show(repo, new, u)
        base = show(repo, old, u)
        ours = open(os.path.join(vd, v), "rb").read()
        if theirs is None:
            rep["gone"].append((v, u)); out[v] = ours; continue
        if v not in patches:
            if theirs == base: rep["same"] += 1
            else: rep["took"] += 1
            out[v] = theirs; continue
        if v in take_upstream(cp, core):
            out[v] = theirs; rep["took"] += 1; continue
        if theirs == base:
            out[v] = ours; rep["same"] += 1; continue
        if theirs == ours:
            out[v] = theirs; rep["redundant"].append(v); continue
        with tempfile.TemporaryDirectory() as t:
            for n, b in (("ours", ours), ("base", base), ("theirs", theirs)):
                open(os.path.join(t, n), "wb").write(b)
            p = subprocess.run(["git", "merge-file", "-p", "--diff3", os.path.join(t, "ours"), os.path.join(t, "base"),
                                os.path.join(t, "theirs")], capture_output=True)
        if p.returncode == 0:
            out[v] = p.stdout; rep["clean"].append(v)
            continue
        # a person resolves a conflict once, in the file kept here, and runs the update again
        keep = os.path.join(conflict_dir(core), v)
        if os.path.exists(keep) and b"<<<<<<<" not in open(keep, "rb").read():
            out[v] = open(keep, "rb").read(); rep["resolved"].append(v)
            continue
        os.makedirs(os.path.dirname(keep), exist_ok=True)
        open(keep, "wb").write(p.stdout)
        out[v] = p.stdout; rep["conflict"].append((v, p.returncode))
    # files the new upstream added next to the listed ones
    listed_up = {u for _, u in pairs}
    dirs = {os.path.dirname(u) for u in listed_up}
    ls = git(repo, "ls-tree", "-r", "--name-only", new).stdout.decode().split("\n")
    was = set(git(repo, "ls-tree", "-r", "--name-only", old).stdout.decode().split("\n"))
    rep["new_files"] = sorted(p for p in ls if p and p not in was and os.path.dirname(p) in dirs
                              and p.lower().endswith((".c", ".h", ".cpp")))
    return out, rep


def describe(core, old, new, rep, repo):
    n = git(repo, "rev-list", "--count", "%s..%s" % (old, new)).stdout.decode().strip()
    print("%s: %s -> %s (%s commits)" % (core, old[:9], new[:9], n))
    print("   files taken as they are: %d (unchanged: %d)" % (rep["took"], rep["same"]))
    print("   patched here, merged cleanly: %d  %s" % (len(rep["clean"]), " ".join(rep["clean"])))
    if rep["redundant"]:
        print("   our change is now in upstream, patch can go: %s" % " ".join(rep["redundant"]))
    if rep["resolved"]:
        print("   conflicts resolved by hand earlier: %s" % " ".join(rep["resolved"]))
    for v, k in rep["conflict"]:
        print("   CONFLICT in %s (%d hunks): edit %s and run the update again" % (v, k, os.path.join(conflict_dir(core), v)))
    for v, u in rep["gone"]:
        print("   GONE upstream: %s (%s)" % (v, u))
    if rep["new_files"]:
        print("   source files new upstream, next to the listed ones (not taken; add to files.txt and the Makefile if they are needed):")
        for p in rep["new_files"]:
            print("      " + p)


def write_core(cp, core, repo, new, files):
    old = pin_of(cp, core)
    vd = vendored_dir(core)
    for v, data in files.items():
        path = os.path.join(vd, v)
        os.makedirs(os.path.dirname(path), exist_ok=True)
        open(path, "wb").write(data)
    pdir = os.path.join(core_dir(core), "patches")
    shutil.rmtree(pdir, ignore_errors=True)
    os.makedirs(pdir)
    n = 0
    for v, u in read_files(core):
        base = show(repo, new, u)
        if base is not None and base != files[v]:
            open(os.path.join(pdir, patch_name(v)), "wb").write(make_patch(v, base, files[v]))
            n += 1
    cp[core]["commit"] = new
    return n


def save_conf(cp):
    with open(CONF, "w", encoding="utf-8", newline="\n") as f:
        f.write(CONF_HEADER)
        cp.write(f)


CONF_HEADER = ("# Where this repository takes the four Windows cores from, and which commit of each. See tools/cores.py.\n"
               "# `base` is the one place that names the account; the repositories are <base>/<core>.git.\n")


def rewrite_manifest(cp):
    if not os.path.exists(MANIFEST):
        return
    """Re-record the digests of the four trees in third_party/VENDOR-MANIFEST.txt."""
    lines = open(MANIFEST, encoding="utf-8").read().split("\n")
    out = []
    for line in lines:
        parts = line.split(" ")
        if len(parts) > 2 and parts[0] == "plus" and parts[1] in CORES:
            core = parts[1]
            line = "plus %s %s # imported from %s with our changes (cores/README.md)" % (
                core, tree_digest(vendored_dir(core), core), pin_of(cp, core))
        out.append(line)
    open(MANIFEST, "w", encoding="utf-8", newline="\n").write("\n".join(out))


def cmd_update(cp, args, status=False):
    cores = args.core or list(CORES)
    plan = {}
    bad = 0
    for core in cores:
        repo = upstream(cp, core)
        new = resolve(repo, args.to or "main")
        files, rep = merge_core(cp, core, repo, new)
        describe(core, pin_of(cp, core), new, rep, repo)
        plan[core] = (repo, new, files, rep)
        bad += len(rep["conflict"]) + len(rep["gone"])
    if status:
        sys.exit(1 if bad else 0)
    if bad:
        print("\nNothing was written: resolve the conflicts above first (move the pin with --to to a nearer commit, or fix upstream).")
        sys.exit(1)
    if not args.write:
        print("\nDry run: nothing written. Add --write to apply.")
        return
    for core, (repo, new, files, rep) in plan.items():
        n = write_core(cp, core, repo, new, files)
        print("%s: written, %d patch files" % (core, n))
    save_conf(cp)
    rewrite_manifest(cp)
    print("\nNow: tools/components.py (the versions the About screen lists), then tools/check.sh --quick.")


def cmd_adopt(cp, args):
    """One time: write files.txt and the patches from the trees that are vendored now and their pinned commits."""
    for core in CORES:
        repo = upstream(cp, core, fetch=False)
        pin = pin_of(cp, core)
        up = {p.lower(): p for p in git(repo, "ls-tree", "-r", "--name-only", pin).stdout.decode().split("\n") if p}
        vd = vendored_dir(core)
        pairs = []
        for v in tree_files(vd, core):
            u = up.get((v[5:] if v.startswith("core/") else v).lower()) or up.get(v.lower())
            if u is None:
                die("%s: %s has no counterpart in %s" % (core, v, pin[:9]))
            pairs.append((v, u))
        os.makedirs(core_dir(core), exist_ok=True)
        write_files(core, pairs)
        pdir = os.path.join(core_dir(core), "patches")
        shutil.rmtree(pdir, ignore_errors=True)
        os.makedirs(pdir)
        n = 0
        for v, u in pairs:
            base, ours = show(repo, pin, u), open(os.path.join(vd, v), "rb").read()
            if base != ours:
                open(os.path.join(pdir, patch_name(v)), "wb").write(make_patch(v, base, ours)); n += 1
        print("%s: %d files, %d patches" % (core, len(pairs), n))


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    sub = ap.add_subparsers(dest="cmd", required=True)
    sub.add_parser("pins")
    sub.add_parser("adopt")
    v = sub.add_parser("verify")
    v.add_argument("--upstream", action="store_true")
    v.add_argument("--offline", action="store_true", help="with --upstream: use the cached repositories without fetching")
    for name in ("status", "update"):
        s = sub.add_parser(name)
        s.add_argument("--to", help="commit or branch to move to (default: the upstream main branch)")
        s.add_argument("--core", action="append", choices=CORES)
        if name == "update":
            s.add_argument("--write", action="store_true")
    args = ap.parse_args()
    cp = load_conf()
    if args.cmd == "pins": cmd_pins(cp, args)
    elif args.cmd == "adopt": cmd_adopt(cp, args)
    elif args.cmd == "verify": cmd_verify(cp, args)
    elif args.cmd == "status": cmd_update(cp, args, status=True)
    else: cmd_update(cp, args)


if __name__ == "__main__":
    main()
