"""Check the source KML tree of the Emu28+ skins, optionally comparing it with the packaged APK."""
import hashlib
import re
import sys
from pathlib import Path
from zipfile import ZipFile

ROOT = Path(__file__).resolve().parents[1]
PREFIX = "assets/calculators/"
REFERENCE = re.compile(
    rb'^\s*(?:Include|Bitmap|Rom|Face|AlternateFace|Icon|Patch|font\s+\w+)\s+"([^"]+)"', re.I | re.M)


def assets(module, apk):
    directory = ROOT / module / "src/main" / PREFIX
    files = {f.name: f.read_bytes() for f in directory.iterdir() if f.is_file()}
    if apk:
        with ZipFile(apk) as archive:
            packed = {i.filename.removeprefix(PREFIX): archive.read(i)
                      for i in archive.infolist() if i.filename.startswith(PREFIX)}
        assert packed == files, f"{apk} calculator assets differ from {directory}"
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
