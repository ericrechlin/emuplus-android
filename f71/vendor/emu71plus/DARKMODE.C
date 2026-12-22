/* Automatic Windows app appearance. All state belongs to the UI thread. */
#include "pch.h"
#include "DARKMODE.H"
#include "resource.h"

#ifndef GWLP_HINSTANCE
#define GWLP_HINSTANCE GWL_HINSTANCE
#endif

#ifndef LOAD_LIBRARY_SEARCH_SYSTEM32
#define LOAD_LIBRARY_SEARCH_SYSTEM32 0x00000800
#endif

/* Subclass helpers are optional on older versions of common controls. */
typedef LRESULT (CALLBACK *ThemeProc)(HWND, UINT, WPARAM, LPARAM, WPARAM, DWORD_PTR);
static struct {
    HWND mainWindow;
    HHOOK hook;
    HBRUSH panel, field;
    HMODULE ux, dwm;
    DWORD build;
    BOOL dark;
    HRESULT (WINAPI *caption)(HWND, DWORD, LPCVOID, DWORD);
    HRESULT (WINAPI *setTheme)(HWND, LPCWSTR, LPCWSTR);
    BOOLEAN (WINAPI *allowWindow)(HWND, BOOLEAN);
    BOOLEAN (WINAPI *allowApp)(BOOLEAN);
    int (WINAPI *preferredMode)(int);
    void (WINAPI *flushMenus)(void);
    BOOL (WINAPI *subclass)(HWND, ThemeProc, WPARAM, DWORD_PTR);
    BOOL (WINAPI *remove)(HWND, ThemeProc, WPARAM);
    LRESULT (WINAPI *next)(HWND, UINT, WPARAM, LPARAM);
} theme;

BOOL DarkModeActive(void)
{
    return theme.dark;
}

static BOOL Requested(void)
{
    HIGHCONTRAST contrast = {sizeof(contrast)};
    DWORD type, value, size = sizeof(value);
    HKEY key;
    LONG result;
    if (!SystemParametersInfo(SPI_GETHIGHCONTRAST, sizeof(contrast), &contrast, 0) ||
        (contrast.dwFlags & HCF_HIGHCONTRASTON)) return FALSE;
    if (RegOpenKeyEx(HKEY_CURRENT_USER,
        _T("Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize"),
        0, KEY_QUERY_VALUE, &key) != ERROR_SUCCESS) return FALSE;
    result = RegQueryValueEx(key, _T("AppsUseLightTheme"), NULL, &type, (BYTE *)&value, &size);
    RegCloseKey(key);
    return result == ERROR_SUCCESS && type == REG_DWORD && size == sizeof(value) && value == 0;
}

static BOOL IsClass(HWND w, LPCTSTR name)
{
    TCHAR cls[64];
    return GetClassName(w, cls, 64) && !lstrcmpi(cls, name);
}

static LRESULT CALLBACK Colors(HWND w, UINT msg, WPARAM wp, LPARAM lp, WPARAM id, DWORD_PTR data)
{
    HDC dc = (HDC)wp;
    BOOL field;
    COLORREF text;
    switch (msg) {
    case WM_NCDESTROY:
        theme.remove(w, Colors, id);
        break;
    case WM_CTLCOLORDLG:
        return (LRESULT)theme.panel;
    case WM_ERASEBKGND:
        if (data) {
            RECT r;
            GetClientRect(w, &r);
            FillRect(dc, &r, theme.panel);
            return 1;
        }
        break;
    case WM_CTLCOLORSTATIC:
    case WM_CTLCOLOREDIT:
    case WM_CTLCOLORBTN:
    case WM_CTLCOLORLISTBOX:
        field = msg == WM_CTLCOLOREDIT || msg == WM_CTLCOLORLISTBOX || IsClass((HWND)lp, _T("Edit"));
        text = IsWindowEnabled((HWND)lp) ? DARK_TEXT : RGB(160,160,160);
        /* The debugger marks changed registers in red in its dialog procedure. */
        if (msg == WM_CTLCOLORSTATIC &&
            theme.next(w, msg, wp, lp) == (LRESULT)GetStockObject(NULL_BRUSH) &&
            GetTextColor(dc) == RGB(255,0,0)) text = RGB(255,142,142);
        SetTextColor(dc, text);
        SetBkColor(dc, field ? DARK_FIELD : DARK_PANEL);
        return (LRESULT)(field ? theme.field : theme.panel);
    }
    return theme.next(w, msg, wp, lp);
}

/* Visual styles can draw a group caption black even on a dark dialog. */
static LRESULT CALLBACK Group(HWND w, UINT msg, WPARAM wp, LPARAM lp, WPARAM id, DWORD_PTR data)
{
    if (msg == WM_NCDESTROY) theme.remove(w, Group, id);
    if (msg == WM_PAINT || msg == WM_PRINTCLIENT) {
        PAINTSTRUCT ps;
        HDC dc = msg == WM_PAINT ? BeginPaint(w, &ps) : (HDC)wp;
        int saved = SaveDC(dc);
        HFONT font = (HFONT)SendMessage(w, WM_GETFONT, 0, 0);
        RECT frame, label = {0};
        TEXTMETRIC tm;
        TCHAR caption[128];
        SelectObject(dc, font ? font : GetStockObject(DEFAULT_GUI_FONT));
        GetTextMetrics(dc, &tm);
        GetClientRect(w, &frame);
        frame.top += tm.tmHeight / 2;
        FrameRect(dc, &frame, (HBRUSH)GetStockObject(GRAY_BRUSH));
        GetWindowText(w, caption, 128);
        label.left = tm.tmAveCharWidth;
        DrawText(dc, caption, -1, &label, DT_SINGLELINE | DT_CALCRECT);
        InflateRect(&label, 2, 0);
        FillRect(dc, &label, theme.panel);
        SetBkMode(dc, TRANSPARENT);
        SetTextColor(dc, DARK_TEXT);
        DrawText(dc, caption, -1, &label, DT_SINGLELINE | DT_CENTER);
        RestoreDC(dc, saved);
        if (msg == WM_PAINT) EndPaint(w, &ps);
        return 0;
    }
    return theme.next(w, msg, wp, lp);
}

/* Explorer's dark theme leaves the standard tab control's pane and tabs light. */
static LRESULT CALLBACK PortTabs(HWND w, UINT msg, WPARAM wp, LPARAM lp, WPARAM id, DWORD_PTR data)
{
    if (msg == WM_NCDESTROY) theme.remove(w, PortTabs, id);
    if (msg == WM_ERASEBKGND) return TRUE;
    if (msg == WM_PAINT || msg == WM_PRINTCLIENT) {
        PAINTSTRUCT ps;
        HDC dc = msg == WM_PAINT ? BeginPaint(w, &ps) : (HDC)wp;
        HBRUSH border = (HBRUSH)GetStockObject(GRAY_BRUSH);
        int saved = SaveDC(dc);
        int selected = TabCtrl_GetCurSel(w);
        RECT client, pane;
        HFONT font = (HFONT)SendMessage(w, WM_GETFONT, 0, 0);
        int index;

        GetClientRect(w, &client);
        FillRect(dc, &client, theme.panel);
        pane = client;
        TabCtrl_AdjustRect(w, FALSE, &pane);
        InflateRect(&pane, 1, 1);
        FrameRect(dc, &pane, border);

        SelectObject(dc, font ? font : GetStockObject(DEFAULT_GUI_FONT));
        SetBkMode(dc, TRANSPARENT);
        SetTextColor(dc, DARK_TEXT);
        for (index = 0; index < TabCtrl_GetItemCount(w); ++index) {
            RECT tab;
            TCHAR label[32];
            TCITEM item = {0};
            item.mask = TCIF_TEXT;
            item.pszText = label;
            item.cchTextMax = sizeof(label) / sizeof(label[0]);
            if (!TabCtrl_GetItemRect(w, index, &tab) || !TabCtrl_GetItem(w, index, &item))
                continue;

            FillRect(dc, &tab, index == selected ? theme.panel : theme.field);
            FrameRect(dc, &tab, border);
            if (index == selected) {
                RECT join = {tab.left + 1, tab.bottom - 1, tab.right - 1, pane.top + 1};
                FillRect(dc, &join, theme.panel);
            }
            DrawText(dc, label, -1, &tab, DT_SINGLELINE | DT_CENTER | DT_VCENTER);
            if (index == TabCtrl_GetCurFocus(w) && GetFocus() == w &&
                !(SendMessage(w, WM_QUERYUISTATE, 0, 0) & UISF_HIDEFOCUS)) {
                InflateRect(&tab, -2, -2);
                DrawFocusRect(dc, &tab);
            }
        }
        RestoreDC(dc, saved);
        if (msg == WM_PAINT) EndPaint(w, &ps);
        return 0;
    }
    return theme.next(w, msg, wp, lp);
}

/* The themed button renderer chooses its own label color. Classic check and
   radio controls use the parent's WM_CTLCOLOR brush and text color. */
static BOOL UsesDialogText(LONG type)
{
    switch (type) {
    case BS_CHECKBOX:
    case BS_AUTOCHECKBOX:
    case BS_3STATE:
    case BS_AUTO3STATE:
    case BS_RADIOBUTTON:
    case BS_AUTORADIOBUTTON:
        return TRUE;
    }
    return FALSE;
}

static void Parts(HWND w, BOOL dialogText)
{
    if (theme.allowWindow) theme.allowWindow(w, (BOOLEAN)theme.dark);
    if (theme.setTheme) {
        if (theme.dark && dialogText) theme.setTheme(w, L"", L"");
        else theme.setTheme(w, theme.dark ? L"DarkMode_Explorer" : NULL, NULL);
    }
}

static BOOL CALLBACK Control(HWND w, LPARAM unused)
{
    BOOL list = IsClass(w, WC_LISTVIEW);
    BOOL combo = IsClass(w, _T("ComboBox"));
    BOOL page = IsClass(w, _T("#32770"));
    BOOL button = IsClass(w, _T("Button"));
    BOOL tab = IsClass(w, WC_TABCONTROL);
    LONG buttonType = button ? GetWindowLong(w, GWL_STYLE) & BS_TYPEMASK : -1;
    if (!(list || combo || page || button || IsClass(w, _T("Edit")) ||
          IsClass(w, _T("ScrollBar")) || IsClass(w, _T("ListBox")) ||
          tab || IsClass(w, TRACKBAR_CLASS))) return TRUE;
    Parts(w, UsesDialogText(buttonType));
    if (page || combo || list) {
        if (theme.dark) theme.subclass(w, Colors, 1, page);
        else theme.remove(w, Colors, 1);
    }
    if (buttonType == BS_GROUPBOX) {
        if (theme.dark) theme.subclass(w, Group, 1, 0);
        else theme.remove(w, Group, 1);
    }
    if (tab && GetDlgCtrlID(w) == IDC_CFG_TABS) {
        if (theme.dark) theme.subclass(w, PortTabs, 1, 0);
        else theme.remove(w, PortTabs, 1);
    }
    if (list) {
        COLORREF bg = theme.dark ? DARK_FIELD : GetSysColor(COLOR_WINDOW);
        ListView_SetBkColor(w, bg);
        ListView_SetTextBkColor(w, bg);
        ListView_SetTextColor(w, theme.dark ? DARK_TEXT : GetSysColor(COLOR_WINDOWTEXT));
    }
    return TRUE;
}

static BOOL DialogBody(HWND w)
{
    HWND child;
    BOOL button = FALSE;
    /* Leave shell pickers to Windows, including their Explorer view. */
    if (FindWindowEx(w, NULL, _T("SHELLDLL_DefView"), NULL) ||
        FindWindowEx(w, NULL, _T("DUIViewWndClassName"), NULL)) return FALSE;
    if ((HINSTANCE)GetWindowLongPtr(w, GWLP_HINSTANCE) == GetModuleHandle(NULL)) return TRUE;
    if (FindWindowEx(w, NULL, WC_TABCONTROL, NULL)) {
        HWND page = FindWindowEx(w, NULL, _T("#32770"), NULL);
        if (page && (HINSTANCE)GetWindowLongPtr(page, GWLP_HINSTANCE) == GetModuleHandle(NULL))
            return TRUE;
    }
    for (child = GetWindow(w, GW_CHILD); child; child = GetWindow(child, GW_HWNDNEXT)) {
        if (IsClass(child, _T("Button"))) button = TRUE;
        else if (!IsClass(child, _T("Static"))) return FALSE;
    }
    return button;
}

static BOOL CALLBACK Window(HWND w, LPARAM unused)
{
    BOOL dialog = IsClass(w, _T("#32770"));
    if (!dialog && w != theme.mainWindow) return TRUE;
    if (!(GetWindowLong(w, GWL_STYLE) & WS_CHILD) && theme.caption && theme.build >= 17763)
        theme.caption(w, theme.build >= 18985 ? 20 : 19, &theme.dark, sizeof(theme.dark));
    if (dialog && DialogBody(w)) {
        Control(w, 0);
        EnumChildWindows(w, Control, 0);
    }
    /* The main client, including its skin, belongs to the emulator. */
    RedrawWindow(w, NULL, NULL, RDW_INVALIDATE | RDW_ERASE | RDW_FRAME | RDW_ALLCHILDREN);
    return TRUE;
}

/* Includes modeless tools, modal loops and lazily created property pages. */
static LRESULT CALLBACK DialogInit(int code, WPARAM wp, LPARAM lp)
{
    if (code >= 0) {
        const CWPRETSTRUCT *m = (const CWPRETSTRUCT *)lp;
        if (m->message == WM_INITDIALOG) Window(m->hwnd, 0);
    }
    return CallNextHookEx(theme.hook, code, wp, lp);
}

static void Refresh(void)
{
    BOOL dark = theme.mainWindow && theme.panel && theme.field &&
                theme.subclass && theme.remove && theme.next && Requested();
    if (dark == theme.dark) return;
    if (dark) {
        theme.hook = SetWindowsHookEx(WH_CALLWNDPROCRET, DialogInit, NULL, GetCurrentThreadId());
        if (!theme.hook) return;
    } else {
        UnhookWindowsHookEx(theme.hook);
        theme.hook = NULL;
    }
    theme.dark = dark;
    if (theme.preferredMode) theme.preferredMode(dark ? 1 : 0);
    else if (theme.allowApp) theme.allowApp((BOOLEAN)dark);
    if (theme.flushMenus) theme.flushMenus();
    EnumThreadWindows(GetCurrentThreadId(), Window, 0);
}

void DarkModeSettings(WPARAM action, LPARAM setting)
{
    if (action == SPI_SETHIGHCONTRAST || !setting || !lstrcmpi((LPCTSTR)setting, _T("ImmersiveColorSet")))
        Refresh();
}

void DarkModeInit(HWND mainWindow)
{
    HMODULE nt = GetModuleHandle(_T("ntdll.dll"));
    HMODULE cc = GetModuleHandle(_T("comctl32.dll"));
    OSVERSIONINFOW os = {sizeof(os)};
    LONG (WINAPI *version)(OSVERSIONINFOW *) = (LONG (WINAPI *)(OSVERSIONINFOW *))GetProcAddress(nt, "RtlGetVersion");
    theme.mainWindow = mainWindow;
    if (version && version(&os) == 0 && os.dwMajorVersion == 10) theme.build = os.dwBuildNumber;
    theme.ux = LoadLibraryExW(L"uxtheme.dll", NULL, LOAD_LIBRARY_SEARCH_SYSTEM32);
    theme.dwm = LoadLibraryExW(L"dwmapi.dll", NULL, LOAD_LIBRARY_SEARCH_SYSTEM32);
    if (cc) {
        theme.subclass = (void *)GetProcAddress(cc, "SetWindowSubclass");
        theme.remove = (void *)GetProcAddress(cc, "RemoveWindowSubclass");
        theme.next = (void *)GetProcAddress(cc, "DefSubclassProc");
    }
    if (theme.dwm) theme.caption = (void *)GetProcAddress(theme.dwm, "DwmSetWindowAttribute");
    if (theme.ux) theme.setTheme = (void *)GetProcAddress(theme.ux, "SetWindowTheme");
    if (theme.ux && theme.build >= 17763 && !GetProcAddress(nt, "wine_get_version")) {
        /* Ordinal 135 has different signatures on 1809 and 1903+. */
        if (theme.build == 17763)
            theme.allowApp = (void *)GetProcAddress(theme.ux, MAKEINTRESOURCEA(135));
        else if (theme.build >= 18362)
            theme.preferredMode = (void *)GetProcAddress(theme.ux, MAKEINTRESOURCEA(135));
        if (theme.allowApp || theme.preferredMode) {
            theme.allowWindow = (void *)GetProcAddress(theme.ux, MAKEINTRESOURCEA(133));
            theme.flushMenus = (void *)GetProcAddress(theme.ux, MAKEINTRESOURCEA(136));
        }
    }
    theme.panel = CreateSolidBrush(DARK_PANEL);
    theme.field = CreateSolidBrush(DARK_FIELD);
    Refresh();
}

void DarkModeExit(void)
{
    if (theme.hook) UnhookWindowsHookEx(theme.hook);
    if (theme.field) DeleteObject(theme.field);
    if (theme.panel) DeleteObject(theme.panel);
    if (theme.dwm) FreeLibrary(theme.dwm);
    if (theme.ux) FreeLibrary(theme.ux);
}
