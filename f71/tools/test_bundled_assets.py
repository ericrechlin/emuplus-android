#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Host checks for the bundled HP-71B assets (python3 -I tools/test_bundled_assets.py).

Manifest consistency, the shipped notice and the case-sensitive reference
resolver (with negative controls). The installed files themselves are checked
by fetch-bundled-assets.py --check.
"""
import importlib.util
import sys
import unittest
from pathlib import Path

sys.dont_write_bytecode = True     # keep tools/ free of __pycache__
ROOT = Path(__file__).resolve().parents[1]
spec = importlib.util.spec_from_file_location('fba', ROOT / 'tools' / 'fetch-bundled-assets.py')
fba = importlib.util.module_from_spec(spec)
spec.loader.exec_module(fba)


class Manifest(unittest.TestCase):
    """The pins. That the installed files match them, and that every KML/KMI
    reference resolves with exact case, is fetch-bundled-assets.py --check,
    which tools/check.sh and every asset merge run."""

    def test_manifest_pins_every_rom_and_archive(self):
        manifest, entries = fba.load()
        names = [e['install_as'].lower() for e in entries]
        self.assertEqual(len(names), len(set(names)))           # unique ignoring case
        kinds = [e['kind'] for e in entries]
        # HP71B.ROM and the four module files of rom71.zip
        self.assertEqual(kinds.count('rom') + kinds.count('module-rom'), 5)
        modules = {e['install_as']: e.get('module_name') for e in entries if e['kind'] == 'module-rom'}
        self.assertTrue(all(modules.values()), modules)
        self.assertEqual(len(set(modules.values())), 3)
        self.assertEqual([e['install_as'] for e in entries if e['kind'] == 'rom'], ['HP71B.ROM'])
        self.assertEqual(len(list((ROOT / manifest['install_dir']).glob('*.kml'))), 9)
        for archive in manifest['archives']:
            # hpcalc.org, J-F Garnier's site, or the HP-71 Compendium ZIP (no public URL)
            if archive['url']:
                self.assertTrue(archive['url'].startswith(('https://www.hpcalc.org/', 'https://www.jeffcalc.hp41.eu/emu71/files/')), archive['url'])
            else:
                self.assertTrue(archive.get('supplied_by'), archive['name'])
            self.assertTrue(archive['name'] == 'rom71.zip' or archive.get('origin'), archive['name'])
            self.assertEqual(len(archive['sha256']), 64)
            for member in archive['members']:
                self.assertEqual(len(member['sha256']), 64)
                self.assertGreater(member['bytes'], 0)
        self.assertIn('copyright by HP', manifest['provenance']['statement'])
        self.assertIn('not independently verified', manifest['provenance']['status'])

    def test_the_app_carries_no_rom_the_manifest_does_not_list(self):
        manifest, entries = fba.load()
        files = {p.name for p in (ROOT / manifest['install_dir']).iterdir()
                 if p.suffix.lower() in ('.rom', '.bin')}
        self.assertEqual(files, {e['install_as'] for e in entries})

    def test_notice_is_shipped_and_says_who_owns_the_roms(self):
        self.assertEqual(fba.ASSET_NOTICE.read_bytes(), fba.NOTICE.read_bytes())
        text = ' '.join(fba.NOTICE.read_text(encoding='utf-8').split())
        self.assertIn('The ROM images are copyright by HP, and HP has allowed their distribution for decades.', text)

    def test_resolver_needs_exact_case(self):
        files = {'A.KML': b'Global\n\tRom "HP71B.ROM"\n\tBitmap "A.BMP"\nEnd\nInclude "Keyb71b.kmi"\n',
                 'HP71B.ROM': b'', 'A.BMP': b'', 'Keyb71b.kmi': b'\tInclude "kbd-us.kmi"\n', 'kbd-us.kmi': b''}
        self.assertEqual(fba.reference_errors(files), [])
        errors = fba.reference_errors({'A.KML': b'Include "Keyb71b.kmi"\n', 'KEYB71B.KMI': b''})
        self.assertEqual(len(errors), 1)
        self.assertIn('case-sensitive', errors[0])
        self.assertEqual(len(fba.reference_errors({'A.KML': b'\tRom "HP71B.ROM"\n'})), 1)


class MembersDir(unittest.TestCase):
    """--members-dir: the members of an archive with no public download, each checked against its SHA-256."""

    def manifest(self, dest, data):
        import hashlib
        member = {'install_as': 'X.BIN', 'member': 'X.BIN', 'bytes': len(data), 'sha256': hashlib.sha256(data).hexdigest()}
        return {'install_dir': str(dest), 'archives': [{'name': 'none.zip', 'url': None, 'bytes': 1, 'sha256': '0', 'members': [member]}]}

    def test_verified_members_are_installed(self):
        import tempfile
        with tempfile.TemporaryDirectory() as work:
            src, dest = Path(work, 'src'), Path(work, 'dest')
            src.mkdir()
            (src / 'X.BIN').write_bytes(b'rom image')
            fba.install(self.manifest(dest, b'rom image'), None, str(src))
            self.assertEqual((dest / 'X.BIN').read_bytes(), b'rom image')

    def test_a_changed_member_is_refused(self):
        import tempfile
        with tempfile.TemporaryDirectory() as work:
            src, dest = Path(work, 'src'), Path(work, 'dest')
            src.mkdir()
            (src / 'X.BIN').write_bytes(b'rom imagE')
            with self.assertRaises(SystemExit):
                fba.install(self.manifest(dest, b'rom image'), None, str(src))
            self.assertFalse((dest / 'X.BIN').exists())

    def test_without_the_folder_an_archive_with_no_download_stops(self):
        import tempfile
        with tempfile.TemporaryDirectory() as work:
            with self.assertRaises(SystemExit):
                fba.install(self.manifest(Path(work, 'dest'), b'x'), None, None)

if __name__ == '__main__':
    unittest.main(verbosity=2)
