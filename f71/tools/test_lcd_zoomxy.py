#!/usr/bin/env python3
"""Build the real display.c with a small host platform shim; no Android/ROM
needed. The regression for the Zoomxy port (KML `Zoomxy x y`): square
`Zoom n` must stay bit-identical, `Zoomxy 2 3` must light 2-wide 3-tall LCD
dots, and no zoom pair may write outside the LCD mask. Run with --sanitize
for ASAN/UBSAN. Android-side verification still needs an emulator/device;
the KML keyword parse itself lives in kml.c (see the port notes).
"""
import argparse
from pathlib import Path
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[1]

p = argparse.ArgumentParser(description=__doc__)
p.add_argument('--sanitize', action='store_true')
a = p.parse_args()

with tempfile.TemporaryDirectory(prefix='emu71-zoomxy-') as td:
    temp = Path(td)
    core = (ROOT / 'vendor/emu71plus/DISPLAY.C').read_bytes()
    # Only replace the platform includes, never the rendering code; the real
    # types.h/io.h/ops.h/kml.h/Emu71.h come from the shim after the base
    # typedefs, so the display constants and CHIPSET layout stay genuine.
    for header in (b'pch.h', b'resource.h', b'scalewin.h'):
        core = core.replace(b'#include "' + header + b'"', b'/* platform supplied by shim */')
    (temp / 'display_gen.c').write_bytes(core)
    (temp / 'zoomxy_shim.h').write_bytes((ROOT / 'tests/native/zoomxy_shim.h').read_bytes())
    # The Windows sources include their headers in lower case; the files are upper case
    # (the build does the same copy, see app/src/main/cpp/plus-core.cmake).
    for header in ('types.h', 'io.h', 'ops.h', 'kml.h', 'Emu71.h'):
        (temp / header).write_bytes((ROOT / 'vendor/emu71plus' / header.upper()).read_bytes())
    command = ['cc', '-std=gnu11', '-g', '-O1',
               '-I' + str(temp), '-I' + str(ROOT / 'vendor/emu71plus'),
               str(ROOT / 'tests/native/test_lcd_zoomxy.c'), '-o', str(temp / 'test')]
    if a.sanitize:
        command += ['-fsanitize=address,undefined', '-fno-omit-frame-pointer']
    subprocess.run(command, check=True)
    subprocess.run([str(temp / 'test')], check=True, timeout=120)
