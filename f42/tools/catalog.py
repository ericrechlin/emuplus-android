"""Generate chooser indexes and validate the dependencies of the packaged scripts."""
from hashlib import sha256
from pathlib import Path
import re
import sys

ROOT = Path(__file__).resolve().parents[1]
MAIN = ROOT / 'app/src/main/assets/calculators'
ref = re.compile(r'^\s*(Include|Bitmap|Icon|Face|AlternateFace|Rom|Patch|Font\s+\w+)\s+"([^"]+)"', re.I)
field = re.compile(r'^\s*(Title|Model)\s+"([^"]+)"', re.I)


def inspect(path, active, fields, roms):
    if not path.is_file():
        raise SystemExit(f'Missing dependency: {path}')
    if path.suffix.lower() not in ('.kml', '.kmi', '.face'):
        return
    if path in active:
        raise SystemExit(f'Circular include at {path}')
    for line in path.read_text('latin1').splitlines():
        item = field.match(line)
        if item:
            fields.setdefault(item[1].lower(), item[2])
        match = ref.match(line)
        if match:
            kind, name = match.groups()
            if kind.lower() == 'rom':
                roms.add(name)
                dependency = MAIN / name
            else:
                dependency = path.with_name(name)
            inspect(dependency, active | {path}, fields, roms)


def catalog(module):
    folder = ROOT / module / 'src/main/assets'
    rows = []
    roms = set()
    for script in sorted((folder / 'calculators').glob('*.kml')):
        fields, used = {}, set()
        inspect(script, set(), fields, used)
        if len(used) != 1 or len(fields.get('model', '')) != 1 or not fields.get('title'):
            raise SystemExit(f'Expected one ROM, a model and a title in {script}')
        roms |= used
        rows.append('\t'.join((script.name, fields['model'], fields['title'])))
    data = '\n'.join(rows) + '\n'
    index = folder / 'catalog.tsv'
    if '--write' in sys.argv:
        index.write_text(data)
    elif index.read_text() != data:
        raise SystemExit(f'Stale catalog: {index}')
    print(f'{module}: {len(rows)} scripts, {len(roms)} ROMs')
    return roms


def check_roms(referenced, manifest):
    bundled = {path.name for path in MAIN.glob('*.ROM')}
    for name in sorted(referenced | bundled | manifest.keys()):
        path = MAIN / name
        if name not in bundled:
            raise SystemExit(f'Missing ROM: {path}')
        if name not in manifest:
            raise SystemExit(f'ROM absent from ROM-MANIFEST.txt: {path}')
        if name not in referenced:
            raise SystemExit(f'Unreferenced ROM: {path}')
        if sha256(path.read_bytes()).hexdigest() != manifest[name]:
            raise SystemExit(f'ROM checksum mismatch: {path}')


if __name__ == '__main__':
    referenced = catalog('app') | catalog('photofaces')
    manifest = {}
    for line in (ROOT / 'ROM-MANIFEST.txt').read_text().splitlines():
        if line and not line.startswith('#'):
            digest, name, *_ = line.split()
            if name in manifest:
                raise SystemExit(f'Duplicate ROM in ROM-MANIFEST.txt: {name}')
            manifest[name] = digest
    check_roms(referenced, manifest)
