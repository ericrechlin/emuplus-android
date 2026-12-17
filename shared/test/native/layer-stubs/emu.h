// Core state referenced by the UI code, discarded at link time.
extern struct { BYTE type; } Chipset;
extern TCHAR szEmuDirectory[MAX_PATH];
extern HDC hWindowDC, hMainDC;
extern DWORD dwTColor;
extern int nBackgroundW, nBackgroundH;
extern LPBYTE pbyRom;
