// This program is free software; you can redistribute it and/or modify
// it under the terms of the GNU General Public License as published by
// the Free Software Foundation; either version 2 of the License, or
// (at your option) any later version.
//
// This program is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
// GNU General Public License for more details.
//
// You should have received a copy of the GNU General Public License along
// with this program; if not, write to the Free Software Foundation, Inc.,
// 51 Franklin Street, Fifth Floor, Boston, MA 02110-1301 USA.

// Win32 pieces that the HP-IL drives, the video device and the program loader
// of Emu71+ use, on Android.

#include <errno.h>
#include <sys/stat.h>
#include <unistd.h>

#include "pch.h"
#include "win32-layer.h"

extern JNIEnv *getJNIEnvironment(void);
extern jobject mainActivity;

char szAppFilesDir[PATH_MAX];				// the files directory of the app, set by the Java side

DWORD GetEnvironmentVariable(LPCSTR name, LPSTR buffer, DWORD size)
{
	(void) name;
	(void) buffer;
	(void) size;
	return 0;
}

long SHGetFolderPath(HWND hwnd, int folder, HANDLE token, DWORD flags, LPSTR path)
{
	(void) hwnd;
	(void) folder;
	(void) token;
	(void) flags;
	if (!szAppFilesDir[0]) return -1;
	snprintf(path, MAX_PATH, "%s", szAppFilesDir);
	return 0;
}

BOOL CreateDirectory(LPCSTR path, LPVOID security)
{
	(void) security;
	return mkdir(path, 0700) == 0 || errno == EEXIST;
}

DWORD GetFileAttributes(LPCSTR path)
{
	struct stat st;

	if (stat(path, &st) != 0) return INVALID_FILE_ATTRIBUTES;
	return (S_ISDIR(st.st_mode) ? FILE_ATTRIBUTE_DIRECTORY : 0) | (access(path, W_OK) != 0 ? FILE_ATTRIBUTE_READONLY : 0) |
	       (st.st_mode & S_IFMT ? 0 : 0);
}

BOOL GetFileAttributesEx(LPCSTR path, int level, WIN32_FILE_ATTRIBUTE_DATA *data)
{
	struct stat st;

	(void) level;
	if (stat(path, &st) != 0) return FALSE;
	data->dwFileAttributes = (S_ISDIR(st.st_mode) ? FILE_ATTRIBUTE_DIRECTORY : 0) | (access(path, W_OK) != 0 ? FILE_ATTRIBUTE_READONLY : 0);
	data->nFileSizeHigh = (DWORD) ((uint64_t) st.st_size >> 32);
	data->nFileSizeLow = (DWORD) st.st_size;
	return TRUE;
}

// the dialogs of the program loader

static BOOL CallJava(const char *name, const char *signature, const char *title, const char *text, BOOL *result)
{
	JNIEnv *env = getJNIEnvironment();
	jclass cls;
	jmethodID method;
	jstring jTitle, jText;

	if (!env || !mainActivity) return FALSE;
	cls = (*env)->GetObjectClass(env, mainActivity);
	method = cls ? (*env)->GetMethodID(env, cls, name, signature) : NULL;
	if (!method)
	{
		(*env)->ExceptionClear(env);
		if (cls) (*env)->DeleteLocalRef(env, cls);
		return FALSE;
	}
	jTitle = title ? (*env)->NewStringUTF(env, title) : NULL;
	jText = text ? (*env)->NewStringUTF(env, text) : NULL;
	if (result)
	{
		*result = (*env)->CallBooleanMethod(env, mainActivity, method, jTitle, jText) ? TRUE : FALSE;
	}
	else if (title)
	{
		(*env)->CallVoidMethod(env, mainActivity, method, jTitle, jText);
	}
	else
	{
		(*env)->CallVoidMethod(env, mainActivity, method, jText);
	}
	if (jTitle) (*env)->DeleteLocalRef(env, jTitle);
	if (jText) (*env)->DeleteLocalRef(env, jText);
	(*env)->DeleteLocalRef(env, cls);
	return TRUE;
}

// A question that blocks the calling thread until it is answered: the thread of the
// program loader, never the UI thread. 1 yes, 0 no, -1 not asked
int AndroidAskQuestion(LPCTSTR title, LPCTSTR text)
{
	BOOL yes = FALSE;

	if (!CallJava("askQuestion", "(Ljava/lang/String;Ljava/lang/String;)Z", title, text, &yes)) return -1;
	return yes ? 1 : 0;
}

// A message that waits for its OK, on the thread of the program loader. 1 shown, 0 not
int AndroidShowMessage(LPCTSTR title, LPCTSTR text)
{
	return CallJava("showMessage", "(Ljava/lang/String;Ljava/lang/String;)V", title ? title : "", text, NULL) ? 1 : 0;
}

BOOL PeekMessage(LPMSG msg, HWND hwnd, UINT min, UINT max, UINT remove)
{
	(void) msg; (void) hwnd; (void) min; (void) max; (void) remove;
	return FALSE;
}

static int dialogShown;

// The dialog of a text on its way: the UI of the app shows what it says
HWND CreateDialog(HINSTANCE app, LPCSTR name, HWND parent, DLGPROC proc)
{
	(void) app; (void) name; (void) parent; (void) proc;
	dialogShown = 1;
	CallJava("showLoadProgress", "(Ljava/lang/String;)V", NULL, "", NULL);
	return (HWND) &dialogShown;
}

BOOL SetDlgItemTextA(HWND dlg, int id, LPCSTR text)
{
	(void) id;
	if (dlg != (HWND) &dialogShown) return FALSE;
	CallJava("showLoadProgress", "(Ljava/lang/String;)V", NULL, text, NULL);
	return TRUE;
}

// The title of that dialog
BOOL SetWindowTextA(HWND dlg, LPCSTR text)
{
	if (dlg != (HWND) &dialogShown) return FALSE;
	CallJava("showLoadTitle", "(Ljava/lang/String;)V", NULL, text, NULL);
	return TRUE;
}

// The clipboard. The narrow text has the low byte of each character only: Paste
// gets the characters as they are, to tell one that the HP-71B does not have
HANDLE AndroidClipboardData(UINT format)
{
	JNIEnv *env;
	jclass cls;
	jmethodID method;
	jstring text = NULL;
	jchar unit;
	jsize n, i;
	WCHAR *wide = NULL;

	if (format != CF_UNICODETEXT) return GetClipboardData(format);
	env = getJNIEnvironment();
	if (!env || !mainActivity) return NULL;
	cls = (*env)->GetObjectClass(env, mainActivity);
	method = cls ? (*env)->GetMethodID(env, cls, "clipboardPasteText", "()Ljava/lang/String;") : NULL;
	if (method) text = (jstring) (*env)->CallObjectMethod(env, mainActivity, method);
	if ((*env)->ExceptionCheck(env))
	{
		(*env)->ExceptionClear(env);
		text = NULL;
	}
	if (text)
	{
		n = (*env)->GetStringLength(env, text);
		wide = (WCHAR *) GlobalAlloc(0, ((size_t) n + 1) * sizeof(*wide));
		for (i = 0; wide != NULL && i < n; ++i)
		{
			(*env)->GetStringRegion(env, text, i, 1, &unit);
			wide[i] = unit;
		}
		if (wide != NULL) wide[n] = 0;
		(*env)->DeleteLocalRef(env, text);
	}
	if (cls) (*env)->DeleteLocalRef(env, cls);
	return (HANDLE) wide;
}

// One character for a message, as NewStringUTF() reads it: one above U+FFFF is
// its two surrogates there. The buffer takes 7 bytes
void AndroidCharText(DWORD code, LPSTR text)
{
	DWORD unit[2];
	int n = 1, i;

	unit[0] = code;
	if (code > 0xFFFF)
	{
		unit[0] = 0xD800 + ((code - 0x10000) >> 10);
		unit[1] = 0xDC00 + ((code - 0x10000) & 0x3FF);
		n = 2;
	}
	for (i = 0; i < n; ++i)
	{
		if (unit[i] < 0x80) *text++ = (CHAR) unit[i];
		else if (unit[i] < 0x800)
		{
			*text++ = (CHAR) (0xC0 | unit[i] >> 6);
			*text++ = (CHAR) (0x80 | (unit[i] & 0x3F));
		}
		else
		{
			*text++ = (CHAR) (0xE0 | unit[i] >> 12);
			*text++ = (CHAR) (0x80 | (unit[i] >> 6 & 0x3F));
			*text++ = (CHAR) (0x80 | (unit[i] & 0x3F));
		}
	}
	*text = 0;
}

// DestroyWindow() of the handle CreateDialog() made
BOOL AndroidDialogDestroy(HWND dlg)
{
	if (dlg != (HWND) &dialogShown) return FALSE;
	dialogShown = 0;
	CallJava("hideLoadProgress", "()V", NULL, NULL, NULL);
	return TRUE;
}

BOOL DeleteFile(LPCSTR path)
{
	return unlink(path) == 0;
}

BOOL MoveFileEx(LPCSTR from, LPCSTR to, DWORD flags)
{
	(void) flags;
	return rename(from, to) == 0;
}

BOOL FlushFileBuffers(HANDLE h)
{
	return h && h->handleType == HANDLE_TYPE_FILE && fsync(h->fileDescriptor) == 0;
}
