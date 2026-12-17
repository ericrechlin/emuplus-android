"""Check the Android version identity against every published release.

Without arguments it checks that the tree is consistent: the version scheme
is in range and no published release has a higher code (true on main and on
release commits). With --release it checks that the tree may be published:
the main app's versionCode is higher than every released one, and the Photo
Faceplates companion is raised exactly when its contents (photofaces/src)
changed since the last release.
"""
import argparse
import re
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


def current():
    header = (ROOT / 'app/src/main/cpp/core/plusver.h').read_text()
    major, minor = (int(re.search(rf'#define PLUS_{name} (\d+)', header)[1]) for name in ('MAJOR', 'MINOR'))
    props = dict(line.split('=', 1) for line in
                 (ROOT / 'version.properties').read_text().splitlines()
                 if line.strip() and not line.startswith('#'))
    build, face, preview = (int(props[key]) for key in ('build', 'face', 'preview'))
    if build > 99 or face > 99 or preview > 998:
        sys.exit('version.properties: build and face must be 0..99, preview 0..998')
    code = (((major * 100 + minor) * 100 + build) * 100 + face) * 1000 + (preview or 999)
    name = f'{major}.{minor}.{build}.{face}' + (f'-preview{preview}' if preview else '')
    return code, name, int(props['photoVersionCode']), props['photoVersionName']


def released():
    rows = []
    for line in (ROOT / 'tools/released-versions.tsv').read_text().splitlines():
        if line.strip() and not line.startswith('#'):
            tag, app, photo = line.split('\t')
            rows.append((tag, int(app), None if photo == '-' else int(photo)))
    return rows


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument('--release', action='store_true', help='check that this tree may be published')
    args = parser.parse_args()
    code, name, photo_code, photo_name = current()
    rows = released()
    top_app = max(app for _, app, _ in rows)
    top_photo = max(photo for _, _, photo in rows if photo is not None)
    print(f'app {code} {name}; photofaces {photo_code} {photo_name}; released up to {top_app} / {top_photo}')
    errors = []
    if code < top_app:
        errors.append(f'app versionCode {code} is below the released {top_app}')
    if photo_code < top_photo:
        errors.append(f'photofaces versionCode {photo_code} is below the released {top_photo}')
    if args.release:
        if code <= top_app:
            errors.append(f'raise preview or build in version.properties: versionCode {code} was already released')
        last = rows[-1][0]
        changed = subprocess.run(['git', 'diff', '--quiet', last, 'HEAD', '--', 'photofaces/src'],
                                 cwd=ROOT).returncode != 0
        if changed and photo_code <= top_photo:
            errors.append(f'photofaces/src changed since {last}: raise photoVersionCode above {top_photo}')
        if not changed and photo_code != top_photo:
            errors.append(f'photofaces/src is unchanged since {last}: keep photoVersionCode at {top_photo}')
    for error in errors:
        print('error:', error, file=sys.stderr)
    sys.exit(1 if errors else 0)


if __name__ == '__main__':
    main()
