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
        # HP71B.ROM, the four rom71.zip files, the files of the HP-71
        # Compendium modules (14 files) and J-F Garnier's three
        self.assertEqual(kinds.count('rom') + kinds.count('module-rom'), 22)
        modules = {e['install_as']: e.get('module_name') for e in entries if e['kind'] == 'module-rom'}
        self.assertTrue(all(modules.values()), modules)
        self.assertEqual(len(set(modules.values())), 19)
        self.assertEqual([e['install_as'] for e in entries if e['kind'] == 'rom'], ['HP71B.ROM'])
        photo = ROOT / 'photofaces/src/main/assets/calculators'
        self.assertEqual(len(list((ROOT / manifest['install_dir']).glob('*.kml'))), 9)
        self.assertEqual([p.name for p in photo.glob('*.kml')], ['real71b-xl.kml'])
        self.assertFalse(list(photo.glob('*.ROM')))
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

    def test_notice_is_shipped(self):
        self.assertEqual(fba.ASSET_NOTICE.read_bytes(), fba.NOTICE.read_bytes())
        text = fba.NOTICE.read_text(encoding='utf-8')
        self.assertIn('copyright by HP', text)

    def test_resolver_needs_exact_case(self):
        files = {'A.KML': b'Global\n\tRom "HP71B.ROM"\n\tBitmap "A.BMP"\nEnd\nInclude "Keyb71b.kmi"\n',
                 'HP71B.ROM': b'', 'A.BMP': b'', 'Keyb71b.kmi': b'\tInclude "kbd-us.kmi"\n', 'kbd-us.kmi': b''}
        self.assertEqual(fba.reference_errors(files), [])
        errors = fba.reference_errors({'A.KML': b'Include "Keyb71b.kmi"\n', 'KEYB71B.KMI': b''})
        self.assertEqual(len(errors), 1)
        self.assertIn('case-sensitive', errors[0])
        self.assertEqual(len(fba.reference_errors({'A.KML': b'\tRom "HP71B.ROM"\n'})), 1)

if __name__ == '__main__':
    unittest.main(verbosity=2)
