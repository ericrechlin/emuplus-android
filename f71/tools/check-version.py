#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Check the Android version: MAJOR.MINOR.BUILD.FACE, with -previewN for a preview.

Mirrors the computation in build.gradle (see VERSION.android), then requires the
versionCode to be higher than every published release in
tools/released-versions.json. With --tag NAME it also requires the tag to be
plus-<versionName>. Run with `python3 -I`.
"""
import argparse
import json
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
CODE_LIMIT = 2100000000   # Android's largest versionCode


def version(root=ROOT):
    fields = dict(re.findall(r'^#define PLUS_(MAJOR|MINOR) (\d+)\s*$',
                             (root / 'vendor/emu71plus/VERSION.plus').read_text(), re.M))
    fields.update(re.findall(r'^(BUILD|FACE|PREVIEW)=(\d+)\s*$', (root / 'VERSION.android').read_text(), re.M))
    if len(fields) != 5:
        raise SystemExit('VERSION.plus or VERSION.android is malformed')
    major, minor, build, face, preview = (int(fields[k]) for k in ('MAJOR', 'MINOR', 'BUILD', 'FACE', 'PREVIEW'))
    if minor > 99 or build > 99 or face > 99 or preview > 998:
        raise SystemExit('a version field is out of range')
    code = (((major * 100 + minor) * 100 + build) * 100 + face) * 1000 + (preview or 999)
    if code > CODE_LIMIT:
        raise SystemExit(f'versionCode {code} is above {CODE_LIMIT}')
    return code, f'{major}.{minor}.{build}.{face}' + (f'-preview{preview}' if preview else '')


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument('--tag', help='release tag to validate')
    args = parser.parse_args()
    code, name = version()
    released = json.loads((ROOT / 'tools/released-versions.json').read_text())['releases']
    errors = []
    if released and code <= max(released.values()):
        errors.append(f'versionCode {code} is not above the last release ({max(released.values())})')
    if args.tag:
        if args.tag != f'plus-{name}':
            errors.append(f'tag {args.tag} does not match plus-{name}')
        if args.tag in released:
            errors.append(f'tag {args.tag} was already released')
    for error in errors:
        print('error:', error, file=sys.stderr)
    print(f'versionName {name}, versionCode {code}')
    return 1 if errors else 0


if __name__ == '__main__':
    sys.exit(main())
