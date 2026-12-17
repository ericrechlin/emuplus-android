#!/usr/bin/env python3
"""Print or check the Android version derived from PLUSVER.H and android-release.properties.

The version name is MAJOR.MINOR.BUILD.FACE, followed by -previewN for a
preview, and the release tag is plus-<name>. The version code is
MAJOR.MINOR.BUILD.FACE in base 100, times 1000, plus the preview number or 999
for a public release. Tags before 1.68.1.0-preview5 were plus-MAJOR.MINOR.BUILD.FACE-androidN
with MAJOR.MINOR.BUILD.FACE in base 100 plus N as their code. `--check` fails
unless the version code is greater than that of every existing release tag
other than the one for this exact version at HEAD.
"""
import argparse
import re
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
TAG = re.compile(r'^plus-(\d+)\.(\d+)\.(\d+)\.(\d+)(?:-preview([1-9]\d*))?$')
OLD_TAG = re.compile(r'^plus-(\d+)\.(\d+)\.(\d+)\.(\d+)-android(\d+)$')


def code(major, minor, build, face, preview):
    return (((major * 100 + minor) * 100 + build) * 100 + face) * 1000 + (preview or 999)


def old_code(major, minor, build, face, release):
    return (((major * 100 + minor) * 100 + build) * 100 + face) + release


def tag_code(tag):
    """The version code of a release tag, or None for another tag."""
    if match := TAG.match(tag):
        return code(*(int(field or 0) for field in match.groups()))
    if match := OLD_TAG.match(tag):
        return old_code(*map(int, match.groups()))
    return None


def current():
    header = (ROOT / 'vendor/emu48plus/PLUSVER.H').read_text()
    major, minor = (int(re.search(rf'#define PLUS_{name} (\d+)', header).group(1)) for name in ('MAJOR', 'MINOR'))
    props = dict(line.split('=', 1) for line in (ROOT / 'android-release.properties').read_text().splitlines()
                 if '=' in line and not line.lstrip().startswith('#'))
    build, face, preview = (int(props[key].strip()) for key in ('build', 'face', 'preview'))
    if build > 99 or face > 99 or preview > 998:
        sys.exit('android-release.properties: build and face must be 0..99, preview 0..998')
    name = f'{major}.{minor}.{build}.{face}' + (f'-preview{preview}' if preview else '')
    return name, code(major, minor, build, face, preview)


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('--check', action='store_true', help='fail unless the code is newer than every release tag')
    parser.add_argument('field', nargs='?', choices=('name', 'code', 'tag'), help='print only this field')
    args = parser.parse_args()
    name, version_code = current()
    tag = 'plus-' + name
    if args.check:
        tags = subprocess.check_output(['git', 'tag', '--list', 'plus-*'], cwd=ROOT, text=True).split()
        head = subprocess.check_output(['git', 'rev-parse', 'HEAD'], cwd=ROOT, text=True).strip()
        for other in tags:
            other_code = tag_code(other)
            if other_code is None:
                continue
            if other == tag:
                tagged = subprocess.check_output(['git', 'rev-list', '-n1', other], cwd=ROOT, text=True).strip()
                if tagged != head:
                    sys.exit(f'{tag} already names {tagged[:12]}; raise preview in android-release.properties')
                continue
            if other_code >= version_code:
                sys.exit(f'version code {version_code} ({name}) is not newer than {other_code} ({other}); '
                         'raise preview or build in android-release.properties')
    values = {'name': name, 'code': str(version_code), 'tag': tag}
    if args.field:
        print(values[args.field])
    else:
        for key, value in values.items():
            print(f'{key}\t{value}')


if __name__ == '__main__':
    main()
