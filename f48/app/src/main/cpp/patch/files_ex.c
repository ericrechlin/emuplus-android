// SPDX-License-Identifier: GPL-2.0-or-later
#include "core/files.c"
#include "win32-layer.h"

// The file and mapping handles are private to files.c. Keep the old view live
// while MapPort2 checks the new image, including its actual CRC. The processor
// is stopped throughout. No pointers or handles are held across a dialog.
typedef struct {
    HANDLE file, map;
    LPBYTE bytes;
    DWORD size, mask;
    WORD crc;
    BOOL writable;
} CardView;

static CardView currentCard(void) {
    return (CardView){ hPort2File, hPort2Map, pbyPort2, dwPort2Size, dwPort2Mask, wPort2Crc, bPort2Writeable };
}

static void selectCard(CardView card) {
    hPort2File = card.file;
    hPort2Map = card.map;
    pbyPort2 = card.bytes;
    dwPort2Size = card.size;
    dwPort2Mask = card.mask;
    wPort2Crc = card.crc;
    bPort2Writeable = card.writable;
}

extern BOOL settingsPort2wr;
extern BOOL CardStillAsleep(DWORD cycles);

// 1 asks for permission, -1 refuses the change. Neither replaces the live card.
int TryPort2(LPCTSTR path, BOOL writable, BOOL ask, DWORD cycles, BOOL *interrupt) {
    CardView old = currentCard();
    TCHAR oldPath[MAX_PATH];
    BOOL oldWrite = settingsPort2wr;
    BOOL save = old.bytes && old.writable;
    // Remapping the same card to change access must read back the latest bytes.
    if (save && !_tcscmp(path, szPort2Filename)) {
        if (!SaveMapViewToFile(old.bytes)) return -1;
        save = FALSE;
    }
    _tcscpy(oldPath, szPort2Filename);
    selectCard((CardView){0});
    _tcscpy(szPort2Filename, path);
    settingsPort2wr = writable;
    int result = 0;
    if (*path && (!MapPort2(szPort2Filename) || writable != bPort2Writeable)) {
        result = -1;
    } else {
        // STO may have changed the live card since its last save. Blank cards
        // and an empty slot all have CRC zero. Compare the actual mappings.
        if (!!old.bytes != !!pbyPort2 || old.size != dwPort2Size || old.writable != bPort2Writeable
                || (old.size && memcmp(old.bytes, pbyPort2, old.size * 2048)))
            *interrupt = TRUE;
        if (ask && *interrupt) result = 1;
        else if (save && !SaveMapViewToFile(old.bytes)) result = -1;
        else if (!CardStillAsleep(cycles)) result = -2;
    }
    if (result) {
        UnmapPort2();
        selectCard(old);
        _tcscpy(szPort2Filename, oldPath);
        settingsPort2wr = oldWrite;
    } else {
        CardView next = currentCard();
        selectCard(old);
        UnmapPort2();
        selectCard(next);
    }
    return result;
}
