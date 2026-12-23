#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Check that the Android build holds the drawing lock while the display is composed and while its bitmaps are freed,
and that the Windows build does not change.

python3 f28/tests/check-display-lock.py [DISPLAY.C]

The display timer composes the LCD on its own thread (UpdateMainDisplay) while the UI thread frees the bitmaps
(DestroyLcdBitmap) and clears WritePixel and the mask. Without a common lock the timer called the cleared
WritePixel. The check preprocesses DISPLAY.C with a host compiler and every header stubbed out, once as the
Windows build and once with EMUPLUS_PORT_ANDROID, and reads the two functions.
"""
from pathlib import Path
import re
import subprocess
import sys
from tempfile import TemporaryDirectory


def preprocess(source, defines):
    with TemporaryDirectory() as tmp:
        for name in set(re.findall(r'^\s*#\s*include\s+"([^"]+)"', source.read_text(encoding='latin-1'), re.M)):
            (Path(tmp) / name).write_text('')
        # a copy beside the empty headers: the real ones beside the source would be found first
        copy = Path(tmp) / source.name
        copy.write_bytes(source.read_bytes())
        out = subprocess.run(['cc', '-E', '-P', '-x', 'c', '-I', tmp] + defines + [str(copy)],
                             check=True, capture_output=True, text=True)
    return out.stdout


def body(text, header):
    start = text.index(header)
    open_at = text.index('{', start)
    depth = 0
    for i in range(open_at, len(text)):
        depth += (text[i] == '{') - (text[i] == '}')
        if depth == 0:
            return text[open_at:i + 1]
    raise SystemExit('no end of ' + header)


def calls(text, name):
    return len(re.findall(name + r'\s*\(\s*&csGDILock\s*\)', text))


def main():
    source = Path(sys.argv[1] if len(sys.argv) > 1 else Path(__file__).resolve().parents[1] / 'app/src/main/cpp/core/display.c')
    windows = preprocess(source, [])
    android = preprocess(source, ['-DEMUPLUS_PORT_ANDROID'])
    failures = []

    destroy_w = body(windows, 'VOID DestroyLcdBitmap(VOID)')
    destroy_a = body(android, 'VOID DestroyLcdBitmap(VOID)')
    update_w = body(windows, 'VOID UpdateMainDisplay(VOID)')
    update_a = body(android, 'VOID UpdateMainDisplay(VOID)')

    # Windows: DestroyLcdBitmap takes no lock and does not touch the mask pointer
    if 'csGDILock' in destroy_w or 'pbyMask' in destroy_w:
        failures.append('the Windows DestroyLcdBitmap changed')
    # Android: the lock is held from before the bitmaps go until WritePixel and the mask are cleared
    if calls(destroy_a, 'EnterCriticalSection') != 1 or calls(destroy_a, 'LeaveCriticalSection') != 1:
        failures.append('DestroyLcdBitmap must enter and leave the drawing lock once')
    else:
        enter = destroy_a.index('EnterCriticalSection')
        leave = destroy_a.index('LeaveCriticalSection')
        for what in ('DeleteDC(hLcdDC)', 'WritePixel = NULL', 'pbyMask = NULL'):
            if what not in destroy_a or not enter < destroy_a.index(what) < leave:
                failures.append('%s must be inside the lock in DestroyLcdBitmap' % what)

    # Android: UpdateMainDisplay takes the lock before it looks at WritePixel and the mask, gives it up on the
    # early return, and gives it up at the end
    check = re.search(r'WritePixel\s*==\s*NULL\s*\|\|\s*pbyMask\s*==\s*NULL', update_a)
    if not check:
        failures.append('UpdateMainDisplay must skip composing while there is no bitmap')
    else:
        first_enter = update_a.index('EnterCriticalSection(&csGDILock)')
        if first_enter > check.start():
            failures.append('UpdateMainDisplay must take the lock before it looks at WritePixel and the mask')
        early = update_a[check.end():update_a.index('return', check.end())]
        if 'LeaveCriticalSection(&csGDILock)' not in early:
            failures.append('the early return of UpdateMainDisplay must give the lock up')
    # one more LeaveCriticalSection than the Windows function has, for the lock taken at the start
    if calls(update_a, 'EnterCriticalSection') != calls(update_w, 'EnterCriticalSection') + 1:
        failures.append('UpdateMainDisplay must take the lock once more than the Windows build')
    if calls(update_a, 'LeaveCriticalSection') != calls(update_w, 'LeaveCriticalSection') + 2:
        failures.append('UpdateMainDisplay must give the lock up at the end and on the early return')
    if 'WritePixel == NULL' in update_w:
        failures.append('the Windows UpdateMainDisplay changed')

    if failures:
        print('\n'.join(failures))
        return 1
    print('display lock: ok')
    return 0


if __name__ == '__main__':
    sys.exit(main())
