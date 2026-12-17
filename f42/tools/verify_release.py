"""Verify signed release APKs before they are published.

Checks each APK's signing certificate against the expected one, its version
against version.properties, and its native libraries for 16 KB pages.
Usage: python3 tools/verify_release.py APP.apk PHOTO.apk   (needs ANDROID_HOME)
"""
import importlib.util
import os
import re
import subprocess
import sys
import zipfile
from pathlib import Path

TOOLS = Path(__file__).resolve().parent
# SHA-256 of the "HP Plus Emulators" signing certificate. This is public: any
# installed copy of the app reveals it. Change it only with a planned key
# rotation (RELEASING.md).
CERTIFICATE = 'b1075f6bb51bf4f463912ab975fbbe1f5ce6aa45bf974e156dbcb8ac220cdea2'


def load(name):
    spec = importlib.util.spec_from_file_location(name, TOOLS / f'{name}.py')
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


def tool(name):
    return str(Path(os.environ['ANDROID_HOME']) / 'build-tools/35.0.0' / name)


def verify(path, package, code, name, check_page_alignment):
    errors = []
    signed = subprocess.run([tool('apksigner'), 'verify', '--print-certs', str(path)],
                            capture_output=True, text=True)
    digests = re.findall(r'certificate SHA-256 digest: ([0-9a-f]{64})', signed.stdout)
    if signed.returncode != 0:
        errors.append('signature does not verify')
    elif digests != [CERTIFICATE]:
        errors.append(f'signed by {digests}, expected [{CERTIFICATE}]')
    badging = subprocess.run([tool('aapt2'), 'dump', 'badging', str(path)],
                             capture_output=True, text=True, check=True).stdout
    found = re.search(r"package: name='([^']+)' versionCode='(\d+)' versionName='([^']*)'", badging)
    if not found or found.groups() != (package, str(code), name):
        errors.append(f'package/version {found.groups() if found else None}, expected {(package, str(code), name)}')
    if 'application-debuggable' in badging:
        errors.append('debuggable')
    with zipfile.ZipFile(path) as apk:
        for entry in apk.namelist():
            if entry.startswith('lib/') and entry.endswith('.so'):
                try:
                    check_page_alignment(entry, apk.read(entry))
                except SystemExit as error:
                    errors.append(str(error))
    for error in errors:
        print(f'{path.name}: {error}', file=sys.stderr)
    print(f"{path.name}: {'OK' if not errors else 'FAILED'}")
    return not errors


def main():
    if len(sys.argv) != 3:
        sys.exit(__doc__)
    code, name, photo_code, photo_name = load('check_version').current()
    aligned = load('package').check_page_alignment
    ok = verify(Path(sys.argv[1]), 'org.emu42.plus', code, name, aligned)
    ok = verify(Path(sys.argv[2]), 'org.emu42.plus.photofaces', photo_code, photo_name, aligned) and ok
    sys.exit(0 if ok else 1)


if __name__ == '__main__':
    main()
