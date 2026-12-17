#!/usr/bin/env python3
"""Verify vendor/emu48plus against vendor/emu48plus/UPSTREAM.sha256.

Every tracked file under vendor/emu48plus must be listed. "upstream" entries
are the pinned emu48plus bytes; "android" entries are files with the Android
changes documented in ANDROID-PATCHES.md. Exit status 1 lists every mismatch.
"""
import hashlib
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
VENDOR = ROOT / 'vendor/emu48plus'
OWN = {'UPSTREAM.sha256', 'UPSTREAM-COMMIT', 'ANDROID-PATCHES.md'}


def main():
    expected = {}
    for line in (VENDOR / 'UPSTREAM.sha256').read_text().splitlines():
        if line.startswith('#') or not line.strip():
            continue
        digest, kind, name = line.split(None, 2)
        if kind not in ('upstream', 'android'):
            sys.exit(f'UPSTREAM.sha256: unknown kind {kind!r} for {name}')
        expected[name] = digest
    tracked = subprocess.check_output(['git', 'ls-files', '.'], cwd=VENDOR, text=True).split('\n')
    tracked = {name for name in tracked if name and name not in OWN}
    errors = []
    for name in sorted(tracked - expected.keys()):
        errors.append(f'not listed: {name}')
    for name in sorted(expected.keys() - tracked):
        errors.append(f'listed but not tracked: {name}')
    for name in sorted(tracked & expected.keys()):
        actual = hashlib.sha256((VENDOR / name).read_bytes()).hexdigest()
        if actual != expected[name]:
            errors.append(f'changed: {name}')
    if errors:
        print('\n'.join(errors))
        print('Update UPSTREAM.sha256 only together with UPSTREAM-COMMIT or ANDROID-PATCHES.md.')
        return 1
    print(f'{len(tracked)} vendored files match UPSTREAM.sha256')
    return 0


if __name__ == '__main__':
    sys.exit(main())
