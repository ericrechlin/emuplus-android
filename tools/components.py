#!/usr/bin/env python3
"""The versions the About screen of the app lists, kept in app/src/main/assets/components.tsv.

    tools/components.py            write the file
    tools/components.py --check    fail if the file does not match the sources

The file holds one line per component: name, version, source. The cores' own version
comes from their version header (MAJOR.MINOR.BUILD.FACE, then -previewN while PREVIEW is
not 0), the source from the pinned commit in cores/cores.ini. The face renderer is named by
the Nonpareil+ release that has the same files.
"""
import configparser
import os
import re
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
OUT = os.path.join(ROOT, 'app', 'src', 'main', 'assets', 'components.tsv')

# The release of Nonpareil+ whose renderer files are the ones in the four cores (face/).
RENDERER = 'Nonpareil+ 1.0'

# name, core section of cores.ini, version header, the folder with the face renderer's revision
CORES = [
    ('Emu28+', 'emu28plus', 'f28/app/src/main/cpp/core/VERSION.plus', 'f28/app/src/main/cpp/core/face'),
    ('Emu42+', 'emu42plus', 'f42/app/src/main/cpp/core/plusver.h', 'f42/app/src/main/cpp/core/face'),
    ('Emu48+', 'emu48plus', 'f48/vendor/emu48plus/PLUSVER.H', 'f48/vendor/emu48plus/face'),
    ('Emu71+', 'emu71plus', 'f71/vendor/emu71plus/VERSION.plus', 'f71/vendor/emu71plus/face'),
]


def read(path):
    with open(os.path.join(ROOT, path), encoding='utf-8') as f:
        return f.read()


def version_of(header):
    text = read(header)
    value = {}
    for name in ('MAJOR', 'MINOR', 'BUILD', 'FACE', 'PREVIEW'):
        m = re.search(r'^#define PLUS_%s (\d+)\s*$' % name, text, re.M)
        if not m:
            sys.exit('%s: no PLUS_%s' % (header, name))
        value[name] = int(m.group(1))
    out = '%d.%d.%d.%d' % (value['MAJOR'], value['MINOR'], value['BUILD'], value['FACE'])
    return out + ('-preview%d' % value['PREVIEW'] if value['PREVIEW'] else '')


def rows():
    ini = configparser.ConfigParser()
    ini.read(os.path.join(ROOT, 'cores', 'cores.ini'))
    renderers = set()
    out = []
    for name, section, header, face in CORES:
        out.append((name, version_of(header), 'core ' + ini[section]['commit'][:9]))
        renderers.add(read(face + '/nonpareil-revision').strip())
    if len(renderers) != 1:
        sys.exit('the four cores carry different face renderer revisions: %s' % sorted(renderers))
    out.append(('Face renderer', RENDERER))
    return out


def text():
    lines = ['# name\tversion\tsource (written by tools/components.py)']
    lines += ['\t'.join(r) for r in rows()]
    return '\n'.join(lines) + '\n'


def main(argv):
    want = text()
    if argv == ['--check']:
        have = read(os.path.relpath(OUT, ROOT)) if os.path.exists(OUT) else ''
        if have != want:
            print('%s is out of date; run tools/components.py' % os.path.relpath(OUT, ROOT))
            return 1
        print('ok: components.tsv matches the cores, and the renderer')
        return 0
    if argv:
        sys.exit('usage: tools/components.py [--check]')
    with open(OUT, 'w', encoding='utf-8') as f:
        f.write(want)
    print('wrote', os.path.relpath(OUT, ROOT))
    return 0


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
