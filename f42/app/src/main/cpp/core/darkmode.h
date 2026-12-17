#ifndef EMU_DARKMODE_H
#define EMU_DARKMODE_H

#define DARK_PANEL RGB(36,36,36)
#define DARK_FIELD RGB(28,28,28)
#define DARK_TEXT  RGB(235,235,235)

void DarkModeInit(HWND mainWindow);
void DarkModeSettings(WPARAM action, LPARAM setting);
void DarkModeExit(void);
BOOL DarkModeActive(void);

#endif
