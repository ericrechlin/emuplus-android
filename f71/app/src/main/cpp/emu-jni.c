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

#include <jni.h>
#include <fcntl.h>
#include <stdio.h>
#include <android/asset_manager.h>
#include <android/asset_manager_jni.h>
#include <android/bitmap.h>
#include <malloc.h>

#include "pch.h"
#include "emu.h"
#include "io.h"
#include "kml.h"
#include "hpil.h"
#include "ops.h"
#include "win32-layer.h"
#include "android-portcfg.h"
#include "lif71.h"
#include "keys-taken.h"

extern AAssetManager * assetManager;
jobject mainActivity = NULL;
jobject bitmapMainScreen = NULL;
AndroidBitmapInfo androidBitmapInfo;
//RECT mainViewRectangleToUpdate = { 0, 0, 0, 0 };
enum DialogBoxMode currentDialogBoxMode;
LPBYTE pbyRomBackup = NULL;
enum ChooseKmlMode chooseCurrentKmlMode;
TCHAR szChosenCurrentKml[MAX_PATH];
TCHAR szKmlLog[10240];
TCHAR szKmlLogBackup[10240];
TCHAR szKmlTitle[10240];
BOOL securityExceptionOccured;
BOOL kmlFileNotFound = FALSE;
BOOL settingsPort2en;
BOOL settingsPort2wr;
BOOL soundAvailable = FALSE;
BOOL soundEnabled = FALSE;
BOOL serialPortSlowDown = FALSE;



extern void win32Init();

extern void draw();
extern BOOL buttonDown(int x, int y);
extern void buttonUp(int x, int y);
extern int touchDown(int x, int y);
extern void releaseButton(int button);
extern void keyDown(int virtKey);
extern void keyUp(int virtKey);


extern BOOL AndroidReloadBusy(void);
JavaVM *java_machine;
JNIEXPORT jint JNI_OnLoad(JavaVM *vm, void *reserved) {
    java_machine = vm;
    win32Init();
    return JNI_VERSION_1_6;
}

JNIEnv *getJNIEnvironment() {
    JNIEnv * jniEnv;
    jint ret;
    BOOL needDetach = FALSE;
    ret = (*java_machine)->GetEnv(java_machine, (void **) &jniEnv, JNI_VERSION_1_6);
    if (ret == JNI_EDETACHED) {
        // GetEnv: not attached
        ret = (*java_machine)->AttachCurrentThread(java_machine, &jniEnv, NULL);
        if (ret == JNI_OK) {
            needDetach = TRUE;
        }
    }
    return jniEnv;
}

int jniDetachCurrentThread() {
    jint ret = (*java_machine)->DetachCurrentThread(java_machine);
    return ret;
}

enum CALLBACK_TYPE {
    CALLBACK_TYPE_INVALIDATE = 0,
    CALLBACK_TYPE_WINDOW_RESIZE = 1
};

// https://stackoverflow.com/questions/9630134/jni-how-to-callback-from-c-or-c-to-java
int mainViewCallback(int type, int param1, int param2) {
    if (mainActivity) {
        JNIEnv *jniEnv = getJNIEnvironment();
        if(jniEnv) {
            jclass mainActivityClass = (*jniEnv)->GetObjectClass(jniEnv, mainActivity);
            if(mainActivityClass) {
	            jmethodID midStr = (*jniEnv)->GetMethodID(jniEnv, mainActivityClass, "updateCallback", "(III)I");
	            int result = (*jniEnv)->CallIntMethod(jniEnv, mainActivity, midStr, type, param1, param2);
                (*jniEnv)->DeleteLocalRef(jniEnv, mainActivityClass);
                //if(needDetach) ret = (*java_machine)->DetachCurrentThread(java_machine);
                return result;
            }
        }
    }
    return 0;
}

void mainViewUpdateCallback() {
//	if(!IsRectEmpty(&mainViewRectangleToUpdate)) {
//		int param1 = ((mainViewRectangleToUpdate.left & 0xFFFF) << 16) | (mainViewRectangleToUpdate.top & 0xFFFF);
//		int param2 = ((mainViewRectangleToUpdate.right & 0xFFFF) << 16) | (mainViewRectangleToUpdate.bottom & 0xFFFF);
//		mainViewCallback(CALLBACK_TYPE_INVALIDATE,
//		                 param1,
//		                 param2);
//		SetRectEmpty(&mainViewRectangleToUpdate);
//	} else
		mainViewCallback(CALLBACK_TYPE_INVALIDATE,
		                 0,
		                 0);
}

void mainViewResizeCallback(int x, int y) {
    mainViewCallback(CALLBACK_TYPE_WINDOW_RESIZE, x, y);

    JNIEnv * jniEnv;
    int ret = (*java_machine)->GetEnv(java_machine, (void **) &jniEnv, JNI_VERSION_1_6);
    if(jniEnv) {
        ret = AndroidBitmap_getInfo(jniEnv, bitmapMainScreen, &androidBitmapInfo);
        if (ret < 0) {
            LOGE("AndroidBitmap_getInfo() failed ! error=%d", ret);
        }
    }
}

// Must be called in the main thread
int openFileFromContentResolver(const TCHAR * fileURL, int writeAccess) {
    int result = -1;
    JNIEnv *jniEnv = getJNIEnvironment();
    if(jniEnv) {
        jclass mainActivityClass = (*jniEnv)->GetObjectClass(jniEnv, mainActivity);
        if(mainActivityClass) {
            jmethodID midStr = (*jniEnv)->GetMethodID(jniEnv, mainActivityClass, "openFileFromContentResolver", "(Ljava/lang/String;I)I");
            jstring utfFileURL = (*jniEnv)->NewStringUTF(jniEnv, fileURL);
            result = (*jniEnv)->CallIntMethod(jniEnv, mainActivity, midStr, utfFileURL, writeAccess);
            (*jniEnv)->DeleteLocalRef(jniEnv, mainActivityClass);
        }
    }
    return result;
}
int openFileInFolderFromContentResolver(const TCHAR * filename, const TCHAR * folderURL, int writeAccess) {
    int result = -1;
    JNIEnv *jniEnv = getJNIEnvironment();
    if(jniEnv) {
        jclass mainActivityClass = (*jniEnv)->GetObjectClass(jniEnv, mainActivity);
        if(mainActivityClass) {
            jmethodID midStr = (*jniEnv)->GetMethodID(jniEnv, mainActivityClass, "openFileInFolderFromContentResolver", "(Ljava/lang/String;Ljava/lang/String;I)I");
            jstring utfFilename = (*jniEnv)->NewStringUTF(jniEnv, filename);
            jstring utfFolderURL = (*jniEnv)->NewStringUTF(jniEnv, folderURL);
            result = (*jniEnv)->CallIntMethod(jniEnv, mainActivity, midStr, utfFilename, utfFolderURL, writeAccess);
            (*jniEnv)->DeleteLocalRef(jniEnv, mainActivityClass);
        }
    }
    return result;
}
int closeFileFromContentResolver(int fd) {
    int result = -1;
    JNIEnv *jniEnv = getJNIEnvironment();
    if(jniEnv) {
        jclass mainActivityClass = (*jniEnv)->GetObjectClass(jniEnv, mainActivity);
        if(mainActivityClass) {
            jmethodID midStr = (*jniEnv)->GetMethodID(jniEnv, mainActivityClass, "closeFileFromContentResolver", "(I)I");
            result = (*jniEnv)->CallIntMethod(jniEnv, mainActivity, midStr, fd);
            (*jniEnv)->DeleteLocalRef(jniEnv, mainActivityClass);
        }
    }
    return result;
}

int showAlert(const TCHAR * messageText, int flags) {
    JNIEnv *jniEnv = getJNIEnvironment();
    if(jniEnv) {
        jclass mainActivityClass = (*jniEnv)->GetObjectClass(jniEnv, mainActivity);
        if(mainActivityClass) {
            jmethodID midStr = (*jniEnv)->GetMethodID(jniEnv, mainActivityClass, "showAlert", "(Ljava/lang/String;)V");
            jstring messageUTF = (*jniEnv)->NewStringUTF(jniEnv, messageText);
            (*jniEnv)->CallVoidMethod(jniEnv, mainActivity, midStr, messageUTF);
            (*jniEnv)->DeleteLocalRef(jniEnv, mainActivityClass);
        }
    }
    return IDOK;
}

void sendMenuItemCommand(int menuItem) {
    JNIEnv *jniEnv = getJNIEnvironment();
    if(jniEnv) {
        jclass mainActivityClass = (*jniEnv)->GetObjectClass(jniEnv, mainActivity);
        if(mainActivityClass) {
            jmethodID midStr = (*jniEnv)->GetMethodID(jniEnv, mainActivityClass, "sendMenuItemCommand", "(I)V");
            (*jniEnv)->CallVoidMethod(jniEnv, mainActivity, midStr, menuItem);
            (*jniEnv)->DeleteLocalRef(jniEnv, mainActivityClass);
        }
    }
}

TCHAR lastKMLFilename[MAX_PATH];

BOOL getFirstKMLFilenameForType(BYTE chipsetType) {
	JNIEnv *jniEnv = getJNIEnvironment();
	if(jniEnv) {
		jclass mainActivityClass = (*jniEnv)->GetObjectClass(jniEnv, mainActivity);
		if(mainActivityClass) {
			jmethodID midStr = (*jniEnv)->GetMethodID(jniEnv, mainActivityClass, "getFirstKMLFilenameForType", "(C)I");
			int result = (*jniEnv)->CallIntMethod(jniEnv, mainActivity, midStr, (char)chipsetType);
			(*jniEnv)->DeleteLocalRef(jniEnv, mainActivityClass);
			return result ? TRUE : FALSE;
		}
	}
	return FALSE;
}


void clipboardCopyText(const TCHAR * text) {
    JNIEnv *jniEnv = getJNIEnvironment();
    if(jniEnv) {
        jclass mainActivityClass = (*jniEnv)->GetObjectClass(jniEnv, mainActivity);
        if(mainActivityClass) {
            jmethodID midStr = (*jniEnv)->GetMethodID(jniEnv, mainActivityClass, "clipboardCopyText", "(Ljava/lang/String;)V");
            jint length = _tcslen(text);
            unsigned short * utf16String =  malloc(2 * (length + 1));
            for (int i = 0; i <= length; ++i)
                utf16String[i] = ((unsigned char *)text)[i];
            jstring messageUTF = (*jniEnv)->NewString(jniEnv, utf16String, length);
            (*jniEnv)->CallVoidMethod(jniEnv, mainActivity, midStr, messageUTF);
            (*jniEnv)->DeleteLocalRef(jniEnv, mainActivityClass);
            free(utf16String);
        }
    }
}
const TCHAR * clipboardPasteText() {
    JNIEnv *jniEnv = getJNIEnvironment();
    if(jniEnv) {
        jclass mainActivityClass = (*jniEnv)->GetObjectClass(jniEnv, mainActivity);
        if(mainActivityClass) {
            jmethodID midStr = (*jniEnv)->GetMethodID(jniEnv, mainActivityClass, "clipboardPasteText", "()Ljava/lang/String;");
            jobject result = (*jniEnv)->CallObjectMethod(jniEnv, mainActivity, midStr);
            (*jniEnv)->DeleteLocalRef(jniEnv, mainActivityClass);
            if(result) {
                const jchar *strReturn = (*jniEnv)->GetStringChars(jniEnv, result, 0);
                jsize length = (*jniEnv)->GetStringLength(jniEnv, result);
                TCHAR * pasteText = (TCHAR *) GlobalAlloc(0, length + 2);
                // the characters of a Java string do not end with a zero: only the length of them is read
                for (int i = 0; strReturn && i < length; ++i)
                    pasteText[i] = strReturn[i] & 0xFF;
                pasteText[strReturn ? length : 0] = 0;
                if (strReturn) (*jniEnv)->ReleaseStringChars(jniEnv, result, strReturn);
                (*jniEnv)->DeleteLocalRef(jniEnv, result);
                return pasteText;
            }
        }
    }
    return NULL;
}

void performHapticFeedback() {
    JNIEnv *jniEnv = getJNIEnvironment();
    if(jniEnv) {
        jclass mainActivityClass = (*jniEnv)->GetObjectClass(jniEnv, mainActivity);
        if(mainActivityClass) {
            jmethodID midStr = (*jniEnv)->GetMethodID(jniEnv, mainActivityClass, "performHapticFeedback", "()V");
            (*jniEnv)->CallVoidMethod(jniEnv, mainActivity, midStr);
            (*jniEnv)->DeleteLocalRef(jniEnv, mainActivityClass);
        }
    }
}

void sendByteUdp(unsigned char byteSent) {
    JNIEnv *jniEnv = getJNIEnvironment();
    if(jniEnv) {
        jclass mainActivityClass = (*jniEnv)->GetObjectClass(jniEnv, mainActivity);
        if(mainActivityClass) {
            jmethodID midStr = (*jniEnv)->GetMethodID(jniEnv, mainActivityClass, "sendByteUdp", "(I)V");
            (*jniEnv)->CallVoidMethod(jniEnv, mainActivity, midStr, (int)byteSent);
            (*jniEnv)->DeleteLocalRef(jniEnv, mainActivityClass);
        }
    }
}

void setKMLIcon(int imageWidth, int imageHeight, LPBYTE buffer, int bufferSize) {
    JNIEnv *jniEnv = getJNIEnvironment();
    if(jniEnv) {
        jclass mainActivityClass = (*jniEnv)->GetObjectClass(jniEnv, mainActivity);
        if(mainActivityClass) {
            jmethodID midStr = (*jniEnv)->GetMethodID(jniEnv, mainActivityClass, "setKMLIcon", "(II[B)V");

            jbyteArray pixels = NULL;
            if(buffer) {
                pixels = (*jniEnv)->NewByteArray(jniEnv, bufferSize);
                (*jniEnv)->SetByteArrayRegion(jniEnv, pixels, 0, bufferSize, (jbyte *) buffer);
            }
            (*jniEnv)->CallVoidMethod(jniEnv, mainActivity, midStr, imageWidth, imageHeight, pixels);
            (*jniEnv)->DeleteLocalRef(jniEnv, mainActivityClass);
        }
    }
}

int openSerialPort(const TCHAR * serialPort) {
	int result = -1;
	JNIEnv *jniEnv = getJNIEnvironment();
	if(jniEnv) {
		jclass mainActivityClass = (*jniEnv)->GetObjectClass(jniEnv, mainActivity);
		if(mainActivityClass) {
			jmethodID midStr = (*jniEnv)->GetMethodID(jniEnv, mainActivityClass, "openSerialPort", "(Ljava/lang/String;)I");
			if (midStr == NULL) { (*jniEnv)->ExceptionClear(jniEnv); (*jniEnv)->DeleteLocalRef(jniEnv, mainActivityClass); return -1; } // Java side has no serial-port support
			jstring utfFileURL = (*jniEnv)->NewStringUTF(jniEnv, serialPort);
			result = (*jniEnv)->CallIntMethod(jniEnv, mainActivity, midStr, utfFileURL);
			(*jniEnv)->DeleteLocalRef(jniEnv, mainActivityClass);
		}
	}
	return result;
}

int closeSerialPort(int serialPortId) {
	int result = -1;
	JNIEnv *jniEnv = getJNIEnvironment();
	if(jniEnv) {
		jclass mainActivityClass = (*jniEnv)->GetObjectClass(jniEnv, mainActivity);
		if(mainActivityClass) {
			jmethodID midStr = (*jniEnv)->GetMethodID(jniEnv, mainActivityClass, "closeSerialPort", "(I)I");
			if (midStr == NULL) { (*jniEnv)->ExceptionClear(jniEnv); (*jniEnv)->DeleteLocalRef(jniEnv, mainActivityClass); return -1; } // Java side has no serial-port support
			result = (*jniEnv)->CallIntMethod(jniEnv, mainActivity, midStr, serialPortId);
			(*jniEnv)->DeleteLocalRef(jniEnv, mainActivityClass);
		}
	}
	return result;
}

int setSerialPortParameters(int serialPortId, int baudRate) {
	int result = -1;
	JNIEnv *jniEnv = getJNIEnvironment();
	if(jniEnv) {
		jclass mainActivityClass = (*jniEnv)->GetObjectClass(jniEnv, mainActivity);
		if(mainActivityClass) {
			jmethodID midStr = (*jniEnv)->GetMethodID(jniEnv, mainActivityClass, "setSerialPortParameters", "(II)I");
			if (midStr == NULL) { (*jniEnv)->ExceptionClear(jniEnv); (*jniEnv)->DeleteLocalRef(jniEnv, mainActivityClass); return -1; } // Java side has no serial-port support
			result = (*jniEnv)->CallIntMethod(jniEnv, mainActivity, midStr, serialPortId, baudRate);
			(*jniEnv)->DeleteLocalRef(jniEnv, mainActivityClass);
		}
	}
	return result;
}

int readSerialPort(int serialPortId, LPBYTE buffer, int nNumberOfBytesToRead) {
	int nNumberOfReadBytes = 0;
	JNIEnv *jniEnv = getJNIEnvironment();
	if(jniEnv && buffer && nNumberOfBytesToRead > 0) {
		jclass mainActivityClass = (*jniEnv)->GetObjectClass(jniEnv, mainActivity);
		if(mainActivityClass) {
			jmethodID midStr = (*jniEnv)->GetMethodID(jniEnv, mainActivityClass, "readSerialPort", "(II)[B");
			if (midStr == NULL) { (*jniEnv)->ExceptionClear(jniEnv); (*jniEnv)->DeleteLocalRef(jniEnv, mainActivityClass); return 0; } // Java side has no serial-port support
			jbyteArray readBytes = (jbyteArray)(*jniEnv)->CallObjectMethod(jniEnv, mainActivity, midStr, serialPortId, nNumberOfBytesToRead);
			nNumberOfReadBytes = (*jniEnv)->GetArrayLength(jniEnv, readBytes);
			jbyte* elements = (*jniEnv)->GetByteArrayElements(jniEnv, readBytes, NULL);
			if (elements) {
				for(int i = 0; i < nNumberOfReadBytes; i++)
					buffer[i] = elements[i];
				(*jniEnv)->ReleaseByteArrayElements(jniEnv, readBytes, elements, JNI_ABORT);
			}
			(*jniEnv)->DeleteLocalRef(jniEnv, mainActivityClass);
		}
	}
	return nNumberOfReadBytes;
}

int writeSerialPort(int serialPortId, LPBYTE buffer, int bufferSize) {
	int result = 0;
	JNIEnv *jniEnv = getJNIEnvironment();
	if(jniEnv) {
		jclass mainActivityClass = (*jniEnv)->GetObjectClass(jniEnv, mainActivity);
		if(mainActivityClass) {
			jmethodID midStr = (*jniEnv)->GetMethodID(jniEnv, mainActivityClass, "writeSerialPort", "(I[B)I");
			if (midStr == NULL) { (*jniEnv)->ExceptionClear(jniEnv); (*jniEnv)->DeleteLocalRef(jniEnv, mainActivityClass); return 0; } // Java side has no serial-port support

			jbyteArray javaBuffer = NULL;
			if(buffer) {
				javaBuffer = (*jniEnv)->NewByteArray(jniEnv, bufferSize);
				(*jniEnv)->SetByteArrayRegion(jniEnv, javaBuffer, 0, bufferSize, (jbyte *) buffer);
			}
			result = (*jniEnv)->CallIntMethod(jniEnv, mainActivity, midStr, serialPortId, javaBuffer);
			(*jniEnv)->DeleteLocalRef(jniEnv, mainActivityClass);
		}
	}
	return result;
}

int serialPortPurgeComm(int serialPortId, int dwFlags) {
	int result = 0;
	JNIEnv *jniEnv = getJNIEnvironment();
	if(jniEnv) {
		jclass mainActivityClass = (*jniEnv)->GetObjectClass(jniEnv, mainActivity);
		if(mainActivityClass) {
			jmethodID midStr = (*jniEnv)->GetMethodID(jniEnv, mainActivityClass, "serialPortPurgeComm", "(II)I");
			if (midStr == NULL) { (*jniEnv)->ExceptionClear(jniEnv); (*jniEnv)->DeleteLocalRef(jniEnv, mainActivityClass); return 0; } // Java side has no serial-port support
			result = (*jniEnv)->CallIntMethod(jniEnv, mainActivity, midStr, serialPortId, dwFlags);
			(*jniEnv)->DeleteLocalRef(jniEnv, mainActivityClass);
		}
	}
	return result;
}

int serialPortSetBreak(int serialPortId) {
	int result = 0;
	JNIEnv *jniEnv = getJNIEnvironment();
	if(jniEnv) {
		jclass mainActivityClass = (*jniEnv)->GetObjectClass(jniEnv, mainActivity);
		if(mainActivityClass) {
			jmethodID midStr = (*jniEnv)->GetMethodID(jniEnv, mainActivityClass, "serialPortSetBreak", "(I)I");
			if (midStr == NULL) { (*jniEnv)->ExceptionClear(jniEnv); (*jniEnv)->DeleteLocalRef(jniEnv, mainActivityClass); return 0; } // Java side has no serial-port support
			result = (*jniEnv)->CallIntMethod(jniEnv, mainActivity, midStr, serialPortId);
			(*jniEnv)->DeleteLocalRef(jniEnv, mainActivityClass);
		}
	}
	return result;
}

int serialPortClearBreak(int serialPortId) {
	int result = 0;
	JNIEnv *jniEnv = getJNIEnvironment();
	if(jniEnv) {
		jclass mainActivityClass = (*jniEnv)->GetObjectClass(jniEnv, mainActivity);
		if(mainActivityClass) {
			jmethodID midStr = (*jniEnv)->GetMethodID(jniEnv, mainActivityClass, "serialPortClearBreak", "(I)I");
			if (midStr == NULL) { (*jniEnv)->ExceptionClear(jniEnv); (*jniEnv)->DeleteLocalRef(jniEnv, mainActivityClass); return 0; } // Java side has no serial-port support
			result = (*jniEnv)->CallIntMethod(jniEnv, mainActivity, midStr, serialPortId);
			(*jniEnv)->DeleteLocalRef(jniEnv, mainActivityClass);
		}
	}
	return result;
}


JNIEXPORT void JNICALL Java_org_emulator_calculator_NativeLib_start(JNIEnv *env, jobject thisz, jobject assetMgr, jobject activity) {

    chooseCurrentKmlMode = ChooseKmlMode_UNKNOWN;
    szChosenCurrentKml[0] = '\0';

    // The activity that had the engine before is let go: every start kept one more activity,
    // with its views and pictures, alive for as long as the process lived. Its engine was
    // stopped before this start, so no thread of it still calls into that activity.
    jobject previousActivity = mainActivity;
    mainActivity = (*env)->NewGlobalRef(env, activity);
    if (previousActivity) (*env)->DeleteGlobalRef(env, previousActivity);

    assetManager = AAssetManager_fromJava(env, assetMgr);



    // OnCreate
    InitializeCriticalSection(&csGDILock);
    InitializeCriticalSection(&csLcdLock);
    InitializeCriticalSection(&csKeyLock);
    InitializeCriticalSection(&csTLock);
    InitializeCriticalSection(&csBitLock);
    InitializeCriticalSection(&csSlowLock);
    InitializeCriticalSection(&csDbgLock);





    DWORD dwThreadId;

    // read emulator settings
    GetCurrentDirectory(ARRAYSIZEOF(szCurrentDirectory),szCurrentDirectory);
    //ReadSettings();
    //bRomWriteable = FALSE;

    _tcscpy(szCurrentDirectory, "");
    _tcscpy(szEmuDirectory, "assets/calculators/");
//    _tcscpy(szRomDirectory, "assets/calculators/");
//    _tcscpy(szPort2Filename, "");

    // initialization
    QueryPerformanceFrequency(&lFreq);		// init high resolution counter
    //QueryPerformanceCounter(&lAppStart);



    hWnd = CreateWindow();
    //hWindowDC = CreateCompatibleDC(NULL);
    hWindowDC = GetDC(hWnd);


    // initialization
    ZeroMemory(psExtPortData,sizeof(psExtPortData)); // port data
    szCurrentKml[0] = 0;					// no KML file selected
    SetSpeed(bRealSpeed);					// set speed
	//MruInit(4);								// init MRU entries

    // create auto event handle
    hEventShutdn = CreateEvent(NULL,FALSE,FALSE,NULL);
    if (hEventShutdn == NULL)
    {
        AbortMessage(_T("Event creation failed."));
//		DestroyWindow(hWnd);
        return;
    }

    nState     = SM_RUN;					// init state must be <> nNextState
    nNextState = SM_INVALID;				// go into invalid state
    hThread = CreateThread(NULL, 0, (LPTHREAD_START_ROUTINE)&WorkerThread, NULL, CREATE_SUSPENDED, &dwThreadId);
    if (hThread == NULL)
    {
        CloseHandle(hEventShutdn);			// close event handle
        AbortMessage(_T("Thread creation failed."));
//		DestroyWindow(hWnd);
        return;
    }

    soundEnabled = soundAvailable = SoundOpen(uWaveDevId);					// open waveform-audio output device

    ResumeThread(hThread);					// start thread
    while (nState!=nNextState) Sleep(0);	// wait for thread initialized
}

JNIEXPORT void JNICALL Java_org_emulator_calculator_NativeLib_stop(JNIEnv *env, jobject thisz) {

    //if (hThread)
    SwitchToState(SM_RETURN);	// exit emulation thread

    ReleaseDC(hWnd, hWindowDC);
    DestroyWindow(hWnd);
	hWindowDC = NULL;						// hWindowDC isn't valid any more
	hWnd = NULL;

    DeleteCriticalSection(&csGDILock);
    DeleteCriticalSection(&csLcdLock);
    DeleteCriticalSection(&csKeyLock);
    DeleteCriticalSection(&csTLock);
    DeleteCriticalSection(&csBitLock);
    DeleteCriticalSection(&csSlowLock);
    DeleteCriticalSection(&csDbgLock);

    SoundClose();							// close waveform-audio output device
    soundEnabled = FALSE;

    if(bitmapMainScreen) {
        (*env)->DeleteGlobalRef(env, bitmapMainScreen);
        bitmapMainScreen = NULL;
    }
}


JNIEXPORT void JNICALL Java_org_emulator_calculator_NativeLib_changeBitmap(JNIEnv *env, jobject thisz, jobject bitmapMainScreen0) {

    if(bitmapMainScreen) {
        (*env)->DeleteGlobalRef(env, bitmapMainScreen);
        bitmapMainScreen = NULL;
    }

    bitmapMainScreen = (*env)->NewGlobalRef(env, bitmapMainScreen0);
    int ret = AndroidBitmap_getInfo(env, bitmapMainScreen, &androidBitmapInfo);
    if (ret < 0) {
        LOGE("AndroidBitmap_getInfo() failed ! error=%d", ret);
    }
}

JNIEXPORT void JNICALL Java_org_emulator_calculator_NativeLib_draw(JNIEnv *env, jobject thisz) {
    draw();
}
JNIEXPORT jboolean JNICALL Java_org_emulator_calculator_NativeLib_buttonDown(JNIEnv *env, jobject thisz, jint x, jint y) {
    if (AndroidReloadBusy()) return JNI_FALSE;
    return buttonDown(x, y) ? JNI_TRUE : JNI_FALSE;
}
JNIEXPORT void JNICALL Java_org_emulator_calculator_NativeLib_buttonUp(JNIEnv *env, jobject thisz, jint x, jint y) {
    if (AndroidReloadBusy()) return;
    buttonUp(x, y);
}
JNIEXPORT jint JNICALL Java_org_emulator_calculator_NativeLib_touchDown(JNIEnv *env, jobject thisz, jint x, jint y) {
    if (AndroidReloadBusy()) return -1;
    return touchDown(x, y);
}
extern int touchTarget(int x, int y);
JNIEXPORT jint JNICALL Java_org_emulator_calculator_NativeLib_touchTarget(JNIEnv *env, jobject thisz, jint x, jint y) {
    return AndroidReloadBusy() ? -1 : touchTarget(x, y);
}
JNIEXPORT void JNICALL Java_org_emulator_calculator_NativeLib_releaseButton(JNIEnv *env, jobject thisz, jint button) {
    if (AndroidReloadBusy()) return;
    releaseButton(button);
}
extern __thread BOOL bSyntheticKeyTap, bSyntheticKeyFailed;
extern __thread DWORD dwSyntheticKeyStarted;
JNIEXPORT jboolean JNICALL Java_org_emulator_calculator_NativeLib_keyTap(JNIEnv *env, jobject thisz, jint virtKey, jboolean shift) {
    if (AndroidReloadBusy()) return JNI_FALSE;
    // Keep each queued IME press/release pair in one UI turn. All input uses
    // the original 50 ms minimum, plus a bounded IME-only ROM scan wait.
    if (nState != SM_RUN || !bDocumentAvail) return JNI_FALSE;
    bSyntheticKeyTap=TRUE; bSyntheticKeyFailed=FALSE;
    dwSyntheticKeyStarted=timeGetTime();
    if (shift) keyDown(16);
    if (!bSyntheticKeyFailed) keyDown(virtKey);
    // ENTER can start a long-running BASIC/HP-IL command. Its release is
    // physical immediately; ROM need not rescan it before executing that command.
    if (virtKey==13) bSyntheticKeyTap=FALSE;
    keyUp(virtKey);
    if (shift) keyUp(16);
    bSyntheticKeyTap=FALSE;
    return bSyntheticKeyFailed ? JNI_FALSE : JNI_TRUE;
}
JNIEXPORT void JNICALL Java_org_emulator_calculator_NativeLib_keyDown(JNIEnv *env, jobject thisz, jint virtKey) {
    if (AndroidReloadBusy()) return;
    keyDown(virtKey);
}
JNIEXPORT void JNICALL Java_org_emulator_calculator_NativeLib_keyUp(JNIEnv *env, jobject thisz, jint virtKey) {
    if (AndroidReloadBusy()) return;
    keyUp(virtKey);
}
// A new calculator sets up its memory first and throws away the keys that go down meanwhile. It is ready when it
// sleeps for the first time, waiting for a key with "Memory Lost" in the display.
static BOOL bNewStarting = FALSE;
static DWORD dwNewStarted;
JNIEXPORT jboolean JNICALL Java_org_emulator_calculator_NativeLib_calculatorStarting(JNIEnv *env, jobject thisz) {
    if (bNewStarting && (!bDocumentAvail || (nState == SM_RUN && Chipset.Shutdn)
                         || timeGetTime() - dwNewStarted >= 10000))
        bNewStarting = FALSE;
    return bNewStarting ? JNI_TRUE : JNI_FALSE;
}
// Has the ROM taken the keyboard as it is now? The rule is in keys-taken.h.
extern BOOL bKeyDownLast;
extern DWORD dwKeyDownEntries;
JNIEXPORT jboolean JNICALL Java_org_emulator_calculator_NativeLib_keyboardTaken(JNIEnv *env, jobject thisz) {
    if (AndroidReloadBusy() || nState != SM_RUN || !bDocumentAvail || !KeyscnRom()) return JNI_TRUE;
    KeysScan scan = { Chipset.IR15X != 0, bKeyDownLast, dwKeyscnEntries != dwKeyDownEntries, KeyscnBusy(), Chipset.pc };
    BYTE saved[KEYS_TAKEN_COLUMNS];
    for (UINT col = 0; col < KEYS_TAKEN_COLUMNS; ++col) Npeek(&saved[col], 0x2f46f - col, 1);
    return KeysTaken(&scan, Chipset.Keyboard_Row, saved) ? JNI_TRUE : JNI_FALSE;
}
// Is the ROM on its way to take the keyboard? It is then in the wait for a steady keyboard before KEYSCN (from
// 00CF7) or in KEYSCN itself (to 010FE), which on a slow device can last long.
JNIEXPORT jboolean JNICALL Java_org_emulator_calculator_NativeLib_keyboardScanning(JNIEnv *env, jobject thisz) {
    if (AndroidReloadBusy() || nState != SM_RUN || !bDocumentAvail || Chipset.Shutdn) return JNI_FALSE;
    DWORD pc = Chipset.pc;
    return pc >= 0x00CF7 && pc < 0x010FE && KeyscnRom() ? JNI_TRUE : JNI_FALSE;
}


JNIEXPORT jboolean JNICALL Java_org_emulator_calculator_NativeLib_isDocumentAvailable(JNIEnv *env, jobject thisz) {
    return bDocumentAvail ? JNI_TRUE : JNI_FALSE;
}
JNIEXPORT jstring JNICALL Java_org_emulator_calculator_NativeLib_getCurrentFilename(JNIEnv *env, jobject thisz) {
    jstring result = (*env)->NewStringUTF(env, szCurrentFilename);
    return result;
}

JNIEXPORT jint JNICALL Java_org_emulator_calculator_NativeLib_getCurrentModel(JNIEnv *env, jobject thisz) {
    return cCurrentRomType;
}

JNIEXPORT jboolean JNICALL Java_org_emulator_calculator_NativeLib_isBackup(JNIEnv *env, jobject thisz) {
    return (jboolean) (bBackup ? JNI_TRUE : JNI_FALSE);
}

JNIEXPORT jstring JNICALL Java_org_emulator_calculator_NativeLib_getKMLLog(JNIEnv *env, jobject thisz) {
    jstring result = (*env)->NewStringUTF(env, szKmlLog);
    return result;
}

JNIEXPORT jstring JNICALL Java_org_emulator_calculator_NativeLib_getKMLTitle(JNIEnv *env, jobject thisz) {
    jstring result = (*env)->NewStringUTF(env, szKmlTitle);
    return result;
}

JNIEXPORT jstring JNICALL Java_org_emulator_calculator_NativeLib_getCurrentKml(JNIEnv *env, jobject thisz) {
	jstring result = (*env)->NewStringUTF(env, szCurrentKml);
	return result;
}

JNIEXPORT void JNICALL Java_org_emulator_calculator_NativeLib_setCurrentKml(JNIEnv *env, jobject thisz, jstring currentKml) {
	const char *currentKmlUTF8 = (*env)->GetStringUTFChars(env, currentKml, NULL);
	_tcscpy(szCurrentKml, currentKmlUTF8);
	(*env)->ReleaseStringUTFChars(env, currentKml, currentKmlUTF8);
}

JNIEXPORT jstring JNICALL Java_org_emulator_calculator_NativeLib_getEmuDirectory(JNIEnv *env, jobject thisz) {
	jstring result = (*env)->NewStringUTF(env, szEmuDirectory);
	return result;
}

JNIEXPORT void JNICALL Java_org_emulator_calculator_NativeLib_setEmuDirectory(JNIEnv *env, jobject thisz, jstring emuDirectory) {
	const char *emuDirectoryUTF8 = (*env)->GetStringUTFChars(env, emuDirectory, NULL);
	_tcscpy(szEmuDirectory, emuDirectoryUTF8);
	//_tcscpy(szRomDirectory, emuDirectoryUTF8);
	(*env)->ReleaseStringUTFChars(env, emuDirectory, emuDirectoryUTF8);
}

JNIEXPORT jboolean JNICALL Java_org_emulator_calculator_NativeLib_getPort1Plugged(JNIEnv *env, jobject thisz) {
    return (jboolean) FALSE; //((Chipset.cards_status & PORT1_PRESENT) != 0);
}

JNIEXPORT jboolean JNICALL Java_org_emulator_calculator_NativeLib_getPort1Writable(JNIEnv *env, jobject thisz) {
    return (jboolean) FALSE; //((Chipset.cards_status & PORT1_WRITE) != 0);
}

JNIEXPORT jboolean JNICALL Java_org_emulator_calculator_NativeLib_getSoundEnabled(JNIEnv *env, jobject thisz) {
    return (jboolean) soundAvailable;
}

JNIEXPORT jint JNICALL Java_org_emulator_calculator_NativeLib_getGlobalColor(JNIEnv *env, jobject thisz) {
    return (jint) dwTColor;
}

JNIEXPORT jint JNICALL Java_org_emulator_calculator_NativeLib_getMacroState(JNIEnv *env, jobject thisz) {
    return nMacroState;
}


extern void lif71_clear_snapshot(void);
// Raised with every New, Open, Close and Restore Backup: what was begun for one calculator does not go into another
static jint documentCount;

JNIEXPORT jint JNICALL Java_org_emulator_seventy_one_MainActivity_documentCount(JNIEnv *env, jclass cls) {
    (void) env; (void) cls;
    return documentCount;
}

JNIEXPORT jint JNICALL Java_org_emulator_calculator_NativeLib_onFileNew(JNIEnv *env, jobject thisz, jstring kmlFilename, jstring kmlFolder) {
    bNewStarting = FALSE;
    lif71_clear_snapshot();
    if (bDocumentAvail) SwitchToState(SM_INVALID);

    const char *filenameUTF8 = (*env)->GetStringUTFChars(env, kmlFilename, NULL);
    chooseCurrentKmlMode = ChooseKmlMode_FILE_NEW;
    _tcscpy(szChosenCurrentKml, filenameUTF8);
    (*env)->ReleaseStringUTFChars(env, kmlFilename, filenameUTF8);

	TCHAR * documentScheme = _T("document:");
	TCHAR * documentSchemeFound = _tcsstr(szChosenCurrentKml, documentScheme);
    if(kmlFolder) {
	    const char *kmlFolderUTF8 = (*env)->GetStringUTFChars(env, kmlFolder, NULL);
        // The folder URL is separated from the script filename and comes from the JSON settings in the state file.
	    _tcscpy(szEmuDirectory, kmlFolderUTF8);
	    //_tcscpy(szRomDirectory, kmlFolderUTF8);
	    (*env)->ReleaseStringUTFChars(env, kmlFolder, kmlFolderUTF8);
    } else if(documentSchemeFound) {
	    // Keep the compatibility by allowing to put the KML folder combined with the KML script filename with a document: scheme.
	    _tcscpy(szEmuDirectory, szChosenCurrentKml + _tcslen(documentScheme) * sizeof(TCHAR));
        TCHAR * filename = _tcschr(szEmuDirectory, _T('|'));
	    if(filename)
            *filename = _T('\0');
        //_tcscpy(szRomDirectory, szEmuDirectory);
    } else {
        _tcscpy(szEmuDirectory, "assets/calculators/");
        //_tcscpy(szRomDirectory, "assets/calculators/");
    }

    documentCount++;
    BOOL result = NewDocument();

    chooseCurrentKmlMode = ChooseKmlMode_UNKNOWN;

    if(result) {
        mainViewResizeCallback(nBackgroundW, nBackgroundH);
        draw();

        if (bStartupBackup) SaveBackup();        // make a RAM backup at startup

        dwNewStarted = timeGetTime();
        bNewStarting = pbyRom != NULL;
        if (pbyRom) SwitchToState(SM_RUN);
    }
    return result;
}
JNIEXPORT jint JNICALL Java_org_emulator_calculator_NativeLib_openStateFromFd(JNIEnv *env, jobject thisz, jstring stateFilename, jstring kmlFolder, jint fd) {
    const char *filename = (*env)->GetStringUTFChars(env, stateFilename, NULL);
    if (!filename) return FALSE;
    BOOL valid = strlen(filename) < sizeof(szBufferFilename);
    if (valid) _tcscpy(szBufferFilename, filename);
    (*env)->ReleaseStringUTFChars(env, stateFilename, filename);
    if (!valid) return FALSE;

    bNewStarting = FALSE;           // a file is ready at once
    lif71_clear_snapshot();
    if (bDocumentAvail) SwitchToState(SM_INVALID);

	chooseCurrentKmlMode = ChooseKmlMode_FILE_OPEN;
	if(kmlFolder) {
		const char *kmlFolderUTF8 = (*env)->GetStringUTFChars(env, kmlFolder, NULL);
		// The folder URL is separated from the script filename (not in the document: URL) and comes from the JSON settings in the state file.
		_tcscpy(szEmuDirectory, kmlFolderUTF8);
		//_tcscpy(szRomDirectory, kmlFolderUTF8);
		(*env)->ReleaseStringUTFChars(env, kmlFolder, kmlFolderUTF8);
		chooseCurrentKmlMode = ChooseKmlMode_FILE_OPEN_WITH_FOLDER;
	} else { //TODO asset folder does not exist with Emu42!!!
		// We are loading a KML script from the embedded asset folder inside the Android App.
		// We directly set the variable "szEmuDirectory"/"szRomDirectory" and "szCurrentAssetDirectory" with the KML folder
		// which contain the script and its dependencies like the includes, the images and the ROMs.
		//_tcscpy(szEmuDirectory, "assets/calculators/");
		//_tcscpy(szRomDirectory, "assets/calculators/");
	}

	kmlFileNotFound = FALSE;
    lastKMLFilename[0] = '\0';
    struct _HANDLE file = { .handleType = HANDLE_TYPE_FILE, .fileDescriptor = fd };
    securityExceptionOccured = FALSE;
    documentCount++;
    BOOL result = OpenDocument(szBufferFilename, &file);
    chooseCurrentKmlMode = ChooseKmlMode_UNKNOWN;
    mainViewResizeCallback(nBackgroundW, nBackgroundH);
    if(result) {
        if (pbyRom) SwitchToState(SM_RUN);
    }
    draw();
    if(securityExceptionOccured) {
        securityExceptionOccured = FALSE;
        result = -2;
    }
    if(kmlFileNotFound) {
	    kmlFileNotFound = FALSE;
	    result = -3;
    }
    return result;
}
JNIEXPORT jboolean JNICALL Java_org_emulator_calculator_NativeLib_isStateFdReadWrite(JNIEnv *env, jobject thisz, jint fd) {
    int flags = fcntl(fd, F_GETFL);
    return flags >= 0 && (flags & (O_ACCMODE | O_APPEND)) == O_RDWR ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL Java_org_emulator_calculator_NativeLib_writeStateToFd(JNIEnv *env, jobject thisz, jint fd) {
    if (!bDocumentAvail) return JNI_FALSE;

    struct _HANDLE file = { .handleType = HANDLE_TYPE_FILE, .fileDescriptor = fd };
    // Port Configuration can already have paused the CPU and dismounted its ports.
    UINT previous = SwitchToState(SM_INVALID);
    BOOL result = SaveDocumentToHandle(&file);
    SwitchToState(previous);
    return result ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL Java_org_emulator_calculator_NativeLib_canSaveStateAs(JNIEnv *env, jobject thisz, jstring name) {
    return bDocumentAvail && (*env)->GetStringUTFLength(env, name) < sizeof(szCurrentFilename);
}

JNIEXPORT void JNICALL Java_org_emulator_calculator_NativeLib_setSavedStateFilename(JNIEnv *env, jobject thisz, jstring name) {
    // The caller validates the length and commits the complete file before adopting its name.
    const char *filename = (*env)->GetStringUTFChars(env, name, NULL);
    if (!filename) return;
    _tcscpy(szCurrentFilename, filename);
    (*env)->ReleaseStringUTFChars(env, name, filename);
    SetWindowPathTitle(szCurrentFilename);
}

JNIEXPORT jint JNICALL Java_org_emulator_calculator_NativeLib_onFileClose(JNIEnv *env, jobject thisz) {
    lif71_clear_snapshot();
    if (bDocumentAvail)
    {
        SwitchToState(SM_INVALID);
        documentCount++;
        ResetDocument();
        SetWindowTitle(NULL);
        szKmlTitle[0] = '\0';
        mainViewResizeCallback(nBackgroundW, nBackgroundH);
        draw();
        return TRUE;
    }
    return FALSE;
}

JNIEXPORT void JNICALL Java_org_emulator_calculator_NativeLib_onViewCopy(JNIEnv *env, jobject thisz, jobject bitmapScreen) {

    AndroidBitmapInfo bitmapScreenInfo;
    int ret = AndroidBitmap_getInfo(env, bitmapScreen, &bitmapScreenInfo);
    if (ret < 0) {
        LOGE("AndroidBitmap_getInfo() failed ! error=%d", ret);
        return;
    }

    void * pixelsDestination;
    if ((ret = AndroidBitmap_lockPixels(env, bitmapScreen, &pixelsDestination)) < 0) {
        LOGE("AndroidBitmap_lockPixels() failed ! error=%d", ret);
    }

    INT nxSize, nySize;

    GetSizeLcdBitmap(&nxSize,&nySize); // get LCD size

    // DIB bitmap
    #define WIDTHBYTES(bits) (((bits) + 31) / 32 * 4)
    #define PALVERSION       0x300

    BITMAP bm;
    LPBITMAPINFOHEADER lpbi;
    PLOGPALETTE ppal;
    HBITMAP hBmp;
    HDC hBmpDC;
    HANDLE hClipObj;
    WORD wBits;
    DWORD dwLen, dwSizeImage;

    hBmp = CreateCompatibleBitmap(hLcdDC,nxSize,nySize);
    hBmpDC = CreateCompatibleDC(hLcdDC);
    hBmp = (HBITMAP) SelectObject(hBmpDC,hBmp);
    EnterCriticalSection(&csGDILock); // solving NT GDI problems
    {
        // copy display area
        BitBlt(hBmpDC,0,0,nxSize,nySize,hLcdDC,0,0,SRCCOPY);
        GdiFlush();
    }
    LeaveCriticalSection(&csGDILock);
    hBmp = (HBITMAP) SelectObject(hBmpDC,hBmp);

    // fill BITMAP structure for size information
    GetObject((HGDIOBJ) hBmp, sizeof(bm), &bm);

    wBits = bm.bmPlanes * bm.bmBitsPixel;
    // make sure bits per pixel is valid
    if (wBits <= 1)
        wBits = 1;
    else if (wBits <= 4)
        wBits = 4;
    else if (wBits <= 8)
        wBits = 8;
    else // if greater than 8-bit, force to 24-bit
        wBits = 24;

    dwSizeImage = WIDTHBYTES((DWORD)bm.bmWidth * wBits) * bm.bmHeight;

    // calculate memory size to store CF_DIB data
    dwLen = sizeof(BITMAPINFOHEADER) + dwSizeImage;
    if (wBits != 24)				// a 24 bitcount DIB has no color table
    {
        // add size for color table
        dwLen += (DWORD) (1 << wBits) * sizeof(RGBQUAD);
    }





    size_t strideSource = (size_t)(4 * ((hBmp->bitmapInfoHeader->biWidth * hBmp->bitmapInfoHeader->biBitCount + 31) / 32));
    size_t strideDestination = bitmapScreenInfo.stride;
    VOID * bitmapBitsSource = (VOID *)hBmp->bitmapBits;
    VOID * bitmapBitsDestination = pixelsDestination + (hBmp->bitmapInfoHeader->biHeight - 1) * strideDestination;
    for(int y = 0; y < hBmp->bitmapInfoHeader->biHeight; y++) {
        memcpy(bitmapBitsDestination, bitmapBitsSource, strideSource);
        bitmapBitsSource += strideSource;
        bitmapBitsDestination -= strideDestination;
    }


    DeleteDC(hBmpDC);
    DeleteObject(hBmp);
    #undef WIDTHBYTES
    #undef PALVERSION


    AndroidBitmap_unlockPixels(env, bitmapScreen);
}

JNIEXPORT void JNICALL Java_org_emulator_calculator_NativeLib_onStackCopy(JNIEnv *env, jobject thisz) {
    OnStackCopy();
}

JNIEXPORT void JNICALL Java_org_emulator_calculator_NativeLib_onStackPaste(JNIEnv *env, jobject thisz) {
    //TODO Memory leak -> No GlobalFree of the paste data!!!!
    OnStackPaste();
}

JNIEXPORT void JNICALL Java_org_emulator_calculator_NativeLib_onViewReset(JNIEnv *env, jobject thisz) {
    lif71_clear_snapshot();
    if (nState != SM_RUN)
        return;
    SwitchToState(SM_SLEEP);
    CpuReset();							// register setting after Cpu Reset
    SwitchToState(SM_RUN);
}

// The script in use is read again: the Large Screen makes its face anew for a
// choice of its menu, with the calculator as it is
// Slow part, on the thread of the caller (a worker, never the UI thread: the face of a large
// screen takes seconds to make). The calculator stays paused until AndroidReloadKmlEnd().
BOOL AndroidReloadKmlBegin(UINT *oldState) {
    *oldState = SwitchToState(SM_INVALID);
    chooseCurrentKmlMode = ChooseKmlMode_CHANGE_KML;
    BOOL ok = InitKML(szCurrentKml, FALSE);
    chooseCurrentKmlMode = ChooseKmlMode_UNKNOWN;
    return ok;
}

// Short part, on the UI thread: the view takes the new picture, the calculator goes on
void AndroidReloadKmlEnd(BOOL ok, UINT oldState) {
    if (ok) {
        mainViewResizeCallback(nBackgroundW, nBackgroundH);
        draw();
        if (pbyRom) SwitchToState(oldState == SM_RUN ? SM_RUN : oldState);
    } else {
        ResetDocument();
        SetWindowTitle(NULL);
    }
}

JNIEXPORT jint JNICALL Java_org_emulator_calculator_NativeLib_onViewScript(JNIEnv *env, jobject thisz, jstring kmlFilename, jstring kmlFolder) {

    TCHAR szKmlFile[MAX_PATH];
    SwitchToState(SM_INVALID);

    // make a copy of the current KML script file name
    lstrcpyn(szKmlFile,szCurrentKml,ARRAYSIZEOF(szKmlFile));

    const char * filenameUTF8 = (*env)->GetStringUTFChars(env, kmlFilename , NULL) ;
    _tcscpy(szCurrentKml, filenameUTF8);
    (*env)->ReleaseStringUTFChars(env, kmlFilename, filenameUTF8);

	if(kmlFolder) {
		const char * kmlFolderUTF8 = (*env)->GetStringUTFChars(env, kmlFolder, NULL);
		// The folder URL is separated from the script filename and comes from the JSON settings in the state file.
		_tcscpy(szEmuDirectory, kmlFolderUTF8);
		//_tcscpy(szRomDirectory, kmlFolderUTF8);
		(*env)->ReleaseStringUTFChars(env, kmlFolder, kmlFolderUTF8);
	} else {
		// We are loading a KML script from the embedded asset folder inside the Android App.
		// We directly set the variable "szEmuDirectory"/"szRomDirectory" and "szCurrentAssetDirectory" with the KML folder
		// which contain the script and its dependencies like the includes, the images and the ROMs.
		_tcscpy(szEmuDirectory, "assets/calculators/");
		//_tcscpy(szRomDirectory, "assets/calculators/");
	}

	chooseCurrentKmlMode = ChooseKmlMode_CHANGE_KML;

	BOOL bSucc = InitKML(szCurrentKml, FALSE);

    if(!bSucc) {
        // restore KML script file name
        lstrcpyn(szCurrentKml,szKmlFile,ARRAYSIZEOF(szCurrentKml));

        _tcsncpy(szKmlLogBackup, szKmlLog, sizeof(szKmlLog) / sizeof(TCHAR));

        // try to restore old KML script
        bSucc = InitKML(szCurrentKml, FALSE);

        _tcsncpy(szKmlLog, szKmlLogBackup, sizeof(szKmlLog) / sizeof(TCHAR));
    }
    chooseCurrentKmlMode = ChooseKmlMode_UNKNOWN;

    if(bSucc) {
        EnsureTerminalHpil();				// a Large Screen face brings the HP-IL interface it needs
        mainViewResizeCallback(nBackgroundW, nBackgroundH);
        draw();
        if (Chipset.wRomCrc != wRomCrc)		// ROM changed
        {
            CalcWarmstart();				// if calculator ROM enabled do
                                            // a warmstart else a coldstart

            Chipset.wRomCrc = wRomCrc;		// update current ROM fingerprint
        }
        if (pbyRom) SwitchToState(SM_RUN);	// continue emulation
    } else {
        ResetDocument();					// close document
        SetWindowTitle(NULL);
    }

    return bSucc;
}

JNIEXPORT void JNICALL Java_org_emulator_calculator_NativeLib_onBackupSave(JNIEnv *env, jobject thisz) {
    UINT nOldState;
    if (pbyRom == NULL) return;
    nOldState = SwitchToState(SM_INVALID);
    SaveBackup();
    SwitchToState(nOldState);
}

JNIEXPORT void JNICALL Java_org_emulator_calculator_NativeLib_onBackupRestore(JNIEnv *env, jobject thisz) {
    lif71_clear_snapshot();
    SwitchToState(SM_INVALID);
    documentCount++;
    RestoreBackup();
    if (pbyRom) SwitchToState(SM_RUN);
}

JNIEXPORT void JNICALL Java_org_emulator_calculator_NativeLib_onBackupDelete(JNIEnv *env, jobject thisz) {
    ResetBackup();
}

JNIEXPORT void JNICALL Java_org_emulator_calculator_NativeLib_onToolMacroNew(JNIEnv *env, jobject thisz, jstring filename) {
    const char *filenameUTF8 = (*env)->GetStringUTFChars(env, filename , NULL);
    _tcscpy(getSaveObjectFilenameResult, filenameUTF8);
    (*env)->ReleaseStringUTFChars(env, filename, filenameUTF8);
    currentDialogBoxMode = DialogBoxMode_SAVE_MACRO;
    OnToolMacroNew();
    getSaveObjectFilenameResult[0] = 0;
    currentDialogBoxMode = DialogBoxMode_UNKNOWN;
}

JNIEXPORT void JNICALL Java_org_emulator_calculator_NativeLib_onToolMacroPlay(JNIEnv *env, jobject thisz, jstring filename) {
    const char *filenameUTF8 = (*env)->GetStringUTFChars(env, filename , NULL);
    _tcscpy(getSaveObjectFilenameResult, filenameUTF8);
    (*env)->ReleaseStringUTFChars(env, filename, filenameUTF8);
    currentDialogBoxMode = DialogBoxMode_OPEN_MACRO;
    OnToolMacroPlay();
    getSaveObjectFilenameResult[0] = 0;
    currentDialogBoxMode = DialogBoxMode_UNKNOWN;
}

JNIEXPORT void JNICALL Java_org_emulator_calculator_NativeLib_onToolMacroStop(JNIEnv *env, jobject thisz) {
    OnToolMacroStop();
}


JNIEXPORT jboolean JNICALL Java_org_emulator_calculator_NativeLib_onLoadFlashROM(JNIEnv *env, jobject thisz, jstring filename) {
	return JNI_FALSE;
}

JNIEXPORT void JNICALL Java_org_emulator_calculator_NativeLib_setConfiguration(JNIEnv *env, jobject thisz, jstring key, jint isDynamic, jint intValue1, jint intValue2, jstring stringValue) {
    const char *configKey = (*env)->GetStringUTFChars(env, key, NULL) ;
    const char *configStringValue = stringValue ? (*env)->GetStringUTFChars(env, stringValue, NULL) : NULL;

	//LOGE("NativeLib_setConfiguration(%s, %d, %d, %s)", configKey, intValue1, intValue2, configStringValue);

	bAutoSave = FALSE;
    bAutoSaveOnExit = FALSE;
    //bLoadObjectWarning = FALSE;
    bAlwaysDisplayLog = TRUE;

    if(_tcscmp(_T("settings_realspeed"), configKey) == 0) {
        bRealSpeed = (BOOL) intValue1;
        SetSpeed(bRealSpeed);			// set speed
    } else if(_tcscmp(_T("settings_sound_volume"), configKey) == 0) {
        dwWaveVol = (DWORD)intValue1;
        if(soundEnabled && intValue1 == 0) {
            SoundClose();
            soundEnabled = FALSE;
        } else if(!soundEnabled && intValue1 > 0) {
            SoundOpen(uWaveDevId);
            soundEnabled = TRUE;
        }
    } else if(_tcscmp(_T("settings_macro"), configKey) == 0) {
        bMacroRealSpeed = (BOOL)intValue1;
        nMacroTimeout = 500 - intValue2;
    } else if(_tcscmp(_T("settings_serial_slowdown"), configKey) == 0) {
        serialPortSlowDown = (BOOL)intValue1;		// slow down the serial interface to real speed
    } else if(_tcscmp(_T("settings_hpil_real_devices"), configKey) == 0) {
        bHpilRealDevices = (BOOL)intValue1;			// real IL hardware connected over a Pil-Box
    } else if(_tcscmp(_T("settings_hpil_enable_rfc"), configKey) == 0) {
        bEnableRFC = (BOOL)intValue1;				// send a RFC frame behind a CMD frame
    } else if(_tcscmp(_T("settings_hpil_loop_timeout"), configKey) == 0) {
        dwHpilLoopTimeout = (DWORD)intValue1;		// in ms, applied when the HP-IL module is (re)mounted
    } else if(_tcscmp(_T("settings_hpil_connect_timeout"), configKey) == 0) {
        dwHpilConnectTimeout = (DWORD)intValue1;	// in us, 0xFFFFFFFF = blocking connect
    }

    if(configKey)
        (*env)->ReleaseStringUTFChars(env, key, configKey);
    if(configStringValue)
        (*env)->ReleaseStringUTFChars(env, stringValue, configStringValue);
}

JNIEXPORT jboolean JNICALL Java_org_emulator_calculator_NativeLib_isPortExtensionPossible(JNIEnv *env, jobject thisz) {
    return (cCurrentRomType=='S' || cCurrentRomType=='G' || cCurrentRomType==0 ? JNI_TRUE : JNI_FALSE);
}

JNIEXPORT jint JNICALL Java_org_emulator_calculator_NativeLib_getState(JNIEnv *env, jobject thisz) {
    return nState;
}

JNIEXPORT jint JNICALL Java_org_emulator_calculator_NativeLib_getScreenPositionX(JNIEnv *env, jobject thisz) {
    return nLcdX - nBackgroundX;
}
JNIEXPORT jint JNICALL Java_org_emulator_calculator_NativeLib_getScreenPositionY(JNIEnv *env, jobject thisz) {
    return nLcdY - nBackgroundY;
}
JNIEXPORT jint JNICALL Java_org_emulator_calculator_NativeLib_getScreenWidth(JNIEnv *env, jobject thisz) {
    INT nxSize,nySize;
    GetSizeLcdBitmap(&nxSize,&nySize);	// get LCD size
    return nxSize; //*nLcdZoom;
}
JNIEXPORT jint JNICALL Java_org_emulator_calculator_NativeLib_getScreenHeight(JNIEnv *env, jobject thisz) {
    INT nxSize,nySize;
    GetSizeLcdBitmap(&nxSize,&nySize);	// get LCD size
    return nySize; //*nLcdZoom;
}
JNIEXPORT jint JNICALL Java_org_emulator_calculator_NativeLib_getScreenWidthNative(JNIEnv *env, jobject thisz) {
	INT nxSize,nySize;
	GetSizeLcdBitmap(&nxSize,&nySize);	// get LCD size
	return nLcdZoom > 0 ? nxSize / nLcdZoom : 0;	// no zoom while a script is being replaced
}
JNIEXPORT jint JNICALL Java_org_emulator_calculator_NativeLib_getScreenHeightNative(JNIEnv *env, jobject thisz) {
	INT nxSize,nySize;
	GetSizeLcdBitmap(&nxSize,&nySize);	// get LCD size
	// with Zoomxy the dot height (nLcdyZoom) differs from its width: the
	// native pixel grid is x / nLcdZoom wide and y / nLcdyZoom tall. Before
	// the LCD bitmap exists nLcdyZoom is still unset ((UINT) -1), so fall
	// back to the square Zoom behaviour there.
	UINT zoomY = nLcdyZoom != (UINT) -1 ? nLcdyZoom : nLcdZoom;
	return zoomY > 0 ? nySize / zoomY : 0;	// no zoom while a script is being replaced
}
JNIEXPORT jint JNICALL Java_org_emulator_calculator_NativeLib_getLCDBackgroundColor(JNIEnv *env, jobject thisz) {
	if (hMainDC) {
		COLORREF brushColor = GetPixel(hMainDC, nLcdX, nLcdY);
		return ((brushColor & 0xFF0000) >> 16) | ((brushColor & 0xFF) << 16) | (brushColor & 0xFF00);
	}
	return -1;
}

JNIEXPORT void JNICALL Java_org_emulator_calculator_NativeLib_commEvent(JNIEnv *env, jclass clazz, jint commId, jint eventMask) {
	commEvent(commId, eventMask);
}

JNIEXPORT void JNICALL Java_org_emulator_seventy_one_PortSettingsFragment_loadCurrPortConfig(JNIEnv *env, jobject thisz) {
    LoadCurrPortConfig();
}

JNIEXPORT void JNICALL Java_org_emulator_seventy_one_PortSettingsFragment_saveCurrPortConfig(JNIEnv *env, jobject thisz) {
    SaveCurrPortConfig();
}

JNIEXPORT void JNICALL Java_org_emulator_seventy_one_PortSettingsFragment_cleanup(JNIEnv *env, jobject thisz) {
    Cleanup();
}




enum PORT_DATA_TYPE {
    PORT_DATA_INDEX = 0,
    PORT_DATA_APPLY,
    PORT_DATA_TYPE,
    PORT_DATA_BASE,
    PORT_DATA_SIZE,
    PORT_DATA_CHIPS,
    PORT_DATA_DATA,
    PORT_DATA_FILENAME,
    PORT_DATA_ADDR_OUT,
    PORT_DATA_PORT_OUT,
    PORT_DATA_PORT_IN,
    PORT_DATA_TCP_ADDR_OUT,
    PORT_DATA_TCP_PORT_OUT,
    PORT_DATA_TCP_PORT_IN,
    PORT_DATA_NEXT_INDEX,
    PORT_DATA_EXIST,
    PORT_DATA_IRAMSIG
};

extern PPORTCFG psPortCfg[];
PPORTCFG *CfgModule(UINT nPort);
VOID DelPort(UINT nPort);
VOID DelPortCfg(UINT nPort);

JNIEXPORT jint JNICALL Java_org_emulator_seventy_one_PortSettingsFragment_editPortConfigStart(JNIEnv *env, jobject thisz) {
    UINT nOldState = SwitchToState(SM_INVALID);

    DismountPorts();						// dismount the ports
    return nOldState;
}

JNIEXPORT void JNICALL Java_org_emulator_seventy_one_PortSettingsFragment_editPortConfigEnd(JNIEnv *env, jobject thisz, jint nOldState) {
    MountPorts();							// remount the ports

    SwitchToState(nOldState);
}

// Is the HP-71B off, so that its modules can change? 0: on (display on);
// 1: display off, but the CPU still runs its power-down code; 2: off and
// asleep (SHUTDN). Save switches it off and waits for 2, as emu-web's Apply.
JNIEXPORT jint JNICALL Java_org_emulator_seventy_one_PortSettingsFragment_calculatorOffState(JNIEnv *env, jclass clazz) {
    if ((Chipset.dd[MASTER].IORam[DD1CTL & 0xFF] & DON) != 0)
        return 0;
    return Chipset.Shutdn ? 2 : 1;
}

// Presses or lifts a key of the first row of the HP-71B, whatever keys the KML script names.
JNIEXPORT void JNICALL Java_org_emulator_seventy_one_PortSettingsFragment_calculatorKey(JNIEnv *env, jclass clazz, jint column, jboolean down) {
    if (AndroidReloadBusy()) return;
    KeyboardEvent(down, 0, (UINT) column);
}

JNIEXPORT jint JNICALL Java_org_emulator_seventy_one_PortSettingsFragment_getPortCfgModuleIndex(JNIEnv *env, jobject thisz, jint port) {
    PPORTCFG psCfg = psPortCfg[port];
    if(!psCfg)
        return -1;
    int currentPortIndex = 0;
    while(psCfg->pNext) {
        if (psCfg->bApply == FALSE)		// module not applied
            break;
        currentPortIndex++;
        psCfg = psCfg->pNext;
    }
    return currentPortIndex;
}

PPORTCFG getPortCfg(int port, int portIndex) {
    PPORTCFG psCfg = psPortCfg[port];
    if(!psCfg)
        return NULL;
    int currentPortIndex = 0;
    while(currentPortIndex != portIndex && psCfg->pNext) {
        currentPortIndex++;
        psCfg = psCfg->pNext;
    }
    if(currentPortIndex == portIndex)
        return psCfg;
    return NULL;
}

JNIEXPORT jint JNICALL Java_org_emulator_seventy_one_PortSettingsFragment_getPortCfgInteger(JNIEnv *env, jobject thisz, jint port, jint portIndex, jint portDataType) {
//    PPORTCFG psCfg = psPortCfg[port];
//    if(!psCfg)
//        return -1;
//    int currentPortIndex = 0;
//    while(currentPortIndex != portIndex && psCfg->pNext) {
//        currentPortIndex++;
//        psCfg = psCfg->pNext;
//    }
//    if(currentPortIndex == portIndex) {
    PPORTCFG psCfg = getPortCfg(port, portIndex);
    if(psCfg) {
        switch (portDataType) {
            case PORT_DATA_INDEX:
                // Logical index. May not be linear.
                return psCfg->nIndex;
            case PORT_DATA_APPLY:
                return psCfg->bApply;
            case PORT_DATA_TYPE:
                return psCfg->nType;
            case PORT_DATA_BASE:
                return psCfg->dwBase;
            case PORT_DATA_SIZE:
                return psCfg->dwSize;
            case PORT_DATA_CHIPS:
                return psCfg->dwChips;
//            case PORT_DATA_DATA:
//                return psCfg->pbyData;
            case PORT_DATA_PORT_OUT:
                return psCfg->wPortOut;
            case PORT_DATA_PORT_IN:
                return psCfg->wPortIn;
            case PORT_DATA_TCP_PORT_OUT:
                return psCfg->psTcp ? psCfg->psTcp->wPortOut : -1;
            case PORT_DATA_TCP_PORT_IN:
                return psCfg->psTcp ? psCfg->psTcp->wPortIn : -1;
            case PORT_DATA_NEXT_INDEX:
                if(psCfg->pNext)
                    return portIndex + 1;
                else
                    return -1;
            case PORT_DATA_EXIST:
                return TRUE;
            case PORT_DATA_IRAMSIG:
                // RAM with data
                // independent RAM signature?
                return psCfg->nType == TYPE_RAM && psCfg->pbyData != NULL && psCfg->dwSize >= 8 && Npack(psCfg->pbyData,8) == IRAMSIG;
            default:
                ;
        }
    }

    return -1;
}

JNIEXPORT jstring JNICALL Java_org_emulator_seventy_one_PortSettingsFragment_getPortCfgString(JNIEnv *env, jobject thisz, jint port, jint portIndex, jint portDataType) {
//    PPORTCFG psCfg = psPortCfg[port];
//    int currentPortIndex = 0;
//    while(currentPortIndex != portIndex && psCfg->pNext) {
//        currentPortIndex++;
//        psCfg = psCfg->pNext;
//    }
//    if(currentPortIndex == portIndex) {
    PPORTCFG psCfg = getPortCfg(port, portIndex);
    if(psCfg) {
        switch (portDataType) {
            case PORT_DATA_FILENAME:
                return (*env)->NewStringUTF(env, psCfg->szFileName);
            case PORT_DATA_ADDR_OUT:
                if(psCfg->lpszAddrOut == NULL) return NULL;
                return (*env)->NewStringUTF(env, psCfg->lpszAddrOut);
            case PORT_DATA_TCP_ADDR_OUT:
                if(psCfg->psTcp == NULL || psCfg->psTcp->lpszAddrOut == NULL) return NULL;
                return (*env)->NewStringUTF(env, psCfg->psTcp->lpszAddrOut);
            default:
                ;
        }
    }

    return NULL;
}


JNIEXPORT jboolean JNICALL Java_org_emulator_seventy_one_PortSettingsFragment_setPortCfgInteger(JNIEnv *env, jobject thisz, jint port, jint portIndex, jint portDataType, jint value) {
//    PPORTCFG psCfg = psPortCfg[port];
//    int currentPortIndex = 0;
//    while(currentPortIndex != portIndex && psCfg->pNext) {
//        currentPortIndex++;
//        psCfg = psCfg->pNext;
//    }
//    if(currentPortIndex == portIndex) {
    PPORTCFG psCfg = getPortCfg(port, portIndex);
    if(psCfg) {
        switch (portDataType) {
            case PORT_DATA_INDEX:
                // Logical index. May not be linear.
                psCfg->nIndex = (UINT)value;
                return JNI_TRUE;
            case PORT_DATA_APPLY:
                psCfg->bApply = value;
                return JNI_TRUE;
            case PORT_DATA_TYPE:
                psCfg->nType = (UINT)value;
                return JNI_TRUE;
            case PORT_DATA_BASE:
                psCfg->dwBase = (DWORD)value;
                return JNI_TRUE;
            case PORT_DATA_SIZE:
                psCfg->dwSize = (DWORD)value;
                return JNI_TRUE;
            case PORT_DATA_CHIPS:
                psCfg->dwChips = (DWORD)value;
                return JNI_TRUE;
//            case PORT_DATA_DATA:
//                psCfg->pbyData = value;
//                return JNI_TRUE;
//            case PORT_DATA_FILENAME:
//                psCfg->szFileName = value;
//                return JNI_TRUE;
//            case PORT_DATA_ADDR_OUT:
//                psCfg->lpszAddrOut = value;
//                return JNI_TRUE;
            case PORT_DATA_PORT_OUT:
                psCfg->wPortOut = (WORD)value;
                return JNI_TRUE;
            case PORT_DATA_PORT_IN:
                psCfg->wPortIn = (WORD)value;
                return JNI_TRUE;
//            case PORT_DATA_TCP_ADDR_OUT:
//                psCfg->psTcp->lpszAddrOut = value;
//                return JNI_TRUE;
            case PORT_DATA_TCP_PORT_OUT:
                if(psCfg->psTcp == NULL) return JNI_FALSE;
                psCfg->psTcp->wPortOut = (WORD)value;
                return JNI_TRUE;
            case PORT_DATA_TCP_PORT_IN:
                if(psCfg->psTcp == NULL) return JNI_FALSE;
                psCfg->psTcp->wPortIn = (WORD)value;
                return JNI_TRUE;
//            case PORT_DATA_NEXT_INDEX:
//                return currentPortIndex + 1;
            default:
                ;
        }
    }
    return JNI_FALSE;
}
JNIEXPORT jboolean JNICALL Java_org_emulator_seventy_one_PortSettingsFragment_setPortCfgString(JNIEnv *env, jobject thisz, jint port, jint portIndex, jint portDataType, jstring value) {
//    PPORTCFG psCfg = psPortCfg[port];
//    int currentPortIndex = 0;
//    while(currentPortIndex != portIndex && psCfg->pNext) {
//        currentPortIndex++;
//        psCfg = psCfg->pNext;
//    }
//    if(currentPortIndex == portIndex) {
    PPORTCFG psCfg = getPortCfg(port, portIndex);
    if(psCfg) {
        const char *valueUTF8 = value ? (*env)->GetStringUTFChars(env, value, NULL) : NULL;
        //_tcscpy(szBufferFilename, valueUTF8);
        BOOL result = FALSE;
        switch (portDataType) {
            case PORT_DATA_FILENAME:
                if (value)
                    _tcsncpy(psCfg->szFileName, valueUTF8, MAX_PATH);
                else
                    psCfg->szFileName[0] = 0;
                result = TRUE;
                break;
            case PORT_DATA_ADDR_OUT:
                if (psCfg->lpszAddrOut)
                    free(psCfg->lpszAddrOut);
                if (value) {
                    int length = strlen(valueUTF8) + 2;
                    psCfg->lpszAddrOut = malloc(length);
                    _tcsncpy(psCfg->lpszAddrOut, valueUTF8, length);
                } else
                    psCfg->lpszAddrOut = NULL;
                result = TRUE;
                break;
//            case PORT_DATA_TCP_ADDR_OUT: // Readonly!
//                psCfg->psTcp->lpszAddrOut = value;
//                result = TRUE;
//                break;
            default:
                ;
        }
        if(value)
            (*env)->ReleaseStringUTFChars(env, value, valueUTF8);
        if(result)
            return JNI_TRUE;
    }
    return JNI_FALSE;
}
JNIEXPORT jboolean JNICALL Java_org_emulator_seventy_one_PortSettingsFragment_setPortCfgBytes(JNIEnv *env, jobject thisz, jint port, jint portIndex, jint portDataType, jbyteArray value) {
//    PPORTCFG psCfg = psPortCfg[port];
//    int currentPortIndex = 0;
//    while(currentPortIndex != portIndex && psCfg->pNext) {
//        currentPortIndex++;
//        psCfg = psCfg->pNext;
//    }
//    if(currentPortIndex == portIndex) {
    PPORTCFG psCfg = getPortCfg(port, portIndex);
    if(psCfg) {
        switch (portDataType) {
            case PORT_DATA_DATA: {
                jsize len = (*env)->GetArrayLength(env, value);
                jboolean isCopy = JNI_FALSE;
                jbyte *javaBytes = (*env)->GetByteArrayElements(env, value, &isCopy);
                if (psCfg->pbyData)
                    free(psCfg->pbyData);
                psCfg->pbyData = malloc(len);
                memcpy(psCfg->pbyData, javaBytes, len);
                (*env)->ReleaseByteArrayElements(env, value, javaBytes, 0);
                return JNI_TRUE;
            }
            default:
                ;
        }
    }
    return JNI_FALSE;
}
JNIEXPORT void JNICALL Java_org_emulator_seventy_one_PortSettingsFragment_setPortChanged(JNIEnv *env, jobject thisz, jint port, jint changed) {
    bChanged[port] = changed;
}

JNIEXPORT void JNICALL Java_org_emulator_seventy_one_PortSettingsFragment_addNewPort(JNIEnv *env, jobject thisz, jint nActPort, jint nItem) {
    PPORTCFG *ppsCfg;
    ppsCfg = &psPortCfg[nActPort];	// root of module
    {
        INT nIndex;				// nItem is the selected-position parameter, do not shadow it

        // something selected
        if (nItem != -1)
        {
            PPORTCFG psCfgIns;

            // goto selected entry in the queue
            for (nIndex = 0; nIndex < nItem && *ppsCfg != NULL; ++nIndex)
            {
                ppsCfg = &(*ppsCfg)->pNext;
            }

            // allocate memory for new module definition and insert it at position
            psCfgIns = (PPORTCFG) calloc(1,sizeof(*psPortCfg[0]));
            psCfgIns->pNext = *ppsCfg;
            *ppsCfg = psCfgIns;
        }
        else						// nothing selected
        {
            // goto last entry in the queue
            while (*ppsCfg != NULL)
            {
                ppsCfg = &(*ppsCfg)->pNext;
            }

            // allocate memory for new module definition and add it at last position
            *ppsCfg = (PPORTCFG) calloc(1,sizeof(*psPortCfg[0]));
        }

        // new module
        (*ppsCfg)->nIndex = (UINT) -1;
    }

    // default 32KB RAM with 1LQ4 interface chip
    (*ppsCfg)->nType   = TYPE_RAM;
    (*ppsCfg)->dwSize  = 32 * 2048;
    (*ppsCfg)->dwChips = 1;
    (*ppsCfg)->dwBase  = 0x00000;
}

JNIEXPORT void JNICALL Java_org_emulator_seventy_one_PortSettingsFragment_configModuleAbort(JNIEnv *env, jobject thisz, jint nActPort) {
    DelPortCfg(nActPort);		// delete the not applied module
}

JNIEXPORT void JNICALL Java_org_emulator_seventy_one_PortSettingsFragment_configModuleDelete(JNIEnv *env, jobject thisz, jint nActPort, jint nItemSelectedModule) {
    INT nItem,nIndex;

    _ASSERT(nActPort < ARRAYSIZEOF(bChanged));
    bChanged[nActPort] = TRUE;

    // something selected
    if ((nItem = nItemSelectedModule) != -1 /*LB_ERR*/)
    {
        // root of module
        PPORTCFG *ppsCfg = &psPortCfg[nActPort];

        // goto selected entry in the queue
        for (nIndex = 0; nIndex < nItem && *ppsCfg != NULL; ++nIndex)
        {
            ppsCfg = &(*ppsCfg)->pNext;
        }

        if (*ppsCfg != NULL)
        {
            // mark entry as not applied that DelPortCfg() can delete it
            (*ppsCfg)->bApply = FALSE;
            DelPortCfg(nActPort); // delete the not applied module
        }
    }
    else						// nothing selected
    {
        DelPort(nActPort);		// delete port data
    }
}

JNIEXPORT void JNICALL Java_org_emulator_seventy_one_PortSettingsFragment_deleteNotAppliedModule(JNIEnv *env, jobject thisz, jint nActPort) {
    if (psPortCfg[nActPort] != NULL)
    {
        if ((*CfgModule(nActPort))->bApply == FALSE)
        {
            // delete the not applied module
            DelPortCfg(nActPort);
        }
    }
}

JNIEXPORT jboolean JNICALL Java_org_emulator_seventy_one_PortSettingsFragment_applyPort(JNIEnv *env, jobject thisz, jint nPort,
        jint portDataType, jstring portDataFilename, jint portDataSize, jint portDataHardAddr, jint portDataChips) {

    PPORTCFG psCfg;
    DWORD    dwChipSize;
    BOOL     bSucc;
    INT      i;

    _ASSERT(nPort < ARRAYSIZEOF(psPortCfg));
    _ASSERT(psPortCfg[nPort] != NULL);

    psCfg = *CfgModule(nPort);				// module in queue to configure

    if (portDataType < TYPE_RAM || portDataType > TYPE_HPIL) return JNI_FALSE;
    LPBYTE image = NULL;
    psCfg->nType = (UINT)portDataType;
    psCfg->dwBase = portDataType == TYPE_HRD ? portDataHardAddr : 0;

    const char *path = (*env)->GetStringUTFChars(env, portDataFilename, NULL);
    if (!path) return JNI_FALSE;
    size_t length = strlen(path);
    if (length < sizeof(psCfg->szFileName)) memcpy(psCfg->szFileName, path, length + 1);
    (*env)->ReleaseStringUTFChars(env, portDataFilename, path);
    if (length >= sizeof(psCfg->szFileName)) return JNI_FALSE;

    // Read once. The picker may no longer be available when Save runs, and
    // a second read could return a different image than the one validated.
    if (psCfg->nType == TYPE_RAM && !length) {
        dwChipSize = portDataSize;
        bSucc = portDataSize > 0;
    } else {
        bSucc = MapFile(psCfg->szFileName, &image, &dwChipSize);
        if (bSucc && psCfg->nType == TYPE_RAM)
            bSucc = dwChipSize >= 8 && Npack(image, 8) == IRAMSIG;
    }

    // no. of chips combobox
    //if ((i = (INT) SendDlgItemMessage(hDlg,IDC_CFG_CHIPS,CB_GETCURSEL,0,0)) == CB_ERR)
    if ((i = portDataChips) == -1)
        i = 0;								// no one selected, choose "Auto"

    if (bSucc && i == 0)					// "Auto"
    {
        DWORD dwSize;

        switch (psCfg->nType)
        {
            case TYPE_RAM:
                // can be build out of 32KB chips
                dwSize = ((dwChipSize % (32 * 2048)) == 0)
                         ? (32 * 2048)			// use 32KB chips
                         : ( 1 * 2048);			// use 1KB chips

                if (dwChipSize < dwSize)		// 512 Byte Memory
                    dwSize = dwChipSize;
                break;
            case TYPE_HRD:
            case TYPE_ROM:
            case TYPE_HPIL:
                // can be build out of 16KB chips
                dwSize = ((dwChipSize % (16 * 2048)) == 0)
                         ? (16 * 2048)			// use 16KB chips
                         : dwChipSize;			// use a single chip
                break;
            default:
                _ASSERT(FALSE);
                dwSize = 1;
        }

        i = dwChipSize / dwSize;			// calculate no. of chips
    }

    psCfg->dwChips = i;						// set no. of chips

    if (bSucc)								// check size vs. no. of chips
    {
        DWORD dwSingleSize;

        // check if the overall size is a multiple of a chip size
        bSucc = (dwChipSize % psCfg->dwChips) == 0;

        // check if the single chip has a power of 2 size
        VERIFY((dwSingleSize = dwChipSize / psCfg->dwChips));
        bSucc = bSucc && dwSingleSize != 0 && (dwSingleSize & (dwSingleSize - 1)) == 0;

        if (!bSucc)
        {
            InfoMessage(_T("Number of chips don't fit to the overall size!"));
        }
    }

    if (bSucc && !image) {
        image = calloc(dwChipSize, 1);
        bSucc = image != NULL;
    }
    if (!bSucc) {
        free(image);
        return JNI_FALSE;
    }

    free(psCfg->pendingImage);
    psCfg->pendingImage = image;
    bChanged[nPort] = TRUE;
    psCfg->dwSize = dwChipSize;
    psCfg->bApply = TRUE;
    return JNI_TRUE;
}
JNIEXPORT jboolean JNICALL Java_org_emulator_seventy_one_PortSettingsFragment_dataLoad(JNIEnv *env, jobject thisz, jint port, jint portIndex, jstring filename) {
    PPORTCFG psCfg = getPortCfg(port, portIndex);
    if (!psCfg || psCfg->nType != TYPE_RAM || !psCfg->pbyData || psCfg->dwSize < 8) return JNI_FALSE;
    const char *path = (*env)->GetStringUTFChars(env, filename, NULL);
    if (!path) return JNI_FALSE;
    LPBYTE data;
    DWORD size;
    BOOL loaded = MapFile(path, &data, &size);
    (*env)->ReleaseStringUTFChars(env, filename, path);
    if (!loaded) return JNI_FALSE;

    // Only replace live RAM after checking the complete independent RAM image.
    BOOL valid = size == psCfg->dwSize && Npack(data, 8) == IRAMSIG;
    if (valid) {
        Chipset.HST |= MP;  // module pulled
        CopyMemory(psCfg->pbyData, data, size);
    }
    free(data);
    return valid ? JNI_TRUE : JNI_FALSE;
}
JNIEXPORT jboolean JNICALL Java_org_emulator_seventy_one_PortSettingsFragment_dataSave(JNIEnv *env, jobject thisz, jint port, jint portIndex, jstring filename) {
    PPORTCFG psCfg = getPortCfg(port, portIndex);
    if (!psCfg || psCfg->nType != TYPE_RAM || !psCfg->pbyData || !psCfg->dwSize) return JNI_FALSE;
    const char *path = (*env)->GetStringUTFChars(env, filename, NULL);
    if (!path) return JNI_FALSE;
    SetCurrentDirectory(szEmuDirectory);
    HANDLE file = CreateFile(path, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, 0, NULL);
    SetCurrentDirectory(szCurrentDirectory);
    (*env)->ReleaseStringUTFChars(env, filename, path);
    if (file == INVALID_HANDLE_VALUE) return JNI_FALSE;

    BYTE buffer[4096];
    BOOL ok = TRUE;
    for (DWORD pos = 0; pos < psCfg->dwSize && ok; ) {
        DWORD count = psCfg->dwSize - pos;
        if (count > 2 * sizeof(buffer)) count = 2 * sizeof(buffer);
        DWORD bytes = lif71_pack_nibbles(buffer, psCfg->pbyData + pos, count);
        DWORD written = 0;
        ok = WriteFile(file, buffer, bytes, &written, NULL) && written == bytes;
        pos += count;
    }
    if (ok) ok = SetEndOfFile(file);
    if (!CloseHandle(file)) ok = FALSE;
    return ok ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT void JNICALL Java_org_emulator_seventy_one_PortSettingsFragment_modifyOriginalTCPData(JNIEnv *env, jobject thisz, jint port, jint portIndex) {

    PPORTCFG psCfg = getPortCfg(port, portIndex);
    if (psCfg != NULL && psCfg->psTcp != NULL)
    {
        // modify the original data to avoid a configuration changed on the whole module
        free(psCfg->psTcp->lpszAddrOut);
        psCfg->psTcp->dwAddrSize = (DWORD) strlen(psCfg->lpszAddrOut);
        psCfg->psTcp->lpszAddrOut = (LPSTR) malloc(psCfg->psTcp->dwAddrSize+1);
        CopyMemory(psCfg->psTcp->lpszAddrOut,psCfg->lpszAddrOut,psCfg->psTcp->dwAddrSize+1);
        psCfg->psTcp->wPortOut = psCfg->wPortOut;
        psCfg->psTcp->wPortIn  = psCfg->wPortIn;
    }
}
#include "FACE.H"
JNIEXPORT jint JNICALL Java_org_emulator_calculator_NativeLib_getFaceOrientation(
        JNIEnv *env, jclass cls) {
    if (!pbyRom || !FaceAlternateSize(NULL, NULL)) return 0;
    return nBackgroundW > nBackgroundH ? 2 : 1;
}
JNIEXPORT void JNICALL Java_org_emulator_calculator_NativeLib_orientFace(
        JNIEnv *env, jclass cls, jboolean landscape) {
    int w, h;
    if (!pbyRom || !FaceAlternateSize(&w, &h) || (w > h) != !!landscape) return;
    UINT previous = SwitchToState(SM_INVALID);
    FaceFrame *frame = NULL;
    EnterCriticalSection(&csGDILock);
    BOOL changed = FaceSwitchOrientation(&frame);
    LeaveCriticalSection(&csGDILock);
    if (changed) {
        mainViewResizeCallback(nBackgroundW, nBackgroundH);
        draw();
    }
    SwitchToState(previous);
}

extern void SetFaceResolution(int width, int height);
JNIEXPORT void JNICALL Java_org_emulator_calculator_NativeLib_setFaceResolution(
        JNIEnv *env, jclass cls, jint width, jint height) {
    SetFaceResolution(width, height);
}
