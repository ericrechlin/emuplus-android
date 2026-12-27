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
#include <stdio.h>
#include <unistd.h>
#include <android/asset_manager.h>
#include <android/asset_manager_jni.h>
#include <android/bitmap.h>

#include "core/pch.h"
#include "emu.h"
#include "core/FACE.H"
#include "core/io.h"
#include "core/kml.h"
#include "win32-layer.h"
#include "calculator-pause.h"

extern AAssetManager * assetManager;
static jobject mainActivity = NULL;
jobject bitmapMainScreen = NULL;
AndroidBitmapInfo androidBitmapInfo;
//RECT mainViewRectangleToUpdate = { 0, 0, 0, 0 };
enum DialogBoxMode currentDialogBoxMode;
LPBYTE pbyRomBackup = NULL;
static BOOL externalFlash;
static BOOL flashMustStay(VOID);                 // port 2 of a Flash ROM file is not in the file yet
static VOID giveUpFlash(VOID);
static BOOL flashOnlyInMemory(BOOL tryToWrite);
enum ChooseKmlMode chooseCurrentKmlMode;
TCHAR szChosenCurrentKml[MAX_PATH];
TCHAR szKmlLog[10240];
TCHAR szKmlLogBackup[10240];
TCHAR szKmlTitle[10240];
BOOL securityExceptionOccured;
BOOL kmlFileNotFound = FALSE;
BOOL settingsPort2en;
BOOL settingsPort2wr;
static BOOL port2ChangeFailed;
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


#include "stack-clipboard.inc"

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
			jbyteArray readBytes = (jbyteArray)(*jniEnv)->CallObjectMethod(jniEnv, mainActivity, midStr, serialPortId, nNumberOfBytesToRead);
			if (readBytes) {
				nNumberOfReadBytes = (*jniEnv)->GetArrayLength(jniEnv, readBytes);
				if (nNumberOfReadBytes > nNumberOfBytesToRead) nNumberOfReadBytes = nNumberOfBytesToRead;
				jbyte* elements = (*jniEnv)->GetByteArrayElements(jniEnv, readBytes, NULL);
				if (elements) {
					for(int i = 0; i < nNumberOfReadBytes; i++)
						buffer[i] = elements[i];
					(*jniEnv)->ReleaseByteArrayElements(jniEnv, readBytes, elements, JNI_ABORT);
				} else
					nNumberOfReadBytes = 0;
				// The core's serial threads never return to Java, so nothing frees their local
				// references: one array per call filled the table during a file transfer.
				(*jniEnv)->DeleteLocalRef(jniEnv, readBytes);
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

			jbyteArray javaBuffer = NULL;
			if(buffer) {
				javaBuffer = (*jniEnv)->NewByteArray(jniEnv, bufferSize);
				(*jniEnv)->SetByteArrayRegion(jniEnv, javaBuffer, 0, bufferSize, (jbyte *) buffer);
			}
			result = (*jniEnv)->CallIntMethod(jniEnv, mainActivity, midStr, serialPortId, javaBuffer);
			if (javaBuffer) (*jniEnv)->DeleteLocalRef(jniEnv, javaBuffer);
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
    InitializeCriticalSection(&csIOLock);
    InitializeCriticalSection(&csT1Lock);
    InitializeCriticalSection(&csT2Lock);
    InitializeCriticalSection(&csTxdLock);
    InitializeCriticalSection(&csRecvLock);
    InitializeCriticalSection(&csSlowLock);
    InitializeCriticalSection(&csDbgLock);





    DWORD dwThreadId;

    // read emulator settings
    GetCurrentDirectory(ARRAYSIZEOF(szCurrentDirectory),szCurrentDirectory);
    //ReadSettings();
    //bRomWriteable = FALSE;

    // The core restores this directory after each scoped ROM or image open.
    _tcscpy(szEmuDirectory, "assets/calculators/");
    _tcscpy(szRomDirectory, "assets/calculators/");
    _tcscpy(szPort2Filename, "");

    // initialization
    QueryPerformanceFrequency(&lFreq);		// init high resolution counter
    QueryPerformanceCounter(&lAppStart);

    hWnd = CreateWindow();
    //hWindowDC = CreateCompatibleDC(NULL);
    hWindowDC = GetDC(hWnd);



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

	idDdeInst = 0;							// initialize DDE server
	if (DdeInitialize(&idDdeInst,(PFNCALLBACK) &DdeCallback,
	                  APPCLASS_STANDARD |
	                  CBF_FAIL_EXECUTES | CBF_FAIL_ADVISES |
	                  CBF_SKIP_REGISTRATIONS | CBF_SKIP_UNREGISTRATIONS,0))
	{
		// TerminateThread(hThread, 0);		// kill emulation thread
		CloseHandle(hEventShutdn);			// close event handle
		AbortMessage(_T("Could not initialize server!"));
		//DestroyWindow(hWnd);
		return; // FALSE;
	}

	// init clipboard format and name service
	HSZ hszService, hszTopic;				// variables for DDE server
	uCF_HpObj = RegisterClipboardFormat(_T(CF_HPOBJ));
	hszService = DdeCreateStringHandle(idDdeInst,szAppName,0);
	hszTopic   = DdeCreateStringHandle(idDdeInst,szTopic,0);
	DdeNameService(idDdeInst,hszService,NULL,DNS_REGISTER);


	soundEnabled = soundAvailable = SoundOpen(uWaveDevId);					// open waveform-audio output device

    ResumeThread(hThread);					// start thread
    while (nState!=nNextState) Sleep(0);	// wait for thread initialized
}

JNIEXPORT void JNICALL Java_org_emulator_calculator_NativeLib_stop(JNIEnv *env, jobject thisz) {
    if (flashOnlyInMemory(TRUE)) giveUpFlash();     // the app has kept a copy for the next start

    if (hThread)
		SwitchToState(SM_RETURN);	// exit emulation thread

    ReleaseDC(hWnd, hWindowDC);
    DestroyWindow(hWnd);
	hWindowDC = NULL;						// hWindowDC isn't valid any more
	hWnd = NULL;

	// Prevent crash+++
	// FORTIFY: pthread_mutex_destroy called on a destroyed mutex (0x<sanitized>)
	//  DeleteCriticalSection(&csGDILock);
	//	DeleteCriticalSection(&csLcdLock);
	//	DeleteCriticalSection(&csKeyLock);
	//	DeleteCriticalSection(&csIOLock);
	//	DeleteCriticalSection(&csT1Lock);
	//	DeleteCriticalSection(&csT2Lock);
	//	DeleteCriticalSection(&csTxdLock);
	//	DeleteCriticalSection(&csRecvLock);
	//	DeleteCriticalSection(&csSlowLock);
	//	DeleteCriticalSection(&csDbgLock);
	// Prevent crash---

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
    return buttonDown(x, y) ? JNI_TRUE : JNI_FALSE;
}
JNIEXPORT void JNICALL Java_org_emulator_calculator_NativeLib_buttonUp(JNIEnv *env, jobject thisz, jint x, jint y) {
    buttonUp(x, y);
}
JNIEXPORT jint JNICALL Java_org_emulator_calculator_NativeLib_touchDown(JNIEnv *env, jobject thisz, jint x, jint y) {
    return touchDown(x, y);
}
JNIEXPORT void JNICALL Java_org_emulator_calculator_NativeLib_releaseButton(JNIEnv *env, jobject thisz, jint button) {
    releaseButton(button);
}
JNIEXPORT void JNICALL Java_org_emulator_calculator_NativeLib_keyDown(JNIEnv *env, jobject thisz, jint virtKey) {
    keyDown(virtKey);
}
JNIEXPORT void JNICALL Java_org_emulator_calculator_NativeLib_keyUp(JNIEnv *env, jobject thisz, jint virtKey) {
    keyUp(virtKey);
}
// Goes on with the keys that wait for the calculator. True: some are left, call again in a few ms.
JNIEXPORT jboolean JNICALL Java_org_emulator_calculator_NativeLib_keyboardStep(JNIEnv *env, jobject thisz) {
    return KeyboardStep() ? JNI_TRUE : JNI_FALSE;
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
	_tcscpy(szRomDirectory, emuDirectoryUTF8);
	(*env)->ReleaseStringUTFChars(env, emuDirectory, emuDirectoryUTF8);
}

JNIEXPORT jboolean JNICALL Java_org_emulator_calculator_NativeLib_getPort1Plugged(JNIEnv *env, jobject thisz) {
    return (jboolean) ((Chipset.cards_status & PORT1_PRESENT) != 0);
}

JNIEXPORT jboolean JNICALL Java_org_emulator_calculator_NativeLib_getPort1Writable(JNIEnv *env, jobject thisz) {
    return (jboolean) ((Chipset.cards_status & PORT1_WRITE) != 0);
}

JNIEXPORT jboolean JNICALL Java_org_emulator_calculator_NativeLib_getPort2Plugged(JNIEnv *env, jobject thisz) {
    return (jboolean) (pbyPort2 != NULL);   // the card file is mapped into the calculator's Port 2
}

JNIEXPORT jboolean JNICALL Java_org_emulator_calculator_NativeLib_getPort2Writable(JNIEnv *env, jobject thisz) {
    return (jboolean) (pbyPort2 != NULL && bPort2Writeable);
}

JNIEXPORT jstring JNICALL Java_org_emulator_calculator_NativeLib_takePort2ChangeFailure(JNIEnv *env, jobject thisz) {
    if (!port2ChangeFailed) return NULL;
    port2ChangeFailed = FALSE;
    return (*env)->NewStringUTF(env, szPort2Filename);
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


JNIEXPORT jint JNICALL Java_org_emulator_calculator_NativeLib_newCalculator(JNIEnv *env, jobject thisz, jstring kmlFilename, jstring kmlFolder) {
    if (flashMustStay()) return 0;
    if (bDocumentAvail) {
        SwitchToState(SM_INVALID);
        if(bAutoSave) {
            SaveDocument();
        }
    }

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
	    _tcscpy(szRomDirectory, kmlFolderUTF8);
	    (*env)->ReleaseStringUTFChars(env, kmlFolder, kmlFolderUTF8);
    } else if(documentSchemeFound) {
	    // Keep the compatibility by allowing to put the KML folder combined with the KML script filename with a document: scheme.
	    _tcscpy(szEmuDirectory, szChosenCurrentKml + _tcslen(documentScheme) * sizeof(TCHAR));
        TCHAR * filename = _tcschr(szEmuDirectory, _T('|'));
	    if(filename)
            *filename = _T('\0');
	    _tcscpy(szRomDirectory, szEmuDirectory);
    } else {
        _tcscpy(szEmuDirectory, "assets/calculators/");
        _tcscpy(szRomDirectory, "assets/calculators/");
    }

    externalFlash = FALSE;
    BOOL result = NewDocument();

    chooseCurrentKmlMode = ChooseKmlMode_UNKNOWN;

    if(result) {
        mainViewResizeCallback(nBackgroundW, nBackgroundH);
        draw();

        if (bStartupBackup) SaveBackup();        // make a RAM backup at startup

        if (pbyRom) SwitchToState(SM_RUN);
    }
    return result;
}
JNIEXPORT jint JNICALL Java_org_emulator_calculator_NativeLib_openStateByPath(JNIEnv *env, jobject thisz, jstring stateFilename, jstring kmlFolder) {
    if (flashMustStay()) return 0;
    if ((*env)->GetStringUTFLength(env, stateFilename) >= (jsize)sizeof(szBufferFilename)) return FALSE;
    if (bDocumentAvail) {
        SwitchToState(SM_INVALID);
        if(bAutoSave) {
            SaveDocument();
        }
    }
    const char *stateFilenameUTF8 = (*env)->GetStringUTFChars(env, stateFilename, NULL);
    _tcscpy(szBufferFilename, stateFilenameUTF8);
	(*env)->ReleaseStringUTFChars(env, stateFilename, stateFilenameUTF8);

	chooseCurrentKmlMode = ChooseKmlMode_FILE_OPEN;
	if(kmlFolder) {
		const char *kmlFolderUTF8 = (*env)->GetStringUTFChars(env, kmlFolder, NULL);
		// The folder URL is separated from the script filename (not in the document: URL) and comes from the JSON settings in the state file.
		_tcscpy(szEmuDirectory, kmlFolderUTF8);
		_tcscpy(szRomDirectory, kmlFolderUTF8);
		(*env)->ReleaseStringUTFChars(env, kmlFolder, kmlFolderUTF8);
		chooseCurrentKmlMode = ChooseKmlMode_FILE_OPEN_WITH_FOLDER;
	} else {
		// We are loading a KML script from the embedded asset folder inside the Android App.
		// We directly set the variable "szEmuDirectory"/"szRomDirectory" and "szCurrentAssetDirectory" with the KML folder
		// which contain the script and its dependencies like the includes, the images and the ROMs.
		_tcscpy(szEmuDirectory, "assets/calculators/");
		_tcscpy(szRomDirectory, "assets/calculators/");
	}

	kmlFileNotFound = FALSE;
    lastKMLFilename[0] = '\0';
	// It is to open a new document, so we will trick the next KillKML() to prevent to UnmapROM()!!!
	// pbyRom is then restored in the unused win32 GetKeyboardLayoutName(), just after KillKML() but before the final InitKML(). Crazy!
	if (pbyRom && externalFlash) {
		pbyRomBackup = pbyRom;
		pbyRom = NULL;
	}
    BOOL result = OpenDocument(szBufferFilename);
    if(pbyRomBackup) pbyRomBackup = NULL;
    chooseCurrentKmlMode = ChooseKmlMode_UNKNOWN;
    mainViewResizeCallback(nBackgroundW, nBackgroundH);
    if(result) {
        if (pbyRom) {
            CalculatorOpened();
            SwitchToState(SM_RUN);
        }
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

static BOOL copyWaits;                          // the calculator stands still until its state is in place
static UINT stateBeforeCopy;
extern BOOL WriteRomChanges(VOID);              // patch/files_ex.c
extern VOID RememberFlashFile(LPCTSTR name);
extern BOOL WriteRomCopy(LPCTSTR path, BOOL goesOnWithIt);
extern ULONGLONG RomContent(VOID);
static TCHAR flashCopy[MAX_PATH];               // the private copy of the flash memory, while its file has not everything
static ULONGLONG flashFileContent;              // of the user's Flash ROM file when it was loaded
extern VOID ForgetRomChanges(VOID);
extern BOOL BackupFitsRom(VOID);

static BOOL flashChanged() {
    if (pbyRom && pbyRomDirtyPage)      // the table is there only when the ROM file can be written
        for (DWORD i = 0; i < dwRomDirtyPageSize; i++) if (pbyRomDirtyPage[i]) return TRUE;
    return FALSE;
}

// The flash memory stays while a faceplate is changed or a backup restored: the core would let go of it with the old
// faceplate, also when the new one cannot be read. The new one finds it there and does not load its own.
static BOOL romHeld;
VOID __real_UnmapRom(VOID);
VOID __wrap_UnmapRom(VOID) {
    if (romHeld || !pbyRom) return;   // Open temporarily sets the external ROM aside
    RememberFlashFile(NULL);
    __real_UnmapRom();
}

// The user's Flash ROM file is changed in place, and Android may end the app in the middle of that. So all of the flash
// memory is written to a private file first, which goes when the user's file has everything. Without that copy the user's
// file stays as it is, and the changes wait in memory.
static BOOL writeFlash(VOID) {
    if (!flashChanged()) return WriteRomChanges();
    if (flashCopy[0]) {
        TCHAR part[MAX_PATH];
        snprintf(part, sizeof(part), "%s.part", flashCopy);
        if (!WriteRomCopy(part, FALSE) || rename(part, flashCopy)) {
            unlink(part);
            LOGE("No copy of the flash memory");
            return FALSE;
        }
    }
    if (!WriteRomChanges()) return FALSE;
    if (flashCopy[0]) unlink(flashCopy);
    return TRUE;
}

static BOOL flashOnlyInMemory(BOOL tryToWrite) {
    if (!pbyRom || !externalFlash || !bFlashRomArray) return FALSE;
    // no table of changes: the file is only for reading
    if (!pbyRomDirtyPage) return RomContent() != flashFileContent;
    if (tryToWrite && flashChanged()) {
        UINT previous = PauseCalculator();
        writeFlash();
        ResumeCalculator(previous);
    }
    return flashChanged();
}

static VOID giveUpFlash(VOID) {
    ForgetRomChanges();
    flashFileContent = RomContent();
}

// New, Open, Close and another Flash ROM file let go of the flash memory. The app asks the user before; this is the last
// lock on the only copy of port 2, for a way it has forgotten.
static BOOL flashMustStay(VOID) {
    if (!bDocumentAvail || !flashOnlyInMemory(TRUE)) return FALSE;
    LOGE("Refused: port 2 is only in memory");
    return TRUE;
}

// The card in port 2 has a file of its own. CardFile.java keeps a private copy of what the calculator has changed, and
// writes it to that file when the calculator is saved.
static BOOL cardCall(LPCSTR method, LPCTSTR name, LPBYTE bytes, DWORD size) {
    JNIEnv *env = getJNIEnvironment();
    BOOL ok = FALSE;
    if (!env || (*env)->PushLocalFrame(env, 8)) return FALSE;
    jclass type = (*env)->FindClass(env, "org/emulator/calculator/CardFile");
    if (type && !method) {
        jmethodID save = (*env)->GetStaticMethodID(env, type, "saveCard", "()Z");
        ok = save && (*env)->CallStaticBooleanMethod(env, type, save);
    } else if (type) {
        jstring url = name ? (*env)->NewStringUTF(env, name) : NULL;
        jbyteArray content = bytes ? (*env)->NewByteArray(env, size) : NULL;
        if (content) (*env)->SetByteArrayRegion(env, content, 0, size, (const jbyte *) bytes);
        if (!strcmp(method, "keep")) {
            jmethodID keep = !bytes || content ? (*env)->GetStaticMethodID(env, type, method, "(Ljava/lang/String;[B)Z") : NULL;
            ok = keep && (*env)->CallStaticBooleanMethod(env, type, keep, url, content);
        } else {
            jmethodID read = content ? (*env)->GetStaticMethodID(env, type, method, "(Ljava/lang/String;[B)[B") : NULL;
            jbyteArray newer = read ? (*env)->CallStaticObjectMethod(env, type, read, url, content) : NULL;
            if (!(*env)->ExceptionCheck(env) && newer && (*env)->GetArrayLength(env, newer) == (jsize) size) {
                (*env)->GetByteArrayRegion(env, newer, 0, size, (jbyte *) bytes);
                ok = TRUE;
            }
        }
    }
    if ((*env)->ExceptionCheck(env)) {
        (*env)->ExceptionDescribe(env);
        (*env)->ExceptionClear(env);
        ok = FALSE;
    }
    (*env)->PopLocalFrame(env, NULL);
    return ok;
}

static BOOL isDocument(LPCTSTR name) {
    return !strncmp(name, "content://", 10);
}

// patch/files_ex.c: the card was just read from its file
VOID CardWasRead(LPBYTE bytes, DWORD size) {
    if (isDocument(szPort2Filename)) cardCall("wasRead", szPort2Filename, bytes, size);
}

static BOOL keepCard(VOID) {
    // A card that could only be opened for reading was never changed.
    if (!pbyPort2 || !bPort2Writeable) return cardCall("keep", NULL, NULL, 0);
    if (!isDocument(szPort2Filename)) return SaveMapViewToFile(pbyPort2);
    return cardCall("keep", szPort2Filename, pbyPort2, dwPort2Size * 2048);
}

// Before the card is taken out
BOOL SaveCard(VOID) {
    if (!pbyPort2 || !bPort2Writeable) return TRUE;
    if (!isDocument(szPort2Filename)) return SaveMapViewToFile(pbyPort2);
    return keepCard() && cardCall(NULL, NULL, NULL, 0);     // without a copy its file stays as it is
}
extern VOID CardIsCurrent(VOID);                // patch/files_ex.c

// Write the open calculator, which has no name for this, to a private file and leave it without a name
JNIEXPORT jboolean JNICALL Java_org_emulator_calculator_NativeLib_writeStateCopy(JNIEnv *env, jobject thisz, jstring filename) {
    TCHAR path[MAX_PATH];
    if (!bDocumentAvail || szCurrentFilename[0] || (*env)->GetStringUTFLength(env, filename) >= MAX_PATH) return JNI_FALSE;
    const char *utf8 = (*env)->GetStringUTFChars(env, filename, NULL);
    if (!utf8) return JNI_FALSE;
    strcpy(path, utf8);
    (*env)->ReleaseStringUTFChars(env, filename, utf8);
    UINT previous = PauseCalculator();
    BOOL result = SaveDocumentAs(path);
    if (result) keepCard();             // CardFile says when it could not
    szCurrentFilename[0] = 0;
    // With changes for the user's Flash ROM file the calculator waits until this copy is in its place:
    // what is in that file must be what this state was saved with.
    copyWaits = result && flashChanged();
    stateBeforeCopy = previous;
    if (!copyWaits) ResumeCalculator(previous);
    return result ? JNI_TRUE : JNI_FALSE;
}

// This copy is now the state the next start opens, or the save failed before that: then the Flash ROM file stays as
// it is, like the state.
JNIEXPORT void JNICALL Java_org_emulator_calculator_NativeLib_endStateCopy(JNIEnv *env, jobject thisz, jboolean inPlace) {
    if (!copyWaits) return;
    if (inPlace && !writeFlash())
        LOGE("The changes of the flash memory could not be written, the next save tries again");
    copyWaits = FALSE;
    ResumeCalculator(stateBeforeCopy);
}

JNIEXPORT jstring JNICALL Java_org_emulator_calculator_NativeLib_getPort2File(JNIEnv *env, jclass type) {
    return pbyPort2 ? (*env)->NewStringUTF(env, szPort2Filename) : NULL;
}

JNIEXPORT jboolean JNICALL Java_org_emulator_calculator_NativeLib_keepPort2Card(JNIEnv *env, jclass type) {
    UINT previous = PauseCalculator();
    BOOL result = keepCard();
    ResumeCalculator(previous);
    return result ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT void JNICALL Java_org_emulator_calculator_NativeLib_port2CardIsCurrent(JNIEnv *env, jclass type) {
    if (pbyPort2) CardIsCurrent();
}

JNIEXPORT jboolean JNICALL Java_org_emulator_calculator_NativeLib_isFlashOnlyInMemory(JNIEnv *env, jclass type, jboolean tryToWrite) {
    return flashOnlyInMemory(tryToWrite) ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT void JNICALL Java_org_emulator_calculator_NativeLib_setFlashCopy(JNIEnv *env, jclass type, jstring filename) {
    if ((*env)->GetStringUTFLength(env, filename) >= (jsize)sizeof(flashCopy) - 8) return;
    const char *path = (*env)->GetStringUTFChars(env, filename, NULL);
    if (!path) return;
    strcpy(flashCopy, path);
    (*env)->ReleaseStringUTFChars(env, filename, path);
}

JNIEXPORT void JNICALL Java_org_emulator_calculator_NativeLib_giveUpFlashChanges(JNIEnv *env, jclass type) {
    giveUpFlash();
}

JNIEXPORT jboolean JNICALL Java_org_emulator_calculator_NativeLib_writeFlashCopy(JNIEnv *env, jclass type, jstring filename) {
    const char *path = (*env)->GetStringUTFChars(env, filename, NULL);
    if (!path) return JNI_FALSE;
    UINT previous = PauseCalculator();
    BOOL result = WriteRomCopy(path, TRUE);
    ResumeCalculator(previous);
    (*env)->ReleaseStringUTFChars(env, filename, path);
    return result ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL Java_org_emulator_calculator_NativeLib_canSaveStateAs(JNIEnv *env, jobject thisz, jstring name) {
    return bDocumentAvail && (*env)->GetStringUTFLength(env, name) < (jsize)sizeof(szCurrentFilename);
}

JNIEXPORT void JNICALL Java_org_emulator_calculator_NativeLib_setStatePath(JNIEnv *env, jobject thisz, jstring filename) {
    szCurrentFilename[0] = 0;
    if ((*env)->GetStringUTFLength(env, filename) >= (jsize)sizeof(szCurrentFilename)) return;
    const char *utf8 = (*env)->GetStringUTFChars(env, filename, NULL);
    if (!utf8) return;
    strcpy(szCurrentFilename, utf8);
    (*env)->ReleaseStringUTFChars(env, filename, utf8);
}

JNIEXPORT jint JNICALL Java_org_emulator_calculator_NativeLib_onFileClose(JNIEnv *env, jobject thisz) {
    if (flashMustStay()) return FALSE;
    if (bDocumentAvail)
    {
        SwitchToState(SM_INVALID);
        if(bAutoSave)
            SaveDocument();
        ResetDocument();
        externalFlash = FALSE;
        SetWindowTitle(NULL);
        szKmlTitle[0] = '\0';
        mainViewResizeCallback(nBackgroundW, nBackgroundH);
        draw();
        return TRUE;
    }
    return FALSE;
}

JNIEXPORT jint JNICALL Java_org_emulator_calculator_NativeLib_onObjectLoad(JNIEnv *env, jobject thisz, jstring filename) {
    const char *filenameUTF8 = (*env)->GetStringUTFChars(env, filename , NULL) ;

    SuspendDebugger();						// suspend debugger
    bDbgAutoStateCtrl = FALSE;				// disable automatic debugger state control

    // calculator off, turn on
    if (!(Chipset.IORam[BITOFFSET]&DON))
    {
        KeyboardEvent(TRUE,0,0x8000);
        Sleep(dwWakeupDelay);
        KeyboardEvent(FALSE,0,0x8000);

        // wait for sleep mode
        WaitForShutdown();
    }

    if (nState != SM_RUN)
    {
        InfoMessage(_T("The emulator must be running to load an object."));
        goto cancel;
    }

    if (WaitForSleepState())				// wait for cpu SHUTDN then sleep state
    {
        InfoMessage(_T("The emulator is busy."));
        goto cancel;
    }

    _ASSERT(nState == SM_SLEEP);

//    if (bLoadObjectWarning)
//    {
//        UINT uReply = YesNoCancelMessage(
//                _T("Warning: Trying to load an object while the emulator is busy\n")
//                _T("will certainly result in a memory lost. Before loading an object\n")
//                _T("you should be sure that the calculator is in idle state.\n")
//                _T("Do you want to see this warning next time you try to load an object?"),0);
//        switch (uReply)
//        {
//            case IDYES:
//                break;
//            case IDNO:
//                bLoadObjectWarning = FALSE;
//                break;
//            case IDCANCEL:
//                SwitchToState(SM_RUN);
//                goto cancel;
//        }
//    }

//    if (!GetLoadObjectFilename(_T(HP_FILTER),_T("HP")))
//    {
//        SwitchToState(SM_RUN);
//        goto cancel;
//    }

    if (!LoadObject(filenameUTF8))
    {
        SwitchToState(SM_RUN);
        goto cancel;
    }

    SwitchToState(SM_RUN);					// run state
    while (nState!=nNextState) Sleep(0);
    _ASSERT(nState == SM_RUN);
    KeyboardEvent(TRUE,0,0x8000);
    Sleep(dwWakeupDelay);
    KeyboardEvent(FALSE,0,0x8000);
    WaitForShutdown();

    cancel:
    bDbgAutoStateCtrl = TRUE;				// enable automatic debugger state control
    ResumeDebugger();

    (*env)->ReleaseStringUTFChars(env, filename, filenameUTF8);

    return TRUE;
}

JNIEXPORT jobjectArray JNICALL Java_org_emulator_calculator_NativeLib_getObjectsToSave(JNIEnv *env, jobject thisz) {
	return 0;
}

JNIEXPORT jint JNICALL Java_org_emulator_calculator_NativeLib_onObjectSave(JNIEnv *env, jobject thisz, jstring filename, jbooleanArray objectsToSaveItemChecked) {

    if (nState != SM_RUN)
    {
        InfoMessage(_T("The emulator must be running to save an object."));
        return 0;
    }

    if (WaitForSleepState())				// wait for cpu SHUTDN then sleep state
    {
        InfoMessage(_T("The emulator is busy."));
        return 0;
    }

    // after the two early returns: they left the copy of the name unreleased
    const char *filenameUTF8 = (*env)->GetStringUTFChars(env, filename , NULL);

    _ASSERT(nState == SM_SLEEP);

//    if (GetSaveObjectFilename(_T(HP_FILTER),_T("HP")))
//    {
        SaveObject(filenameUTF8);
//    }

    SwitchToState(SM_RUN);

    (*env)->ReleaseStringUTFChars(env, filename, filenameUTF8);

    return TRUE;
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

    _ASSERT(nLcdZoom >= 1 && nLcdZoom <= 4);
    hBmp = CreateCompatibleBitmap(hLcdDC,131*nLcdZoom*nGdiXZoom,SCREENHEIGHT*nLcdZoom*nGdiYZoom);   // CdB for HP: add apples display stuff
    hBmpDC = CreateCompatibleDC(hLcdDC);
    hBmp = (HBITMAP) SelectObject(hBmpDC,hBmp);
    EnterCriticalSection(&csGDILock); // solving NT GDI problems
    {
        UINT nLines = MAINSCREENHEIGHT;

        // copy header display area
        StretchBlt(hBmpDC, 0, 0,
                   131*nLcdZoom*nGdiXZoom, Chipset.d0size*nLcdZoom*nGdiYZoom,
                   hLcdDC, Chipset.d0offset, 0,
                   131, Chipset.d0size, SRCCOPY);
        // copy main display area
        StretchBlt(hBmpDC, 0, Chipset.d0size*nLcdZoom*nGdiYZoom,
                   131*nLcdZoom*nGdiXZoom, nLines*nLcdZoom*nGdiYZoom,
                   hLcdDC, Chipset.boffset, Chipset.d0size,
                   131, nLines, SRCCOPY);
        // copy menu display area
        StretchBlt(hBmpDC, 0, (nLines+Chipset.d0size)*nLcdZoom*nGdiYZoom,
                   131*nLcdZoom*nGdiXZoom, MENUHEIGHT*nLcdZoom*nGdiYZoom,
                   hLcdDC, 0, (nLines+Chipset.d0size),
                   131, MENUHEIGHT, SRCCOPY);
        GdiFlush();
    }
    LeaveCriticalSection(&csGDILock);
    hBmp = (HBITMAP) SelectObject(hBmpDC,hBmp);

    // fill BITMAP structure for size information
    GetObject((HANDLE) hBmp, sizeof(bm), &bm);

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

JNIEXPORT void JNICALL Java_org_emulator_calculator_NativeLib_onStackCopyVisible(JNIEnv *env, jobject thisz) {
}

JNIEXPORT void JNICALL Java_org_emulator_calculator_NativeLib_onStackCopy(JNIEnv *env, jobject thisz) {
    OnStackCopy();
}

JNIEXPORT void JNICALL Java_org_emulator_calculator_NativeLib_onStackPaste(JNIEnv *env, jobject thisz) {
    pasteStack(env);
}

JNIEXPORT void JNICALL Java_org_emulator_calculator_NativeLib_onViewReset(JNIEnv *env, jobject thisz) {
    if (nState != SM_RUN)
        return;
    SwitchToState(SM_SLEEP);
    CpuReset();							// register setting after Cpu Reset
    SwitchToState(SM_RUN);
}

static BOOL readKmlPath(JNIEnv *env, jstring path, TCHAR *dest) {
    if (!path) return FALSE;
    const char *chars = (*env)->GetStringUTFChars(env, path, NULL);
    if (!chars) return FALSE;
    BOOL fits = _tcslen(chars) < MAX_PATH;
    if (fits) _tcscpy(dest, chars);
    (*env)->ReleaseStringUTFChars(env, path, chars);
    return fits;
}

JNIEXPORT jint JNICALL Java_org_emulator_calculator_NativeLib_onViewScript(JNIEnv *env, jobject thisz, jstring kmlFilename, jstring kmlFolder) {
    TCHAR script[MAX_PATH], folder[MAX_PATH] = _T("assets/calculators/");
    if (!readKmlPath(env, kmlFilename, script) || (kmlFolder && !readKmlPath(env, kmlFolder, folder))) {
        lstrcpyn(szKmlLog, _T("Cannot read the KML filename or folder."), ARRAYSIZEOF(szKmlLog));
        return -1;
    }

    SwitchToState(SM_INVALID);
    // A custom script and its ROM can live in different directories.
    TCHAR oldScript[MAX_PATH], oldFolder[MAX_PATH], oldRomFolder[MAX_PATH];
    _tcscpy(oldScript, szCurrentKml);
    _tcscpy(oldFolder, szEmuDirectory);
    _tcscpy(oldRomFolder, szRomDirectory);
    _tcscpy(szCurrentKml, script);
    _tcscpy(szEmuDirectory, folder);
    _tcscpy(szRomDirectory, folder);

	chooseCurrentKmlMode = ChooseKmlMode_CHANGE_KML;

    romHeld = pbyRom && externalFlash;
    // Port 2 may have changed since the last save. Compare the two faces with the same live ROM.
    if (romHeld) CrcRom(&Chipset.wRomCrc);
    BOOL applied = InitKML(szCurrentKml, FALSE);

    BOOL loaded = applied;
    if (!applied) {
        _tcscpy(szCurrentKml, oldScript);
        _tcscpy(szEmuDirectory, oldFolder);
        _tcscpy(szRomDirectory, oldRomFolder);

        _tcsncpy(szKmlLogBackup, szKmlLog, sizeof(szKmlLog) / sizeof(TCHAR));

        // try to restore old KML script
        loaded = InitKML(szCurrentKml, FALSE);

        _tcsncpy(szKmlLog, szKmlLogBackup, sizeof(szKmlLog) / sizeof(TCHAR));
    }
    romHeld = FALSE;
    chooseCurrentKmlMode = ChooseKmlMode_UNKNOWN;

    if (loaded) {
        mainViewResizeCallback(nBackgroundW, nBackgroundH);
        draw();
        if (Chipset.wRomCrc != wRomCrc)		// ROM changed
        {
            CpuReset();
            Chipset.Shutdn = FALSE;			// automatic restart

            Chipset.wRomCrc = wRomCrc;		// update current ROM fingerprint
        }
        if (pbyRom) SwitchToState(SM_RUN);	// continue emulation
    } else {
        ResetDocument();					// close document
        SetWindowTitle(NULL);
    }

    return applied ? 1 : (loaded ? -1 : 0);
}

JNIEXPORT void JNICALL Java_org_emulator_calculator_NativeLib_onBackupSave(JNIEnv *env, jobject thisz) {
    UINT nOldState;
    if (pbyRom == NULL) return;
    nOldState = PauseCalculator();
    SaveBackup();
    ResumeCalculator(nOldState);
}

JNIEXPORT void JNICALL Java_org_emulator_calculator_NativeLib_onBackupRestore(JNIEnv *env, jobject thisz) {
    BOOL fits = BackupFitsRom();
    if (!fits && flashMustStay()) return;
    SwitchToState(SM_INVALID);
    romHeld = fits && externalFlash;
    RestoreBackup();
    externalFlash = romHeld;
    romHeld = FALSE;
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
    KeyboardFinish();     // the typed keys first: the player has a thread of its own
    OnToolMacroPlay();
    getSaveObjectFilenameResult[0] = 0;
    currentDialogBoxMode = DialogBoxMode_UNKNOWN;
}

JNIEXPORT void JNICALL Java_org_emulator_calculator_NativeLib_onToolMacroStop(JNIEnv *env, jobject thisz) {
    OnToolMacroStop();
}


JNIEXPORT jboolean JNICALL Java_org_emulator_calculator_NativeLib_onLoadFlashROM(JNIEnv *env, jobject thisz, jstring filename) {
	if (flashMustStay()) return JNI_FALSE;
	const char *filenameUTF8 = (*env)->GetStringUTFChars(env, filename , NULL);
	if (bDocumentAvail)
		SwitchToState(SM_INVALID);
	UnmapRom();
	BYTE cCurrentRomTypeBackup = cCurrentRomType;
	cCurrentRomType = 'Q'; // Fake the model to allow to load the ROM in RW!
	BOOL result = *filenameUTF8 && MapRom(filenameUTF8);
    externalFlash = result;
    if (result) RememberFlashFile(filenameUTF8);
    flashFileContent = RomContent();
	cCurrentRomType = cCurrentRomTypeBackup;
	if(result) {
		UpdatePatches(TRUE);                    // Apply the patch again if needed (not tested!)
		if (!CrcRom(&wRomCrc))				    // build patched ROM fingerprint and check for unpacked data
			result = FALSE;
		if (result && bDocumentAvail) {
			if (Chipset.wRomCrc != wRomCrc)     // ROM changed
			{
				CpuReset();
				Chipset.Shutdn = FALSE;         // automatic restart

				Chipset.wRomCrc = wRomCrc;      // update current ROM fingerprint
			}
			if (pbyRom)
				SwitchToState(SM_RUN);          // continue emulation
		}
	}
	// If failed to load,
	// either it is when opening a new document, so it will fall back to the default Flash ROM of the KML script,
	// or it is when loading a Flash ROM, so we have to manually load the default Flash ROM by resetting (loading the same KML script (OnViewScript))
	// or it is when saving the Flash ROM, so we have to manually load the default Flash ROM by resetting (loading the same KML script (OnViewScript))
	(*env)->ReleaseStringUTFChars(env, filename, filenameUTF8);
	return result ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL Java_org_emulator_calculator_NativeLib_supportsSdCard(
        JNIEnv *env, jclass type) {
    return bDocumentAvail && cCurrentRomType == 'Q';
}

JNIEXPORT jstring JNICALL Java_org_emulator_calculator_NativeLib_getSdCard(
        JNIEnv *env, jclass type) {
    return (*env)->NewStringUTF(env, bDocumentAvail && cCurrentRomType == 'Q' ? szSdFilename : "");
}

JNIEXPORT jboolean JNICALL Java_org_emulator_calculator_NativeLib_changeSdCard(
        JNIEnv *env, jclass type, jstring image, jint megabytes) {
    if (!bDocumentAvail || cCurrentRomType != 'Q' || !image) return JNI_FALSE;
    const char *path = (*env)->GetStringUTFChars(env, image, NULL);
    if (!path) return JNI_FALSE;
    BOOL supportedSize = !megabytes || (megabytes >= 16 && megabytes <= 2048
            && !(megabytes & (megabytes - 1)));
    BOOL ok = FALSE;
    if (strlen(path) < sizeof(szSdFilename) && supportedSize &&
            (path[0] == '/' || (!path[0] && !megabytes))) {
        UINT state = SwitchToState(SM_INVALID);
        char previous[sizeof(szSdFilename)];
        strcpy(previous, szSdFilename);
        if (!megabytes || SdCardCreate(path, megabytes)) {
            strcpy(szSdFilename, path);
            ok = SdCardOpen();
        }
        if (!ok) {
            strcpy(szSdFilename, previous);
            if (!SdCardOpen()) szSdFilename[0] = 0;
        } else if (strcmp(previous, path) && (Chipset.IORam[CARDCTL] & ECDT)
                && (Chipset.IORam[TIMER2_CTRL] & RUN)) {
            Chipset.HST |= MP;
            IOBit(SRQ2, NINT, FALSE);
            Chipset.SoftInt = TRUE;
            bInterrupt = TRUE;
        }
        SwitchToState(state);
    }
    (*env)->ReleaseStringUTFChars(env, image, path);
    return ok;
}

// The SX and GX have removable cards. Model zero allows configuration before startup.
static BOOL supportsRemovablePorts(void) {
    return cCurrentRomType == 'S' || (cCurrentRomType == 'G' && Chipset.Port0Size != 32)
            || cCurrentRomType == 0;
}

static BOOL detectsCardChange(void) {
    return (Chipset.IORam[CARDCTL] & ECDT) && (Chipset.IORam[TIMER2_CTRL] & RUN);
}

static void cardInterrupt(void) {
    Chipset.HST |= MP;
    IOBit(SRQ2, NINT, FALSE);
    Chipset.SoftInt = TRUE;
    bInterrupt = TRUE;
}

extern int TryPort2(LPCTSTR path, BOOL writable, BOOL ask, DWORD cycles, BOOL *interrupt);

BOOL CardStillAsleep(DWORD cycles) {
    return Chipset.Shutdn && !Chipset.bShutdnWake && !Chipset.SoftInt && (DWORD)Chipset.cycles == cycles;
}

// The UI calls back while the calculator runs. A restart can contain a brief
// SHUTDN of its own. A displayed clock (flag -40) wakes up once a second.
static int stopForCards(BOOL begin, DWORD *cycles) {
    static DWORD since, sample, wait;
    static BOOL sampling;
    DWORD now = timeGetTime();
    if (begin || !sampling || !CardStillAsleep(sample)) {
        sample = (DWORD)Chipset.cycles;
        sampling = nState == SM_RUN && CardStillAsleep(sample);
        since = now;
        wait = 500;
        return -2;
    }
    if (now - since < wait || nState != SM_RUN) return -2;
    if (WaitForSleepState()) {
        sampling = FALSE;
        return -2;
    }
    if (CardStillAsleep(sample)) {
        if (now - since >= 1000 || ((Chipset.IORam[BITOFFSET] & DON) && RPL_GetSystemFlag(40))) {
            *cycles = sample;
            return 0;
        }
        wait = 1000;
    }
    SwitchToState(SM_RUN);
    return -2;
}

// Apply both ports together, including when Settings was reset to the common
// values. A port is -1 for unchanged, otherwise bit 0 is present and bit 1
// requests write access. The ROM can restart with the display off too.
static int changeCards(int first, int second, LPCTSTR file, BOOL confirmed, BOOL begin) {
    if (!bDocumentAvail || !cCurrentRomType || !supportsRemovablePorts()) return 0;
    LPCTSTR path = second >= 0 && (second & 1) ? file : _T("");
    if (strlen(path) >= sizeof(szPort2Filename)) return -1;
    BOOL writable = (second & 2) != 0;
    BOOL presence = second >= 0 && !!pbyPort2 != !!*path;
    BOOL access = second >= 0 && *path && writable != bPort2Writeable;
    BYTE flags = first & 1 ? PORT1_PRESENT | ((first & 2) ? PORT1_WRITE : 0) : 0;
    BOOL changeFirst = first >= 0 && Chipset.Port1Size
            && (Chipset.cards_status & (PORT1_PRESENT | PORT1_WRITE)) != flags;
    BOOL changeSecond = second >= 0 && (presence || access || _tcscmp(path, szPort2Filename));
    if (!changeFirst && !changeSecond) return 0;
    // A switch change is known before opening a file. Ask before waiting on a busy program.
    if (!confirmed && (changeFirst || presence || access)) return 1;
    DWORD cycles;
    if (stopForCards(begin, &cycles)) return -2;
    BYTE status = Chipset.cards_status;
    if (first >= 0 && Chipset.Port1Size) {
        status &= ~(PORT1_PRESENT | PORT1_WRITE);
        status |= flags;
    }
    BOOL interrupt = status != Chipset.cards_status || presence || access;
    int result = 0;
    if (!CardStillAsleep(cycles)) {
        result = -2;
    } else if (!confirmed && interrupt) {
        result = 1;
    } else if (changeSecond) {
        result = TryPort2(path, writable, !confirmed, cycles, &interrupt);
        if (!result) Chipset.wPort2Crc = wPort2Crc;
    }
    if (!result) {
        Chipset.cards_status = status;
        if (second >= 0) {
            settingsPort2en = second & 1;
            settingsPort2wr = writable;
        }
        if (interrupt && detectsCardChange()) cardInterrupt();
    }
    SwitchToState(SM_RUN);
    return result;
}

JNIEXPORT jint JNICALL Java_org_emulator_calculator_NativeLib_changeCards(
        JNIEnv *env, jclass type, jint first, jint second, jstring file, jboolean confirmed, jboolean begin) {
    const char *path = (*env)->GetStringUTFChars(env, file, NULL);
    if (!path) return -1;
    int result = changeCards(first, second, path, confirmed, begin);
    (*env)->ReleaseStringUTFChars(env, file, path);
    return result;
}

JNIEXPORT void JNICALL Java_org_emulator_calculator_NativeLib_setConfiguration(JNIEnv *env, jobject thisz, jstring key, jint isDynamic, jint intValue1, jint intValue2, jstring stringValue) {
    const char *configKey = (*env)->GetStringUTFChars(env, key, NULL) ;
    const char *configStringValue = stringValue ? (*env)->GetStringUTFChars(env, stringValue, NULL) : NULL;

	//LOGE("NativeLib_setConfiguration(%s, %d, %d, %s)", configKey, intValue1, intValue2, configStringValue);

	bAutoSave = FALSE;
    bAutoSaveOnExit = FALSE;
    bLoadObjectWarning = FALSE;
    bAlwaysDisplayLog = TRUE;

    if(_tcscmp(_T("settings_realspeed"), configKey) == 0) {
        bRealSpeed = (BOOL) intValue1;
        SetSpeed(bRealSpeed);			// set speed
    } else if(_tcscmp(_T("settings_grayscale"), configKey) == 0) {
        // LCD grayscale checkOnBackupDeletebox has been changed
        if (bGrayscale != (BOOL)intValue1) {
            UINT nOldState = SwitchToState(SM_INVALID);
            SetLcdMode(!bGrayscale);	// set new display mode
            SwitchToState(nOldState);
        }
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
    } else if(_tcscmp(_T("settings_port1"), configKey) == 0) {
        BOOL settingsPort1en = (BOOL) intValue1;
        BOOL settingsPort1wr = (BOOL) intValue2;
        // port1
        if (Chipset.Port1Size && supportsRemovablePorts())
        {
            UINT nOldState = SwitchToState(SM_SLEEP);
	        //LOGE("NativeLib_setConfiguration port1 start SwitchToState %d -> SM_SLEEP", nOldState);

	        // save old card status
            BYTE byCardsStatus = Chipset.cards_status;

            // port1 disabled?
            Chipset.cards_status &= ~(PORT1_PRESENT | PORT1_WRITE);
            if (settingsPort1en)
            {
                Chipset.cards_status |= PORT1_PRESENT;
                if (settingsPort1wr)
                    Chipset.cards_status |= PORT1_WRITE;
            }

            // changed card status in slot1?
            if (   ((byCardsStatus ^ Chipset.cards_status) & (PORT1_PRESENT | PORT1_WRITE)) != 0
                   && detectsCardChange()
                    )
            {
                cardInterrupt();
            }
	        //LOGE("NativeLib_setConfiguration port1 end SwitchToState %d", nOldState);
            SwitchToState(nOldState);
	        while (nState!=nNextState) Sleep(0);
        }
    } else if(_tcscmp(_T("settings_port2"), configKey) == 0) {
        LPCTSTR path = intValue1 && configStringValue ? configStringValue : _T("");
        BOOL changeAccess = *path && (BOOL)intValue2 != bPort2Writeable;
        port2ChangeFailed = FALSE;
        if (!supportsRemovablePorts() || (!changeAccess && !_tcscmp(szPort2Filename, path))) {
            settingsPort2en = (BOOL)intValue1;
            settingsPort2wr = (BOOL)intValue2;
        } else if (strlen(path) >= sizeof(szPort2Filename)) {
            port2ChangeFailed = TRUE;
        } else {
            UINT nOldState = SwitchToState(SM_INVALID);
            // Unmapping releases the provider's memory copy. Keep the live card on any short write.
            if (!SaveCard()) {
                port2ChangeFailed = TRUE;
            } else {
                UnmapPort2();
                settingsPort2en = (BOOL)intValue1;
                settingsPort2wr = (BOOL)intValue2;
                _tcscpy(szPort2Filename, path);
                if (cCurrentRomType) {
                    MapPort2(szPort2Filename);
                    if ((changeAccess || Chipset.wPort2Crc != wPort2Crc)
                            && detectsCardChange()) {
                        cardInterrupt();
                    }
                    Chipset.wPort2Crc = wPort2Crc;
                }
            }
            SwitchToState(nOldState);
        }
    } else if(_tcscmp(_T("settings_serial_ports_wire"), configKey) == 0) {
	    const char * newSerialWire = _tcscmp(_T("0000:0000,0"), configStringValue) == 0 ? NO_SERIAL : configStringValue;
	    BOOL serialWireChanged = _tcscmp(szSerialWire, newSerialWire) != 0;
	    _tcsncpy(szSerialWire, newSerialWire, sizeof(szSerialWire));
	    if(CommIsOpen() && serialWireChanged) {
	    	// Not the right thread, but it seems to work.
		    CommOpen(szSerialWire, szSerialIr);
	    }
    } else if(_tcscmp(_T("settings_serial_ports_ir"), configKey) == 0) {
	    const char * newSerialIr = _tcscmp(_T("0000:0000,0"), configStringValue) == 0 ? NO_SERIAL : configStringValue;
	    BOOL serialIrChanged = _tcscmp(szSerialIr, newSerialIr) != 0;
	    _tcsncpy(szSerialIr, newSerialIr, sizeof(szSerialIr));
	    if(CommIsOpen() && serialIrChanged) {
		    // Not the right thread, but it seems to work.
		    CommOpen(szSerialWire, szSerialIr);
	    }
    } else if(_tcscmp(_T("settings_serial_slowdown"), configKey) == 0) {
	    serialPortSlowDown = (BOOL)intValue1;
    }

    if(configKey)
        (*env)->ReleaseStringUTFChars(env, key, configKey);
    if(configStringValue)
        (*env)->ReleaseStringUTFChars(env, stringValue, configStringValue);
}

JNIEXPORT jboolean JNICALL Java_org_emulator_calculator_NativeLib_isPortExtensionPossible(JNIEnv *env, jobject thisz) {
    return supportsRemovablePorts() ? JNI_TRUE : JNI_FALSE;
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
    return 131*nLcdZoom*nGdiXZoom;
}
JNIEXPORT jint JNICALL Java_org_emulator_calculator_NativeLib_getScreenHeight(JNIEnv *env, jobject thisz) {
    return SCREENHEIGHT*nLcdZoom*nGdiYZoom;
}
JNIEXPORT jint JNICALL Java_org_emulator_calculator_NativeLib_getScreenWidthNative(JNIEnv *env, jobject thisz) {
    return 131;
}
JNIEXPORT jint JNICALL Java_org_emulator_calculator_NativeLib_getScreenHeightNative(JNIEnv *env, jobject thisz) {
    return SCREENHEIGHT;
}
JNIEXPORT jint JNICALL Java_org_emulator_calculator_NativeLib_getLCDBackgroundColor(JNIEnv *env, jobject thisz) {
	DWORD dwColor = GetKMLColor(32);
	if (dwColor == 0xFFFFFFFF) { // display.c: #define I 0xFFFFFFFF						// ignore
		// if background color is undefined, use color 0 for compatibility
		dwColor = GetKMLColor(0);
	}
	return (jint)dwColor;
}

JNIEXPORT void JNICALL Java_org_emulator_calculator_NativeLib_commEvent(JNIEnv *env, jclass clazz, jint commId, jint eventMask) {
	commEvent(commId, eventMask);
}
JNIEXPORT jint JNICALL Java_org_emulator_calculator_NativeLib_getFaceOrientation(JNIEnv *env, jclass cls) {
    if (!bDocumentAvail || !FaceAlternateSize(NULL,NULL)) return 0;
    return nBackgroundW > nBackgroundH ? 2 : 1;
}
JNIEXPORT void JNICALL Java_org_emulator_calculator_NativeLib_orientFace(JNIEnv *env, jclass cls, jboolean landscape) {
    if (!bDocumentAvail || !FaceAlternateSize(NULL,NULL) || ((nBackgroundW > nBackgroundH) == !!landscape)) return;
    UINT previous = PauseCalculator();
    FaceFrame *frame = NULL;
    EnterCriticalSection(&csGDILock);
    BOOL changed = FaceSwitchOrientation(&frame);
    LeaveCriticalSection(&csGDILock);
    if (changed) {
        mainViewResizeCallback(nBackgroundW,nBackgroundH);
        draw();
    }
    ResumeCalculator(previous);
}
