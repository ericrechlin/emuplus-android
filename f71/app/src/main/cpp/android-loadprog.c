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

// The programs, the HP-IL drives and DOSLINK for the Java side of the app
// with Load Program (LOADPROG.C, HP71FILE.C, LIF.C of the Windows
// program), the internal drives HDRIVE1 and HDRIVE2 (HPILDISK.C) and the
// DOSLINK device, and the few settings of the Windows program that they read.

#include <errno.h>
#include <jni.h>
#include <pthread.h>
#include <string.h>
#include <sys/stat.h>

#include "pch.h"
#include "Emu71.h"
#include "LOADPROG.H"
#include "HPILDISK.H"
#include "LIF.H"
#include "android-hpil.h"

extern void AndroidLoadCancel(void);
extern VOID AndroidLoadAbandon(BOOL bAbandon);
extern VOID HpilTopologyChanged(VOID);	// MOPS.C

//################
//#
//#    The settings of the Windows program that live in memory
//#
//################

#define SETTINGS_MAX 64

static struct
{
	char section[32], key[48], value[MAX_PATH];
} settings[SETTINGS_MAX];
static pthread_mutex_t settingsLock = PTHREAD_MUTEX_INITIALIZER;

VOID AndroidSettingGet(LPCTSTR section, LPCTSTR key, LPCTSTR def, LPTSTR out, DWORD size)
{
	pthread_mutex_lock(&settingsLock);
	for (int i = 0; i < SETTINGS_MAX; ++i)
	{
		if (settings[i].key[0] && !strcmp(settings[i].section,section) && !strcmp(settings[i].key,key))
		{
			snprintf(out,size,"%s",settings[i].value);
			pthread_mutex_unlock(&settingsLock);
			return;
		}
	}
	snprintf(out,size,"%s",def ? def : "");
	pthread_mutex_unlock(&settingsLock);
}

// value NULL: the key goes away
VOID AndroidSettingPut(LPCTSTR section, LPCTSTR key, LPCTSTR value)
{
	int free_slot = -1;

	pthread_mutex_lock(&settingsLock);
	for (int i = 0; i < SETTINGS_MAX; ++i)
	{
		if (!settings[i].key[0])
		{
			if (free_slot < 0) free_slot = i;
			continue;
		}
		if (!strcmp(settings[i].section,section) && !strcmp(settings[i].key,key))
		{
			if (value) snprintf(settings[i].value,sizeof(settings[i].value),"%s",value);
			else settings[i].key[0] = 0;
			pthread_mutex_unlock(&settingsLock);
			return;
		}
	}
	if (value && free_slot >= 0)
	{
		snprintf(settings[free_slot].section,sizeof(settings[free_slot].section),"%s",section);
		snprintf(settings[free_slot].key,sizeof(settings[free_slot].key),"%s",key);
		snprintf(settings[free_slot].value,sizeof(settings[free_slot].value),"%s",value);
	}
	pthread_mutex_unlock(&settingsLock);
}

//################
//#
//#    JNI: org.emulator.calculator.LargeScreen
//#
//################

#define JNI(ret,name) JNIEXPORT ret JNICALL Java_org_emulator_calculator_LargeScreen_##name

static jstring Utf(JNIEnv *env, const char *text)
{
	return (*env)->NewStringUTF(env,text ? text : "");
}

JNI(void,putSetting)(JNIEnv *env, jclass cls, jstring section, jstring key, jstring value)
{
	const char *s = (*env)->GetStringUTFChars(env,section,NULL);
	const char *k = (*env)->GetStringUTFChars(env,key,NULL);
	const char *v = value ? (*env)->GetStringUTFChars(env,value,NULL) : NULL;

	AndroidSettingPut(s,k,v);
	(*env)->ReleaseStringUTFChars(env,section,s);
	(*env)->ReleaseStringUTFChars(env,key,k);
	if (v) (*env)->ReleaseStringUTFChars(env,value,v);
}

JNI(jstring,getSetting)(JNIEnv *env, jclass cls, jstring section, jstring key)
{
	const char *s = (*env)->GetStringUTFChars(env,section,NULL);
	const char *k = (*env)->GetStringUTFChars(env,key,NULL);
	char out[MAX_PATH];
	jstring result;

	AndroidSettingGet(s,k,"",out,sizeof(out));
	(*env)->ReleaseStringUTFChars(env,section,s);
	(*env)->ReleaseStringUTFChars(env,key,k);
	result = Utf(env,out);
	return result;
}

// File, Load Program: the files the user chose, staged in the files of the app. The messages and the
// questions of the loader go to the screen through the Java side; call it on a thread that may wait
// for an answer, never on the UI thread. Returns the number of files the calculator took.
JNI(jint,loadProgram)(JNIEnv *env, jclass cls, jobjectArray paths)
{
	jsize count = (*env)->GetArrayLength(env,paths);
	LPCTSTR *list = calloc((size_t) count + 1,sizeof(*list));
	jstring *strings = calloc((size_t) count + 1,sizeof(*strings));
	UINT taken;

	for (jsize i = 0; i < count; ++i)
	{
		strings[i] = (*env)->GetObjectArrayElement(env,paths,i);
		list[i] = (*env)->GetStringUTFChars(env,strings[i],NULL);
	}
	taken = bDocumentAvail ? LoadProgramFiles(list,(UINT) count) : 0;
	for (jsize i = 0; i < count; ++i)
	{
		(*env)->ReleaseStringUTFChars(env,strings[i],list[i]);
		(*env)->DeleteLocalRef(env,strings[i]);
	}
	free(list);
	free(strings);
	return (jint) taken;
}

// OnEditPaste checks the wide text, then OnStackPaste can ask again for a plain
// line after the cursor appears. Both borrow the same selection from this worker.
static __thread WCHAR *pasteWide;
static __thread char *pasteLine;

HANDLE AndroidClipboardData(UINT format)
{
	if (format == CF_UNICODETEXT) return (HANDLE) pasteWide;
	return format == CF_TEXT ? (HANDLE) pasteLine : NULL;
}

// Java strings can contain U+0000. ClipboardText would stop there and
// accept a command cut short. Count lines as it does, including the suffix.
static void ReportPasteZero(const WCHAR *text, size_t n)
{
	unsigned row = 1, bad = 0, lines = 0;
	BOOL inLine = FALSE;
	char message[160];
	for (size_t i = 0; i < n; ++i)
	{
		WCHAR c = text[i];
		if (!c && !bad) bad = row;
		if (c == '\r' || c == '\n')
		{
			if (c != '\n' || !i || text[i - 1] != '\r') ++row;
			inLine = FALSE;
		}
		else if (!inLine && c != ' ' && c != '\t' && c != 0xA0 && (i || c != 0xFEFF))
		{
			++lines;
			inLine = TRUE;
		}
	}
	if (lines > 1)
	{
		snprintf(message,sizeof(message),"Line %u of the text has a character that the HP-71B does not take (U+0000). Nothing was pasted.",bad);
		InfoMessage(message);
	}
	else InfoMessage("The text has a character that the HP-71B does not take (U+0000). Nothing was pasted.");
}

JNI(void,paste)(JNIEnv *env, jclass cls, jstring text)
{
	const jchar *units;
	size_t n, i;
	WCHAR *copy;

	if (!bDocumentAvail || !text || pasteWide) return;
	n = (*env)->GetStringLength(env, text);
	if (n + 1 > SIZE_MAX / (sizeof(*copy) + 1)) return;
	copy = (WCHAR *) GlobalAlloc(0, (n + 1) * (sizeof(*copy) + 1));
	if (!copy) return;
	units = (*env)->GetStringChars(env, text, NULL);
	if (units)
	{
		pasteWide = copy;
		pasteLine = (char *) (copy + n + 1);
		for (i = 0; i < n; ++i)
		{
			pasteWide[i] = units[i];
			// Only a validated ASCII line goes through OnStackPaste.
			pasteLine[i] = units[i] < 128 ? (char) units[i] : '?';
		}
		pasteWide[n] = pasteLine[n] = 0;
		(*env)->ReleaseStringChars(env, text, units);
		if (memchr(pasteLine, 0, n)) ReportPasteZero(copy, n);
		else OnEditPaste();
		pasteLine = NULL;
		pasteWide = NULL;
	}
	GlobalFree((HGLOBAL) copy);
}

JNI(void,cancelLoad)(JNIEnv *env, jclass cls)
{
	AndroidLoadCancel();
}

// TRUE: the thread that types ends at once, also in the middle of a line. FALSE before the next one starts
JNI(void,abandonLoad)(JNIEnv *env, jclass cls, jboolean abandon)
{
	AndroidLoadAbandon(abandon ? TRUE : FALSE);
}

//#### the HP-IL drives

// The loop changed: a drive or DOSLINK came or went. The calculator is paused while the ROM's table of
// auto-addresses is invalidated, so that the next HP-IL operation addresses the loop anew, as after a
// change of the display order (EMU71.C)
static void LoopChanged(void)
{
	if (!bDocumentAvail) return;
	UINT previous = SwitchToState(SM_INVALID);

	HpilTopologyChanged();
	SwitchToState(previous);
}

JNI(void,loopChanged)(JNIEnv *env, jclass cls)
{
	LoopChanged();
}

// Mounts the image file of the app on the drive 1 or 2. Returns null, or what was wrong with the file
JNI(jstring,mountDrive)(JNIEnv *env, jclass cls, jint drive, jstring path, jboolean readOnly)
{
	const char *utf = (*env)->GetStringUTFChars(env,path,NULL);
	TCHAR err[256];
	BOOL ok;

	if (drive < 1 || drive > HPIL_DISK_DRIVES) ok = FALSE;
	else ok = HpilDiskAttach((UINT) drive - 1,utf,readOnly ? TRUE : FALSE,0,err,ARRAYSIZEOF(err));
	if (drive < 1 || drive > HPIL_DISK_DRIVES) snprintf(err,sizeof(err),"There is no such drive.");
	(*env)->ReleaseStringUTFChars(env,path,utf);
	if (ok) LoopChanged();
	return ok ? NULL : Utf(env,err);
}

// An image that does not exist is no error: the drive has no disk yet. The core cannot know it here, for
// GetLastError() does not give the number of the system in this app
static BOOL ImageMissing(UINT drive)
{
	TCHAR key[] = _T("Drive1"), path[MAX_PATH], full[MAX_PATH];
	struct stat st;

	key[5] = (TCHAR) (_T('0') + drive);
	ReadSettingsString(_T("HPILDrives"),key,_T(""),path,ARRAYSIZEOF(path));
	HpilDiskFullPath(path,full);
	return full[0] != 0 && stat(full,&st) != 0 && (errno == ENOENT || errno == ENOTDIR);
}

// What the user is to be told of the image on the drive 1 or 2, once; null when there is nothing (HPILDISK.C)
JNI(jstring,driveNews)(JNIEnv *env, jclass cls, jint drive)
{
	TCHAR text[HPIL_DISK_NEWS];

	if (drive < 1 || drive > HPIL_DISK_DRIVES || !HpilDiskNews((UINT) drive - 1,text,ARRAYSIZEOF(text))) return NULL;
	if (ImageMissing((UINT) drive)) return NULL;
	return Utf(env,text);
}

// A new LIF volume of the given sectors on the drive; the path in the files of the app
JNI(jstring,createDrive)(JNIEnv *env, jclass cls, jint drive, jstring path, jint sectors, jstring label)
{
	const char *utf = (*env)->GetStringUTFChars(env,path,NULL);
	const char *name = (*env)->GetStringUTFChars(env,label,NULL);
	TCHAR err[256];
	BOOL ok;

	if (drive < 1 || drive > HPIL_DISK_DRIVES) ok = FALSE;
	else ok = HpilDiskCreate((UINT) drive - 1,utf,(DWORD) sectors,name,FALSE,err,ARRAYSIZEOF(err));
	if (drive < 1 || drive > HPIL_DISK_DRIVES) snprintf(err,sizeof(err),"There is no such drive.");
	(*env)->ReleaseStringUTFChars(env,path,utf);
	(*env)->ReleaseStringUTFChars(env,label,name);
	if (ok) LoopChanged();
	return ok ? NULL : Utf(env,err);
}

JNI(void,detachDrive)(JNIEnv *env, jclass cls, jint drive)
{
	if (drive >= 1 && drive <= HPIL_DISK_DRIVES)
	{
		HpilDiskDetach((UINT) drive - 1);
		LoopChanged();
	}
}

// The state of a drive: attached, read only, sectors, files, the path of its image, a line that describes the medium
JNI(jobjectArray,driveStatus)(JNIEnv *env, jclass cls, jint drive)
{
	jclass stringClass = (*env)->FindClass(env,"java/lang/String");
	jobjectArray result = (*env)->NewObjectArray(env,6,stringClass,NULL);
	BOOL attached = FALSE, ro = FALSE;
	DWORD sectors = 0;
	TCHAR path[MAX_PATH] = {0};
	LIFINFO info;
	char text[160];

	if (drive < 1 || drive > HPIL_DISK_DRIVES) return result;
	ZeroMemory(&info,sizeof(info));
	HpilDiskGetStatus((UINT) drive - 1,&attached,&ro,&sectors,path,ARRAYSIZEOF(path),&info);
	text[0] = 0;
	if (attached)
	{
		if (info.result == LIF_OK) snprintf(text,sizeof(text),"%s: %u files, %u of %u sectors free",info.label,info.files,info.free,info.mediumSectors);
		else snprintf(text,sizeof(text),"%s",LifErrorText(info.result,info.fault));
	}
	(*env)->SetObjectArrayElement(env,result,0,Utf(env,attached ? "1" : "0"));
	(*env)->SetObjectArrayElement(env,result,1,Utf(env,ro ? "1" : "0"));
	(*env)->SetObjectArrayElement(env,result,2,Utf(env,path));
	{
		char number[16];

		snprintf(number,sizeof(number),"%u",(unsigned) sectors);
		(*env)->SetObjectArrayElement(env,result,3,Utf(env,number));
	}
	(*env)->SetObjectArrayElement(env,result,4,Utf(env,text));
	(*env)->SetObjectArrayElement(env,result,5,Utf(env,attached && HpilDiskHasMedium((UINT) drive - 1) ? "1" : "0"));
	return result;
}

JNI(void,flushDrives)(JNIEnv *env, jclass cls)
{
	HpilDiskFlushAll();
}

//#### DOSLINK

JNI(jboolean,doslinkSet)(JNIEnv *env, jclass cls, jstring in, jstring out)
{
	const char *i = in ? (*env)->GetStringUTFChars(env,in,NULL) : NULL;
	const char *o = out ? (*env)->GetStringUTFChars(env,out,NULL) : NULL;
	int changed = HpilDoslinkSet(i,o);

	if (changed) LoopChanged();

	if (i) (*env)->ReleaseStringUTFChars(env,in,i);
	if (o) (*env)->ReleaseStringUTFChars(env,out,o);
	return changed ? JNI_TRUE : JNI_FALSE;
}

// ILPer's "C" button: the input is read again from its start, the output starts over
JNI(void,doslinkClearPointer)(JNIEnv *env, jclass cls)
{
	HpilDoslinkClearPointer();
}

// the files of the device, and whether bytes went to its output: in, out, wrote ("1" or "0")
JNI(jobjectArray,doslinkStatus)(JNIEnv *env, jclass cls)
{
	jclass stringClass = (*env)->FindClass(env,"java/lang/String");
	jobjectArray result = (*env)->NewObjectArray(env,3,stringClass,NULL);
	HPILDOSLINK status;

	HpilDoslinkStatus(&status);
	(*env)->SetObjectArrayElement(env,result,0,Utf(env,status.inPath));
	(*env)->SetObjectArrayElement(env,result,1,Utf(env,status.outPath));
	(*env)->SetObjectArrayElement(env,result,2,Utf(env,status.wrote ? "1" : "0"));
	return result;
}
