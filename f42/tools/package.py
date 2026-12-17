"""Stamp the unsigned release APKs, check their native libraries for 16 KB pages, and ZIP-align them."""
import argparse
import datetime
import json
import os
from pathlib import Path
import struct
import subprocess
import tempfile
from zipfile import ZIP_DEFLATED, ZipFile, ZipInfo

ROOT = Path(__file__).resolve().parents[1]
os.chdir(ROOT)


def git(*args):
    return subprocess.check_output(['git', *args])


def timestamp(epoch):
    return datetime.datetime.fromtimestamp(epoch, datetime.timezone.utc).timetuple()[:6]


def history():
    times = {}
    epoch = None
    for line in git('log', '--format=TIME %ct', '--name-only', 'HEAD').decode().splitlines():
        if line.startswith('TIME '):
            epoch = int(line[5:])
        elif line:
            times.setdefault(line, epoch)
    return times


PAGE = 16384


def load_alignments(elf):
    """Return the p_align of every PT_LOAD segment of an ELF shared object."""
    if elf[:4] != b'\x7fELF':
        raise ValueError('not an ELF file')
    wide = elf[4] == 2
    order = '<' if elf[5] == 1 else '>'
    if wide:
        phoff, = struct.unpack_from(order + 'Q', elf, 0x20)
        size, count = struct.unpack_from(order + 'HH', elf, 0x36)
    else:
        phoff, = struct.unpack_from(order + 'I', elf, 0x1c)
        size, count = struct.unpack_from(order + 'HH', elf, 0x2a)
    alignments = []
    for index in range(count):
        offset = phoff + index * size
        kind, = struct.unpack_from(order + 'I', elf, offset)
        if kind == 1:
            align, = struct.unpack_from(order + 'Q' if wide else 'I', elf, offset + (48 if wide else 28))
            alignments.append(align)
    return alignments


def check_page_alignment(name, elf):
    """Refuse a native library that a 16 KB-page device cannot map."""
    small = [align for align in load_alignments(elf) if align < PAGE]
    if small:
        raise SystemExit(f'{name}: LOAD segment aligned to {min(small):#x}, need {PAGE:#x}')


def package(module, filename, destination, times, skin_times):
    apk, = (ROOT / module / 'build/outputs/apk/release').glob('*.apk')
    latest = max(times.values())
    native = max(t for name, t in times.items() if '/cpp/' in name or name.endswith('CMakeLists.txt'))
    build_tools = Path(os.environ['ANDROID_HOME']) / 'build-tools/35.0.0'
    with tempfile.TemporaryDirectory() as temp:
        packed = Path(temp) / 'stamped.apk'
        with ZipFile(apk) as src, ZipFile(packed, 'w') as out:
            for info in src.infolist():
                name = info.filename
                if name.startswith('lib/') and name.endswith('.so'):
                    check_page_alignment(name, src.read(name))
                source = module + '/src/main/' + name
                epoch = times.get(source, native if name.startswith('lib/') else latest)
                if name.startswith('assets/calculators/'):
                    epoch = skin_times[module].get(Path(name).name, epoch)
                info.date_time = timestamp(epoch)
                info.extra = b''
                out.writestr(info, src.read(info.filename))
        subprocess.run([build_tools/'zipalign', '-f', '-P', '16', '4', packed, destination/filename], check=True)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('destination', type=Path)
    parser.add_argument('--source', action='store_true')
    args = parser.parse_args()
    args.destination.mkdir(parents=True, exist_ok=True)
    times = history()
    skin_times = json.loads((ROOT/'tools/skin-times.json').read_text())
    for module, name in [('app', 'Emu42Plus.apk'), ('photofaces','Emu42Plus-Photo-Faceplates.apk')]:
        package(module, name, args.destination, times, skin_times)
    if args.source:
        with ZipFile(args.destination/'Emu42Plus-Android-source.zip', 'w') as out:
            out.comment = git('rev-parse', 'HEAD').strip()
            for record in git('ls-tree', '-rz', 'HEAD').split(b'\0'):
                if record:
                    meta, name = record.split(b'\t',1)
                    mode, kind, blob = meta.split()
                    assert kind == b'blob'
                    path = name.decode()
                    info = ZipInfo('emu42plus-android/'+path, timestamp(times[path]))
                    info.external_attr = int(mode,8) << 16
                    out.writestr(info, git('cat-file','blob',blob), compress_type=ZIP_DEFLATED)


if __name__ == '__main__':
    main()
