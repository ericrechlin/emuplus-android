"""Check the source KML tree of the Emu28+ skins, optionally comparing it with the packaged APK."""
import hashlib
import re
import sys
from pathlib import Path
from zipfile import ZipFile

ROOT = Path(__file__).resolve().parents[1]
PREFIX = "assets/calculators/"
LOCAL = "assets/f28/calculators/"
REFERENCE = re.compile(
    rb'^\s*(?:Include|Bitmap|Rom|Face|AlternateFace|Icon|Patch|font\s+\w+)\s+"([^"]+)"', re.I | re.M)


def assets(module, apk):
    base = ROOT / module / "src/main"
    files = {f.name: f.read_bytes() for prefix in (PREFIX, LOCAL)
             for f in (base / prefix).iterdir() if f.is_file()}
    # The two calculators test different Shift annunciators in identically named scripts.
    other = ROOT.parent / "f42/app/src/main" / PREFIX
    maps = {name: (other / name).read_bytes() for name in ("kb28-gr.kmi", "kb28-uk.kmi", "kb28-us.kmi")}
    for name, data in maps.items():
        assert b"IfMem 323850 " in files[name] and b"IfMem 786702 " in data, name
    if apk:
        with ZipFile(apk) as archive:
            for name, data in files.items():
                path = (LOCAL if name in maps else PREFIX) + name
                assert archive.read(path) == data, (apk, path)
            for name, data in maps.items():
                assert archive.read(PREFIX + name) == data, (apk, name)
        print("PASS packaged HP-28C assets and separate HP-28S keyboard maps")
    return files


def check_scripts(entries, expected, files):
    assert {n for n in entries if n.endswith(".kml")} == expected
    for name in sorted(expected):
        seen = set()
        pending = [name]
        while pending:
            key = pending.pop()
            if key in seen:
                continue
            seen.add(key)
            for raw in REFERENCE.findall(files[key]):
                target = raw.decode()
                assert target in files, (key, target)
                if target.endswith((".kmi", ".face")):
                    pending.append(target)
                else:
                    seen.add(target)
        assert "HP28C.ROM" in seen, name
        print(f"PASS {name}, {len(seen)} dependencies and entry point")


if len(sys.argv) not in (1, 2):
    sys.exit("usage: check-assets.py [APK]")
if not __debug__:
    sys.exit("Asset checks require Python assertions")
main = assets("app", sys.argv[1] if len(sys.argv) == 2 else None)
rom = main["HP28C.ROM"]
assert len(rom) == 131072
assert hashlib.sha256(rom).hexdigest() == "e0429dec711d60a4f736eb80269d1b32f70bd1a05e7d3be630cadb60bc9a672f"
check_scripts(main, {"real28c-adaptive.kml", "real28c-adaptive-compact.kml"}, main)
