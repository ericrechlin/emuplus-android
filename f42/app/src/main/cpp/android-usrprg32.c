// SPDX-License-Identifier: GPL-2.0-or-later
#include "core/usrprg32.c"

// SelectProgram discards PutUserCode's result. Use it only to build and free the list.
BOOL AndroidWritePrograms32(LPCTSTR path, INT expected)
{
    BOOL ok;
    SelectProgram(NULL, WM_INITDIALOG, 0, 0);
    ok = SendMessage(NULL, LB_GETCOUNT, 0, 0) == expected && PutUserCode(path, NULL);
    SelectProgram(NULL, WM_COMMAND, IDCANCEL, 0);
    return ok;
}
