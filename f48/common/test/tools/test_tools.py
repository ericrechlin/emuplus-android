#!/usr/bin/env python3
"""Exercise the tools as installed in an app's pinned copy."""
from contextlib import redirect_stderr, redirect_stdout
import hashlib
import io
from pathlib import Path
import runpy
import shutil
import struct
import subprocess
import sys
import tempfile
import unittest
from unittest import mock
from zipfile import ZipFile

TOOLS = Path(__file__).resolve().parents[2] / 'tools'


class ToolsTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        temp = tempfile.TemporaryDirectory()
        cls.addClassCleanup(temp.cleanup)
        cls.source = Path(temp.name) / 'shared'
        cls.source.mkdir()
        (cls.source / 'cpp').mkdir()
        (cls.source / 'cpp' / 'a.c').write_text('int a;\n')
        (cls.source / 'tools').mkdir()
        for name in ('sync-common', 'check-16k-pages'):
            shutil.copy(TOOLS / name, cls.source / 'tools' / name)

        def git(*args):
            return subprocess.check_output(['git', *args], cwd=cls.source, text=True).strip()

        git('init', '-q', '-b', 'main')
        git('add', '-A')
        git('-c', 'user.name=t', '-c', 'user.email=t@example.com', 'commit', '-qm', 'one')
        cls.rev = git('rev-parse', 'HEAD')
        cls.clean = Path(temp.name) / 'clean'
        cls.clean.mkdir()
        subprocess.check_call([sys.executable, TOOLS / 'sync-common', '--root', cls.clean,
                               '--source', cls.source, '--update', cls.rev], stdout=subprocess.DEVNULL)

    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.app = Path(temp.name)
        self.common = shutil.copytree(self.clean / 'common', self.app / 'common')
        self.live = self.common / 'tools' / 'sync-common'

    def invoke(self, tool, *args, status=0):
        output = io.StringIO()
        code = 0
        with redirect_stdout(output), redirect_stderr(output), mock.patch.object(sys, 'argv', [str(tool), *args]):
            try:
                runpy.run_path(str(tool), run_name='__main__')
            except SystemExit as error:
                if isinstance(error.code, str):
                    raise
                code = error.code
        self.assertEqual(code, status, output.getvalue())
        return output.getvalue()

    def check(self, *args, status=0):
        return self.invoke(self.live, '--source', str(self.source), '--check', *args, status=status)

    def test_failed_update_preserves_the_live_tree(self):
        original = self.live.stat().st_ino
        rename = Path.rename

        def fail_install(path, target):
            if target == self.common and path.name == 'tree':
                raise OSError('install failed')
            return rename(path, target)

        update = ('--source', str(self.source), '--update', self.rev)
        for error, failure in [
            ('no space', mock.patch.object(Path, 'write_text', side_effect=OSError('no space'))),
            ('install failed', mock.patch.object(Path, 'rename', fail_install)),
        ]:
            with self.subTest(error=error):
                with failure, self.assertRaisesRegex(OSError, error):
                    self.invoke(self.live, *update)
                self.assertEqual(self.live.stat().st_ino, original)
                self.assertIn('exactly', self.check())

        # The vendored tool itself can still install a replacement.
        self.invoke(self.live, *update)
        self.assertIn('exactly', self.check())
        self.assertEqual((self.common / 'REVISION').read_text().strip(), self.rev)
        self.assertEqual(list(self.app.iterdir()), [self.common])

    def test_local_drift_fails(self):
        target = self.common / 'cpp' / 'a.c'
        target.write_text('int b;\n')
        (self.common / 'cpp' / 'b.c').touch()
        self.live.chmod(0o644)
        result = self.check('--offline', status=1)
        for problem in ('changed: common/cpp/a.c', 'extra file: common/cpp/b.c', 'mode differs'):
            self.assertIn(problem, result)
        target.unlink()
        self.assertIn('missing: common/cpp/a.c', self.check('--offline', status=1))
        target.symlink_to(self.source / 'cpp' / 'a.c')
        self.assertIn('symbolic link: common/cpp/a.c', self.check('--offline', status=1))
        (self.common / 'REVISION').unlink()
        with self.assertRaisesRegex(SystemExit, 'REVISION is missing'):
            self.check('--offline')

    def test_edited_manifest_fails_against_source(self):
        target = self.common / 'cpp' / 'a.c'
        manifest = self.common / 'MANIFEST'
        before = hashlib.sha256(target.read_bytes()).hexdigest()
        target.write_text('int b;\n')
        after = hashlib.sha256(target.read_bytes()).hexdigest()
        manifest.write_text(manifest.read_text().replace(before, after))
        self.assertIn('source not checked', self.check('--offline'))
        self.assertIn('does not match', self.check(status=1))

    def test_apk_requires_16k_alignment_on_every_load_segment(self):
        # Only the ELF identification, program header offsets and LOAD alignments matter.
        def elf(wide, alignment):
            size = 56 if wide else 32
            data = bytearray(64 + 2 * size)
            data[:6] = b'\x7fELF' + bytes([2 if wide else 1, 1])
            struct.pack_into('<Q' if wide else '<I', data, 0x20 if wide else 0x1c, 64)
            struct.pack_into('<HH', data, 0x36 if wide else 0x2a, size, 2)
            for offset, align in [(64, 16384), (64 + size, alignment)]:
                struct.pack_into('<I', data, offset, 1)
                struct.pack_into('<Q' if wide else '<I', data, offset + (48 if wide else 28), align)
            return data

        tool = self.common / 'tools' / 'check-16k-pages'
        apk = self.app / 'test.apk'
        with ZipFile(apk, 'w') as archive:
            archive.writestr('lib/arm64-v8a/good.so', elf(True, 16384))
        self.invoke(tool, str(apk))
        with ZipFile(apk, 'a') as archive:
            archive.writestr('lib/armeabi-v7a/bad32.so', elf(False, 4096))
            archive.writestr('lib/arm64-v8a/bad64.so', elf(True, 4096))
        problems = self.invoke(tool, str(apk), status=1)
        self.assertIn('bad32.so', problems)
        self.assertIn('bad64.so', problems)
        self.assertNotIn('good.so', problems)


if __name__ == '__main__':
    unittest.main()
