#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Install, check or list the HP-71B ROMs and KML skins bundled into the APK.

tools/bundled-assets.json pins every source archive (URL, size, SHA-256) and
every member (installed name, size, SHA-256). Run with `python3 -I`.

  fetch-bundled-assets.py [--archive-dir DIR]   download (or take DIR/<name>),
                                                verify, install into
                                                app/src/main/assets/calculators
  fetch-bundled-assets.py --members-dir DIR     take the members of an archive with no public
                                                download from DIR/<installed name>, each
                                                checked against its SHA-256
  fetch-bundled-assets.py --check               verify the installed files and
                                                that every KML/KMI reference
                                                resolves with exact case
  fetch-bundled-assets.py --verify-apk APK      fail unless the APK contains
                                                every bundled file, hash-exact
  fetch-bundled-assets.py --list                text listing for release notes

Nothing is extracted before the archive's size and hash match the manifest.
"""
import argparse
import hashlib
import io
import json
import re
import sys
import urllib.request
import zipfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
MANIFEST = ROOT / 'tools' / 'bundled-assets.json'
APK_PREFIX = 'assets/calculators/'
NOTICE = ROOT / 'ROMS-NOTICE.txt'                 # also assets/ROMS-NOTICE.txt in the APK
ASSET_NOTICE = ROOT / 'app' / 'src' / 'main' / 'assets' / 'ROMS-NOTICE.txt'
# KML/KMI statements that name a file in the script folder.
REF_RE = re.compile(r'^\s*(Rom|Patch|Bitmap|Include|Icon|Face|AlternateFace)\s+"([^"]+)"', re.I | re.M)


def sha256(data):
    return hashlib.sha256(data).hexdigest()


def load(path=MANIFEST):
    manifest = json.loads(Path(path).read_text(encoding='utf-8'))
    entries = []
    for archive in manifest['archives']:
        for member in archive['members']:
            entries.append(dict(member, archive=archive['name'], url=archive['url']))
    return manifest, entries


def fetch_archive(archive, archive_dir):
    data = None
    if archive_dir:
        local = Path(archive_dir) / archive['name']
        if local.is_file():
            data = local.read_bytes()
    if data is None:
        if not archive['url']:
            raise SystemExit(f"{archive['name']} has no public download: pass the folder that holds it with --archive-dir")
        request = urllib.request.Request(archive['url'], headers={'User-Agent': 'emu71android-asset-fetch/1'})
        with urllib.request.urlopen(request, timeout=60) as response:
            data = response.read(archive['bytes'] + 1)   # never read past the pinned size
    if len(data) != archive['bytes'] or sha256(data) != archive['sha256']:
        raise SystemExit(f"{archive['name']}: got {len(data)} bytes sha256 {sha256(data)}, "
                         f"expected {archive['bytes']} bytes sha256 {archive['sha256']}")
    return data


def install_member(dest, member, data, source):
    if len(data) != member['bytes']:
        raise SystemExit(f"{member['install_as']}: size {len(data)} != {member['bytes']}")
    if sha256(data) != member['sha256']:
        raise SystemExit(f"{member['install_as']}: sha256 mismatch")
    tmp = dest / (member['install_as'] + '.tmp')
    tmp.write_bytes(data)
    tmp.replace(dest / member['install_as'])
    print(f"installed {member['install_as']:14} {member['sha256']}  ({source})")


def install(manifest, archive_dir, members_dir=None):
    dest = ROOT / manifest['install_dir']
    dest.mkdir(parents=True, exist_ok=True)
    for archive in manifest['archives']:
        # An archive with no public download can be replaced by a folder that holds its members
        # under their installed names. Every member is checked against its size and SHA-256 here.
        if members_dir and all((Path(members_dir) / m['install_as']).is_file() for m in archive['members']):
            for member in archive['members']:
                install_member(dest, member, (Path(members_dir) / member['install_as']).read_bytes(),
                               f"{members_dir}/{member['install_as']}")
            continue
        with zipfile.ZipFile(io.BytesIO(fetch_archive(archive, archive_dir))) as zf:
            for member in archive['members']:
                info = zf.getinfo(member['member'])
                if info.file_size != member['bytes']:
                    raise SystemExit(f"{member['member']}: size {info.file_size} != {member['bytes']}")
                install_member(dest, member, zf.read(info), f"{archive['name']}:{member['member']}")


def reference_errors(files):
    """files: {installed name: bytes}. Every Rom/Bitmap/Include/... in a KML
    or KMI must name an installed file with exactly the same case."""
    errors = []
    lower = {name.lower(): name for name in files}
    for name, data in sorted(files.items()):
        if not name.lower().endswith(('.kml', '.kmi')):
            continue
        for keyword, ref in REF_RE.findall(data.decode('latin-1')):
            if ref in files:
                continue
            hint = f" (only {lower[ref.lower()]!r} exists; Android assets are case-sensitive)" if ref.lower() in lower else ''
            errors.append(f"{name}: {keyword} \"{ref}\" not bundled{hint}")
    return errors


def verify(entries, files, where):
    errors = []
    for e in entries:
        data = files.get(e['install_as'])
        if data is None:
            errors.append(f"{where}: missing {e['install_as']}")
        elif len(data) != e['bytes'] or sha256(data) != e['sha256']:
            errors.append(f"{where}: {e['install_as']} sha256 {sha256(data)} != {e['sha256']}")
    return errors + reference_errors(files)


def verify_skins(files, module, roms):
    skins = json.loads((ROOT / 'tools/skin-manifest.json').read_text())[module]
    errors = []
    for name, spec in skins.items():
        if name not in files or sha256(files[name]) != spec['sha256']:
            errors.append(f"{module}: missing or changed Windows skin asset {name}")
    for name in sorted(set(files) - set(skins) - set(roms)):
        errors.append(f"{module}: unexpected calculator asset {name}")
    return errors


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('--archive-dir', help='use DIR/<archive name> instead of downloading')
    ap.add_argument('--members-dir', help='take the members of an archive from DIR/<installed name> when DIR holds all of them (for the archive that has no public download); each is checked against its SHA-256')
    ap.add_argument('--check', action='store_true')
    ap.add_argument('--verify-apk', metavar='APK')
    ap.add_argument('--list', action='store_true')
    a = ap.parse_args()
    manifest, entries = load()
    rom_names = {e['install_as'] for e in entries}
    if a.list:
        # One line a file: size, SHA-256, then who the image is from, the
        # module it is (for a module image) and where this build downloads it.
        width = max(len(e['install_as']) for e in entries)
        print(f"{'File':{width}} {'Bytes':>6}  {'SHA-256':64}  Source")
        for e in entries:
            credit = f"from {e['source']}" if e.get('source') else ''
            if e.get('module_name'):
                credit = f"{e['module_name']}, {credit}" if credit else e['module_name']
            fetched = f"{e['url'] or 'supplied separately'} ({e['member']})"
            print(f"{e['install_as']:{width}} {e['bytes']:>6}  {e['sha256']}  "
                  + (f"{credit}; {fetched}" if credit else fetched))
        return 0
    if a.verify_apk:
        with zipfile.ZipFile(a.verify_apk) as zf:
            files = {n[len(APK_PREFIX):]: zf.read(n) for n in zf.namelist()
                     if n.startswith(APK_PREFIX) and '/' not in n[len(APK_PREFIX):]}
            notice = zf.read('assets/ROMS-NOTICE.txt') if 'assets/ROMS-NOTICE.txt' in zf.namelist() else None
        errors = verify(entries, files, a.verify_apk) + verify_skins(files, "app", rom_names)
        if notice != NOTICE.read_bytes():
            errors.append(f"{a.verify_apk}: assets/ROMS-NOTICE.txt {'missing' if notice is None else 'differs from ROMS-NOTICE.txt'}")
        else:
            print(f"OK   assets/ROMS-NOTICE.txt  {sha256(notice)}")
        roms = [e for e in entries if e['kind'] in ('rom', 'module-rom')]
        for e in entries:
            ok = files.get(e['install_as']) is not None and sha256(files[e['install_as']]) == e['sha256']
            print(f"{'OK  ' if ok else 'FAIL'} {APK_PREFIX}{e['install_as']:14} {e['sha256']}  [{e['kind']}]")
        found = sum(1 for e in roms if e['install_as'] in files and sha256(files[e['install_as']]) == e['sha256'])
        print(f"ROM images present with expected SHA-256: {found}/{len(roms)}")
        for err in errors:
            print('ERROR', err)
        return 1 if errors or found != len(roms) else 0
    if a.check:
        dest = ROOT / manifest['install_dir']
        files = {p.name: p.read_bytes() for p in dest.iterdir() if p.is_file()} if dest.is_dir() else {}
        errors = verify(entries, files, manifest['install_dir'])
        errors.extend(verify_skins(files, 'app', rom_names))
        photo_dir = ROOT / 'photofaces/src/main/assets/calculators'
        # The photo faceplates are a separate companion pack, not part of this repository
        photo = {p.name: p.read_bytes() for p in photo_dir.iterdir() if p.is_file()} if photo_dir.is_dir() else {}
        if photo:
            errors.extend(verify_skins(photo, 'photofaces', ()))
        errors.extend(reference_errors({**files, **photo}))
        if not ASSET_NOTICE.is_file() or ASSET_NOTICE.read_bytes() != NOTICE.read_bytes():
            errors.append('app/src/main/assets/ROMS-NOTICE.txt must be identical to ROMS-NOTICE.txt')
        for err in errors:
            print('ERROR', err)
        if not errors:
            print(f"bundled ROMs and Windows skin packages verified in {manifest['install_dir']}")
        return 1 if errors else 0
    install(manifest, a.archive_dir, a.members_dir)
    dest = ROOT / manifest['install_dir']
    errors = reference_errors({p.name: p.read_bytes() for p in dest.iterdir() if p.is_file()})
    for err in errors:
        print('ERROR', err)
    return 1 if errors else 0


if __name__ == '__main__':
    sys.exit(main())
