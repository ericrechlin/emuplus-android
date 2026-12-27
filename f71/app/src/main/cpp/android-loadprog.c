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

#include <jni.h>
#include <pthread.h>
#include <string.h>

#include "pch.h"
#include "Emu71.h"
#include "io.h"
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

// OnStackPaste asks for the text twice. Both borrow the same selection.
static __thread char *pasteLine;

HANDLE AndroidClipboardData(UINT format)
{
	return format == CF_TEXT ? (HANDLE) pasteLine : NULL;
}

// Java strings can contain U+0000. ClipboardText would stop there and
// accept a command cut short. Count lines as it does, including the suffix.
static void PasteZero(const jchar *text, size_t n, char *message, size_t size)
{
	unsigned row = 1, bad = 0, lines = 0;
	BOOL inLine = FALSE;
	for (size_t i = 0; i < n; ++i)
	{
		jchar c = text[i];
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
	if (lines > 1) snprintf(message,size,"Line %u of the text has a character that the HP-71B does not take (U+0000). Nothing was pasted.",bad);
	else snprintf(message,size,"The text has a character that the HP-71B does not take (U+0000). Nothing was pasted.");
}

// OnStackPaste writes into the display whatever the HP-71B does, presses ON when it does not wait for a key, and then
// waits for it without a limit. Paste comes from the thread of the user interface, and Android offers to end an app that
// does not answer for five seconds. So OnStackPaste is called only when the cursor blinks in a line.
#define DISPLAY_STATUS 0x2F475
#define CURSOR_OFF     (1 << (6 - 4))
#define KEY_WAIT       (1 << (10 - 8))

// The calculator is on, and waits in its command line or in an INPUT
BOOL CursorBlinks(VOID)
{
	BYTE control = Chipset.dd[MASTER].IORam[DD1CTL & 0xFF];

	return (control & DON) && (control & WKE) && !(*IRAM(DISPLAY_STATUS + 4) & CURSOR_OFF);
}

// ON would break something off: a program or a WAIT, with the display on. Load Program presses ON for a calculator that is off,
// and cannot tell the two apart
BOOL OnWouldBreak(VOID)
{
	BYTE control = Chipset.dd[MASTER].IORam[DD1CTL & 0xFF];

	return (control & DON) && !(control & WKE) && ((Chipset.ST[3] & 2) || !(*IRAM(DISPLAY_STATUS + 5) & KEY_WAIT));
}

BOOL ReadyForPaste(VOID)
{
	DWORD start = GetTickCount(), rest = 0;
	BOOL rests = FALSE, pressed = FALSE;

	if (nState != SM_RUN) return FALSE;
	while (GetTickCount() - start < 1500)
	{
		if (!Chipset.Shutdn || Chipset.SoftInt || Chipset.bShutdnWake) rests = FALSE;
		else if (!rests)
		{
			rests = TRUE;
			rest = GetTickCount();
		}
		else if (GetTickCount() - rest >= 50)
		{
			BYTE control = Chipset.dd[MASTER].IORam[DD1CTL & 0xFF];
			BOOL runs = (Chipset.ST[3] & 2) != 0;		// a program, also in WAIT

			if (CursorBlinks()) return TRUE;
			// off, or a text stands until a key is pressed. ON would break a running command off
			if (!pressed && !runs && (!(control & DON) || (!(control & WKE) && (Read2(DISPLAY_STATUS + 5) & KEY_WAIT))))
			{
				KeyboardEvent(TRUE,0,0x8000);
				Sleep(dwWakeupDelay);
				KeyboardEvent(FALSE,0,0x8000);
				pressed = TRUE;
				rests = FALSE;
				start = GetTickCount();
			}
		}
		Sleep(1);
	}
	return FALSE;
}

// NULL, or why nothing was pasted: the message is shown by the app, which has the thread of the user interface
JNI(jstring,paste)(JNIEnv *env, jclass cls, jstring text)
{
	const jchar *units;
	size_t n, i;
	char *copy, why[160] = "";

	if (!bDocumentAvail || !text || pasteLine) return NULL;
	n = (*env)->GetStringLength(env, text);
	copy = (char *) GlobalAlloc(0, n + 1);
	if (!copy) return NULL;
	units = (*env)->GetStringChars(env, text, NULL);
	if (units)
	{
		// a character the HP-71B does not have is one question mark, as with the other calculators
		for (i = 0; i < n; ++i) copy[i] = units[i] < 128 ? (char) units[i] : '?';
		copy[n] = 0;
		if (memchr(copy, 0, n)) PasteZero(units, n, why, sizeof(why));
		else if (!ReadyForPaste())
			strcpy(why,"The calculator is busy: nothing was pasted. Paste again when the cursor blinks.");
		else
		{
			pasteLine = copy;
			OnStackPaste();
			pasteLine = NULL;
		}
		(*env)->ReleaseStringChars(env, text, units);
	}
	GlobalFree((HGLOBAL) copy);
	return why[0] ? (*env)->NewStringUTF(env, why) : NULL;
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

// The disk drives of this core have no text to tell of a repaired or refused image
JNI(jstring,driveNews)(JNIEnv *env, jclass cls, jint drive)
{
	return NULL;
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
