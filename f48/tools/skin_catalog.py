#!/usr/bin/env python3
"""Index the original KMLs and their complete per-model dependency sets."""
import argparse
import re
from hashlib import sha256
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
DIRECTIVE = re.compile(r'^\s*(Title|Model|Rom|Include|Face|AlternateFace|Icon|Bitmap|Patch)\s+"([^"]+)"', re.I | re.M)
FONT = re.compile(r'^font\s+\w+\s+"([^"]+)"', re.M)
VARIANTS = {'49g': 'rom-1196.49g', '48gii': 'rom-215.49g', '49gp': 'rom-215.49g', '50g': 'rom-210.49g'}


def catalog(assets):
    files = assets / 'calculators'
    rows = []
    for kml in sorted(files.glob('*.kml')):
        names = set()
        info = {}
        def visit(name):
            if name in names:
                return
            names.add(name)
            data = (files / name).read_bytes().decode('latin1')
            if name.endswith('.face'):
                for font in FONT.findall(data):
                    names.add(font)
            if not name.endswith(('.kmi', '.kml')):
                return
            for command, arg in DIRECTIVE.findall(data):
                cmd = command.lower()
                if cmd in ('title', 'model', 'rom'):
                    info[cmd] = arg
                else:
                    visit(arg)
        visit(kml.name)
        model = kml.name.split('-')[0][4:]
        rom = VARIANTS.get(model, info['rom'])
        digest = sha256()
        for name in sorted(names):
            digest.update(name.encode() + b'\0' + (files / name).read_bytes())
        digest.update((ROOT/'app/src/main/assets/firmware'/rom).read_bytes())
        rows.append('\t'.join([kml.name, info['title'], info['model'], info['rom'], rom,
                               digest.hexdigest()[:20], *sorted(names)]))
    return assets/'skins.tsv', '\n'.join(rows)+'\n'


if __name__ == '__main__':
    parser = argparse.ArgumentParser()
    parser.add_argument('--check', action='store_true')
    args = parser.parse_args()
    stale = []
    firmware = set()
    # the app's own faceplates, and ours in the one Photo Faceplates package of Emu+
    for module, assets, expected in (('app', ROOT / 'app/src/main/assets', 48),
                                     ('photos', ROOT.parent / 'photos/src/main/assets/f48', 12)):
        path, content = catalog(assets)
        if args.check:
            if path.read_text() != content:
                stale.append(path)
            # catalog() already reads the complete dependency tree to hash it.
            # BundledSkins copies those files into one flat directory per script.
            scripts = set()
            for line in content.splitlines():
                script, _, _, _, rom, _, *files = line.split('\t')
                if script in scripts or any('/' in name for name in files):
                    raise SystemExit(f'{module}: duplicate script or nested dependency in {script}')
                scripts.add(script)
                firmware.add(rom)
            if len(scripts) != expected:
                raise SystemExit(f'{module}: expected {expected} scripts, found {len(scripts)}')
        else:
            path.write_text(content)
    if stale:
        raise SystemExit('Out of date; run tools/skin_catalog.py: ' + ', '.join(str(p.relative_to(ROOT.parent)) for p in stale))
    if args.check:
        if len(firmware) != 7:
            raise SystemExit(f'Expected 7 firmware images, found {len(firmware)}')
        for name in firmware:
            if not (ROOT / 'app/src/main/assets/firmware' / name).stat().st_size:
                raise SystemExit(f'Empty firmware image: {name}')
