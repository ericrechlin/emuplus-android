#!/usr/bin/env python3
"""Unit tests for tools/check-version.py. Run with `python3 -I`."""
import importlib.util
import sys
import tempfile
import unittest
from pathlib import Path

sys.dont_write_bytecode = True   # keep tools/__pycache__ out of the tree
ROOT = Path(__file__).resolve().parents[1]
spec = importlib.util.spec_from_file_location('check_version', ROOT / 'tools/check-version.py')
check_version = importlib.util.module_from_spec(spec)
spec.loader.exec_module(check_version)


def tree(major, minor, build, face, preview):
    root = Path(tempfile.mkdtemp())
    (root / 'vendor/emu71plus').mkdir(parents=True)
    (root / 'vendor/emu71plus/VERSION.plus').write_text(
        f'#define PLUS_MAJOR {major}\n#define PLUS_MINOR {minor}\n'
        f'#define PLUS_BUILD 7\n#define PLUS_FACE 0\n#define PLUS_PREVIEW 3\n')
    (root / 'VERSION.android').write_text(f'# comment\nBUILD={build}\nFACE={face}\nPREVIEW={preview}\n')
    return root


class Version(unittest.TestCase):
    # The repository's own version is checked by tools/check-version.py, which tools/check.sh runs.
    def test_scheme_and_order(self):
        # MAJOR.MINOR come from the core; its BUILD, FACE and PREVIEW don't count.
        self.assertEqual(check_version.version(tree(1, 20, 0, 0, 21)), (1200000021, '1.20.0.0-preview21'))
        self.assertEqual(check_version.version(tree(1, 20, 0, 0, 0)), (1200000999, '1.20.0.0'))
        self.assertEqual(check_version.version(tree(1, 20, 0, 1, 0)), (1200001999, '1.20.0.1'))
        codes = [check_version.version(tree(*v))[0] for v in
                 [(1, 20, 0, 0, 21), (1, 20, 0, 0, 22), (1, 20, 0, 0, 0), (1, 20, 0, 1, 0),
                  (1, 20, 1, 0, 23), (1, 20, 1, 0, 0), (1, 21, 0, 0, 24), (1, 21, 0, 0, 0)]]
        self.assertEqual(codes, sorted(codes))
        self.assertEqual(len(set(codes)), len(codes))

    def test_range(self):
        for fields in [(1, 20, 100, 0, 0), (1, 20, 0, 100, 0), (1, 20, 0, 0, 999), (2, 10, 0, 0, 0)]:
            with self.assertRaises(SystemExit):
                check_version.version(tree(*fields))


if __name__ == '__main__':
    unittest.main(verbosity=2)
