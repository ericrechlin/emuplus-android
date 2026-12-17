"""Catalog validation and Android release packaging checks. Run python3 tools/test_tools.py."""
from pathlib import Path
import struct
import subprocess
import sys
from tempfile import TemporaryDirectory
import unittest
from unittest.mock import patch

if __package__:
    from . import catalog, package
else:
    import catalog
    import package


def elf(wide, aligns):
    """A little-endian ELF with PT_LOADs and one non-loadable, unaligned segment."""
    headers = [(1, align) for align in aligns] + [(6, 8)]
    if wide:
        size, phoff = 56, 64
        head = b'\x7fELF' + bytes([2, 1, 1]) + bytes(9)
        head += struct.pack('<HHIQQQIHHHHHH', 3, 183, 1, 0, phoff, 0, 0, 64, size, len(headers), 0, 0, 0)
        body = b''.join(struct.pack('<IIQQQQQQ', kind, 5, 0, 0, 0, 0, 0, align) for kind, align in headers)
    else:
        size, phoff = 32, 52
        head = b'\x7fELF' + bytes([1, 1, 1]) + bytes(9)
        head += struct.pack('<HHIIIIIHHHHHH', 3, 40, 1, 0, phoff, 0, 0, 52, size, len(headers), 0, 0, 0)
        body = b''.join(struct.pack('<IIIIIIII', kind, 0, 0, 0, 0, 0, 5, align) for kind, align in headers)
    return head + body


class Catalog(unittest.TestCase):
    def test_optimized_python_still_checks_both_catalogs(self):
        output = subprocess.check_output([sys.executable, '-O', catalog.__file__], text=True)
        print(output, end='')
        self.assertIn('app:', output)
        self.assertIn('photofaces:', output)

    def test_changed_rom_is_rejected(self):
        with TemporaryDirectory() as tmp, patch.object(catalog, 'MAIN', Path(tmp)):
            rom = catalog.MAIN / 'HP42S.ROM'
            rom.write_bytes(b'changed')
            with self.assertRaisesRegex(SystemExit, 'checksum mismatch.*HP42S[.]ROM'):
                catalog.check_roms({rom.name}, {rom.name: '0' * 64})


class PageAlignment(unittest.TestCase):
    def test_16k_pages_pass_and_4k_pages_fail(self):
        for wide in (False, True):
            with self.subTest(bits=64 if wide else 32):
                valid = elf(wide, [0x4000, 0x10000])
                self.assertEqual(package.load_alignments(valid), [0x4000, 0x10000])
                package.check_page_alignment('ok.so', valid)
                with self.assertRaisesRegex(SystemExit, 'bad[.]so.*0x1000'):
                    package.check_page_alignment('bad.so', elf(wide, [0x4000, 0x1000]))
        with self.assertRaises(ValueError):
            package.load_alignments(b'not an elf')


if __name__ == '__main__':
    unittest.main()
