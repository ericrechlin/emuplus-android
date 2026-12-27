// SPDX-License-Identifier: GPL-2.0-or-later
#include "core/pch.h"
#include "win32-layer.h"
// The card is what CardFile.java has of it, when its file has not everything yet: before the core takes its fingerprint.
static LPVOID mapView(HANDLE map, DWORD access, DWORD high, DWORD low, SIZE_T size);
#define MapViewOfFile mapView
#include "core/files.c"
#undef MapViewOfFile
extern VOID CardWasRead(LPBYTE bytes, DWORD size);     // emu-jni.c
extern BOOL SaveCard(VOID);
static LPVOID mapView(HANDLE map, DWORD access, DWORD high, DWORD low, SIZE_T size) {
    LPVOID view = MapViewOfFile(map, access, high, low, size);
    if (view && map == hPort2Map && !pbyPort2) CardWasRead(view, (DWORD) size);
    return view;
}

// The next one that is plugged has the same content.
VOID CardIsCurrent(VOID) {
    CrcPort2(&Chipset.wPort2Crc);
}

#include <errno.h>
#include <fcntl.h>
#include <unistd.h>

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
    // Different provider URLs can name the same card. Its new mapping is a
    // separate copy, so write the live bytes before reading through either name.
    if (!SaveCard()) return -1;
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

// What is in the flash memory, without the patches of the script: they differ from one faceplate to another.
#define PLACE(i) (((ULONGLONG) (i) * 0x9E3779B97F4A7C15ULL) | 1)
ULONGLONG RomContent(VOID) {
    ULONGLONG sum = dwRomSize;
    if (!pbyRom) return 0;
    for (DWORD i = 0; i < dwRomSize; ++i) sum += pbyRom[i] * PLACE(i);
    for (TREENODE *p = nodePatch; p; p = p->next)
        if (p->bPatch) sum += ((ULONGLONG) p->byROM - pbyRom[p->dwAddress]) * PLACE(p->dwAddress);
    return sum;
}

// The whole flash memory as a new file, in the form of the one it was read from.
BOOL WriteRomCopy(LPCTSTR path, BOOL goesOnWithIt) {
    BYTE page[ROMPAGESIZE];
    BOOL ok = pbyRom != NULL;
    int file = ok ? open(path, O_WRONLY | O_CREAT | O_TRUNC, 0600) : -1;
    if (file < 0) return FALSE;
    for (DWORD i = 0; ok && i < dwRomSize / ROMPAGESIZE; ++i) {
        size_t size = ROMPAGESIZE;
        memcpy(page, pbyRom + i * ROMPAGESIZE, sizeof(page));
        for (TREENODE *p = nodePatch; p; p = p->next)
            if (p->bPatch && p->dwAddress / ROMPAGESIZE == i) page[p->dwAddress % ROMPAGESIZE] = p->byROM;
        if (bRomPacked) {
            size /= 2;
            for (size_t j = 0; j < size; ++j) page[j] = page[2 * j] | page[2 * j + 1] << 4;
        }
        ok = write(file, page, size) == (ssize_t) size;
    }
    if (fsync(file)) ok = FALSE;
    if (close(file)) ok = FALSE;
    if (ok && goesOnWithIt) CrcRom(&Chipset.wRomCrc);       // the calculator goes on with this content: loading the copy does not reset it
    return ok;
}

// Does the backup belong to a calculator that can go on with this flash memory? The backup has none of its own.
BOOL BackupFitsRom(VOID) {
    return bBackup && pbyRom && BackupChipset.type == Chipset.type;
}

// The user gives them up, or they are in another file.
VOID ForgetRomChanges(VOID) {
    if (pbyRomDirtyPage) memset(pbyRomDirtyPage, 0, dwRomDirtyPageSize);
}

// The bytes of the user's Flash ROM before the script's patches. Keep them in the form of the file.
static LPBYTE flashBytes;
static TCHAR flashName[MAX_PATH];
static BOOL ownFlash;

VOID RememberFlashFile(LPCTSTR name) {
    free(flashBytes);
    flashBytes = NULL;
    ownFlash = name && hRomFile && pbyRomDirtyPage;
    if (!ownFlash || _tcslen(name) >= MAX_PATH) return;
    DWORD size = bRomPacked ? dwRomSize / 2 : dwRomSize;
    flashBytes = malloc(size);
    if (!flashBytes) return;   // without a comparison, offer Save as File
    _tcscpy(flashName, name);
    if (!bRomPacked) memcpy(flashBytes, pbyRom, size);
    else for (DWORD i = 0; i < size; ++i) flashBytes[i] = pbyRom[2*i] | pbyRom[2*i+1] << 4;
}

static BOOL sameFlash(HANDLE file) {
    BYTE buffer[32768];
    DWORD high, got, size = bRomPacked ? dwRomSize / 2 : dwRomSize;
    if (GetFileSize(file, &high) != size || high || SetFilePointer(file, 0, NULL, FILE_BEGIN) != 0) return FALSE;
    for (DWORD i = 0; i < size; i += got) {
        DWORD n = size - i < sizeof(buffer) ? size - i : sizeof(buffer);
        if (!ReadFile(file, buffer, n, &got, NULL) || !got || got > n || memcmp(buffer, flashBytes + i, got)) return FALSE;
    }
    return TRUE;
}

// A sync app can put another file at the same address while the old handle is still open.
static BOOL sameDocument(VOID) {
    HANDLE file = CreateFile(flashName, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, OPEN_EXISTING, 0, NULL);
    if (file == INVALID_HANDLE_VALUE) return FALSE;
    BOOL same = sameFlash(file);
    return CloseHandle(file) && same;
}

// Android can end the app at any time, and then nothing closes the ROM file. The core writes the user's
// flash memory only there (UnmapRom), so the app writes the changed pages with each saved calculator.
// The ROM in memory stays as it is. A page that could not be written stays marked for the next time.
BOOL WriteRomChanges(VOID) {
    BYTE page[ROMPAGESIZE], back[ROMPAGESIZE];
    if (!hRomFile || !pbyRomDirtyPage) return TRUE;     // no ROM, or its file is only for reading
    if (ownFlash && (!flashBytes || !sameDocument() || !sameFlash(hRomFile))) return FALSE;
    for (DWORD i = 0; i < dwRomDirtyPageSize; ++i) {
        DWORD position = i * ROMPAGESIZE, size = ROMPAGESIZE, written = 0;
        if (!pbyRomDirtyPage[i]) continue;
        memcpy(page, pbyRom + position, sizeof(page));
        // the patches of the script are not part of the ROM file
        for (TREENODE *p = nodePatch; p; p = p->next)
            if (p->bPatch && p->dwAddress / ROMPAGESIZE == i) page[p->dwAddress % ROMPAGESIZE] = p->byROM;
        if (bRomPacked) {
            size /= 2;
            position /= 2;
            for (DWORD j = 0; j < size; ++j) page[j] = page[2 * j] | page[2 * j + 1] << 4;
        }
        if (SetFilePointer(hRomFile, position, NULL, FILE_BEGIN) != position) return FALSE;
        BOOL done = WriteFile(hRomFile, page, size, &written, NULL) && written == size
                && (FlushFileBuffers(hRomFile) || errno == EINVAL);
        if (SetFilePointer(hRomFile, position, NULL, FILE_BEGIN) != position
                || !ReadFile(hRomFile, back, size, &written, NULL) || written != size) return FALSE;
        if (ownFlash) {
            // A provider can report an error after writing a prefix. Only that prefix followed by
            // the previous bytes is ours. Keep it for comparison when the user tries again.
            DWORD n = 0;
            while (n < size && back[n] == page[n]) ++n;
            if (memcmp(back + n, flashBytes + position + n, size - n)) return FALSE;
            memcpy(flashBytes + position, back, n);
        }
        if (!done || memcmp(page, back, size)) return FALSE;
    }
    if (ownFlash && !sameDocument()) return FALSE;
    memset(pbyRomDirtyPage, 0, dwRomDirtyPageSize);
    return TRUE;
}
