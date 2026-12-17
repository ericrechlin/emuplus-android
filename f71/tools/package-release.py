#!/usr/bin/env python3
"""Stamp and align both release APKs, optionally sign them, and archive the source."""
import argparse
import datetime
import io
import json
import hashlib
import os
from pathlib import Path
import struct
import subprocess
import sys
import tempfile
import zipfile

ROOT = Path(__file__).resolve().parents[1]


def git(*args):
    return subprocess.check_output(['git', *args], cwd=ROOT)


def history():
    if git('rev-parse', '--is-shallow-repository').strip() == b'true':
        raise SystemExit('Package from a full clone to retain file timestamps.')
    result = {}
    for line in git('log', '--format=@%ct', '--name-only', 'HEAD').decode().splitlines():
        if line.startswith('@') and line[1:].isdigit():
            epoch = int(line[1:])
        elif line:
            result.setdefault(line, epoch)
    return result


def write_entry(output, name, data, epoch, compression, mode):
    utc = datetime.datetime.fromtimestamp(epoch, datetime.timezone.utc)
    entry = zipfile.ZipInfo(name, utc.timetuple()[:6])
    entry.create_system = 3
    entry.external_attr = mode << 16
    entry.extra = struct.pack('<HHBI', 0x5455, 5, 1, epoch)
    output.writestr(entry, data, compress_type=compression, compresslevel=9)


def package(module, name, out, times, sdk, signing):
    source = ROOT / module / 'build/outputs/apk/release'
    apk, = source.glob('*-unsigned.apk')
    skins = json.loads((ROOT / "tools/skin-manifest.json").read_text())[module]
    config = max(times[p] for p in ['build.gradle', module + '/build.gradle', 'vendor/emu71plus/VERSION.plus'])
    base = module + '/src/main/'
    def newest(*prefixes):
        return max([config] + [t for p, t in times.items() if p.startswith(prefixes)])
    resources = newest(base + 'res/', base + 'AndroidManifest.xml')
    java = newest(base + 'java/')
    native = newest(base + 'cpp/', 'app/CMakeLists.txt', 'vendor/emu71plus/')
    head = git('rev-parse', 'HEAD').decode().strip()
    with tempfile.TemporaryDirectory() as tmp:
        stamped = Path(tmp) / 'stamped.apk'
        aligned = Path(tmp) / 'aligned.apk'
        with zipfile.ZipFile(apk) as src, zipfile.ZipFile(stamped, 'w') as dest:
            for entry in sorted(src.infolist(), key=lambda item: item.filename):
                path = entry.filename
                stamp = times.get(base + path)
                if stamp is None:
                    if path.startswith('lib/'):
                        stamp = native
                    elif path.startswith(('classes', 'assets/dexopt/')):
                        stamp = java
                    elif path.startswith(('res/', 'resources.arsc', 'AndroidManifest')):
                        stamp = resources
                    else:
                        stamp = config
                data = src.read(entry)
                if path.startswith('assets/calculators/'):
                    imported = skins.get(path.removeprefix('assets/calculators/'))
                    if imported and hashlib.sha256(data).hexdigest() == imported['sha256']:
                        stamp = imported['epoch']
                if path == 'META-INF/version-control-info.textproto':
                    stamp = int(git('show', '-s', '--format=%ct'))
                    data = ('repositories {\n  system: GIT\n  local_root_path: "$PROJECT_DIR"\n'
                            f'  revision: "{head}"\n}}\n').encode()
                write_entry(dest, path, data, stamp, entry.compress_type, 0o100644)
        subprocess.run([sdk/'zipalign', '-P', '16', '-f', '4', stamped, aligned], check=True)
        final = out / (name + '.apk')
        if signing:
            subprocess.run([sdk/'apksigner', 'sign', '--ks', os.environ['HPPLUS_KEYSTORE'],
                            '--ks-key-alias', 'hpplus', '--ks-pass', 'env:HPPLUS_PASS',
                            '--key-pass', 'env:HPPLUS_PASS', '--v4-signing-enabled', 'false',
                            '--out', final, aligned], check=True)
            subprocess.run([sdk/'apksigner', 'verify', final], check=True)
        else:
            final.write_bytes(aligned.read_bytes())
        subprocess.run([sdk/'zipalign', '-c', '-P', '16', '4', final], check=True)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('output', type=Path)
    parser.add_argument('--sign', action='store_true')
    parser.add_argument('--tag', help='release tag; checked against the version and released-versions.json')
    parser.add_argument('--allow-unmerged', action='store_true',
                        help='sign even if HEAD is not on origin/main (not for releases)')
    args = parser.parse_args()
    if args.sign and not args.allow_unmerged and subprocess.run(
            ['git', 'merge-base', '--is-ancestor', 'HEAD', 'origin/main'], cwd=ROOT).returncode != 0:
        raise SystemExit('HEAD is not on origin/main: release only from main (or pass --allow-unmerged)')
    check = [sys.executable, '-I', str(ROOT / 'tools/check-version.py')] + (['--tag', args.tag] if args.tag else [])
    if subprocess.run(check, cwd=ROOT).returncode != 0:
        raise SystemExit('version check failed')
    out = args.output.resolve()
    out.mkdir(parents=True, exist_ok=True)
    times = history()
    sdk = Path(os.environ['ANDROID_HOME']) / 'build-tools/35.0.0'
    for module, name in [('app', 'Emu71Plus'), ('photofaces', 'Emu71Plus-Photo-Faceplates')]:
        package(module, name, out, times, sdk, args.sign)
    with zipfile.ZipFile(io.BytesIO(git('archive', '--format=zip', 'HEAD'))) as src, \
            zipfile.ZipFile(out / 'Emu71Plus-source.zip', 'w') as dest:
        for entry in src.infolist():
            if not entry.is_dir():
                write_entry(dest, entry.filename, src.read(entry), times[entry.filename],
                            zipfile.ZIP_DEFLATED, entry.external_attr >> 16 or 0o100644)
    # The release's companion files: the source commit, the ROM manifest and checksums.
    (out / 'SOURCE-COMMIT').write_text(git('rev-parse', 'HEAD').decode())
    (out / 'ROM-MANIFEST.txt').write_bytes(subprocess.check_output(
        [sys.executable, '-I', str(ROOT / 'tools/fetch-bundled-assets.py'), '--list'], cwd=ROOT))
    names = ['Emu71Plus.apk', 'Emu71Plus-Photo-Faceplates.apk', 'Emu71Plus-source.zip',
             'ROM-MANIFEST.txt', 'SOURCE-COMMIT']
    (out / 'SHA256SUMS').write_text(''.join(
        f'{hashlib.sha256((out / n).read_bytes()).hexdigest()}  {n}\n' for n in names))


if __name__ == '__main__':
    main()
