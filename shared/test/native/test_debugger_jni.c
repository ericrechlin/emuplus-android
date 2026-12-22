// Host JNI + multi-threaded concurrency test for android-debugger.c linked
// directly against the production core engine.c, disasm.c, and dismem.c.
//
// Tests:
//   1. JNI lifecycle, stop/run, registers, changed-register bitmask, register edit + PCHANGED
//   2. Core DISASM.C disassembly in both HP and Class mnemonic syntaxes
//   3. Step Into, Step Over (GOSUB/GOSUBL/GOSBVL + non-call), Step Out, Run To
//   4. Code breakpoints, memory Read/Write/Access breakpoints, RPL breakpoints (48/42/28)
//   5. Memory maps (core DISMEM.C), MMU read/write, read-only module views
//   6. Breakpoint list persistence and backup/restore
//   7. Break while running and in SHUTDN, then reopen against the live WorkerThread
//
// GPL-2.0-or-later.

#define _GNU_SOURCE
#include <assert.h>
#include <jni.h>
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sched.h>
#include <time.h>
#include <unistd.h>

// Include core headers and declarations.
#include "core/pch.h"
#include "emu.h"
#include "core/debugger.h"
#include "core/Opcodes.h"
#include "core/io.h"
#include "win32-layer.h"
#include "win32-io.h"

// ---- Fake host JNIEnv ------------------------------------------------------

typedef struct HostObj {
	int kind; // 1=int[], 2=String, 3=Object[]
	jsize len;
	jint *ints;
	char *str;
	struct HostObj **objs;
} HostObj;

static HostObj *alloc_obj(int kind) {
	HostObj *o = (HostObj *)calloc(1, sizeof(HostObj));
	assert(o != NULL);
	o->kind = kind;
	return o;
}

static void free_obj(jobject jo) {
	HostObj *o = (HostObj *)jo;
	if (!o) return;
	if (o->kind == 1) free(o->ints);
	else if (o->kind == 2) free(o->str);
	else if (o->kind == 3) {
		for (jsize i = 0; i < o->len; ++i) free_obj((jobject)o->objs[i]);
		free(o->objs);
	}
	free(o);
}

static jclass jni_FindClass(JNIEnv *env, const char *name) {
	(void)env; (void)name;
	return (jclass)alloc_obj(0);
}

static jintArray jni_NewIntArray(JNIEnv *env, jsize len) {
	(void)env;
	HostObj *o = alloc_obj(1);
	o->len = len;
	o->ints = (jint *)calloc((size_t)(len > 0 ? len : 1), sizeof(jint));
	return (jintArray)o;
}

static void jni_SetIntArrayRegion(JNIEnv *env, jintArray arr, jsize start, jsize len, const jint *buf) {
	(void)env;
	HostObj *o = (HostObj *)arr;
	assert(o && o->kind == 1 && start >= 0 && start + len <= o->len);
	memcpy(o->ints + start, buf, (size_t)len * sizeof(jint));
}

static jstring jni_NewStringUTF(JNIEnv *env, const char *utf) {
	(void)env;
	HostObj *o = alloc_obj(2);
	o->str = strdup(utf ? utf : "");
	return (jstring)o;
}

static const char *jni_GetStringUTFChars(JNIEnv *env, jstring s, jboolean *isCopy) {
	(void)env;
	if (isCopy) *isCopy = JNI_FALSE;
	HostObj *o = (HostObj *)s;
	return (o && o->kind == 2) ? o->str : NULL;
}

static void jni_ReleaseStringUTFChars(JNIEnv *env, jstring s, const char *chars) {
	(void)env; (void)s; (void)chars;
}

static jobjectArray jni_NewObjectArray(JNIEnv *env, jsize len, jclass cls, jobject init) {
	(void)env; (void)cls; (void)init;
	HostObj *o = alloc_obj(3);
	o->len = len;
	o->objs = (HostObj **)calloc((size_t)(len > 0 ? len : 1), sizeof(HostObj *));
	return (jobjectArray)o;
}

static void jni_SetObjectArrayElement(JNIEnv *env, jobjectArray arr, jsize idx, jobject val) {
	(void)env;
	HostObj *o = (HostObj *)arr;
	assert(o && o->kind == 3 && idx >= 0 && idx < o->len);
	// Retain a copy since caller deletes local ref after setting element.
	HostObj *src = (HostObj *)val;
	if (src && src->kind == 2) {
		HostObj *dup = alloc_obj(2);
		dup->str = strdup(src->str);
		o->objs[idx] = dup;
	}
}

static void jni_DeleteLocalRef(JNIEnv *env, jobject ref) {
	(void)env;
	free_obj(ref);
}

static struct JNINativeInterface_ g_jni_fns;
static const struct JNINativeInterface_ *g_jni_ptr = &g_jni_fns;
static JNIEnv *g_env = &g_jni_ptr;

static void init_host_jni(void) {
	memset(&g_jni_fns, 0, sizeof(g_jni_fns));
	g_jni_fns.FindClass = jni_FindClass;
	g_jni_fns.NewIntArray = jni_NewIntArray;
	g_jni_fns.SetIntArrayRegion = jni_SetIntArrayRegion;
	g_jni_fns.NewStringUTF = jni_NewStringUTF;
	g_jni_fns.GetStringUTFChars = jni_GetStringUTFChars;
	g_jni_fns.ReleaseStringUTFChars = jni_ReleaseStringUTFChars;
	g_jni_fns.NewObjectArray = jni_NewObjectArray;
	g_jni_fns.SetObjectArrayElement = jni_SetObjectArrayElement;
	g_jni_fns.DeleteLocalRef = jni_DeleteLocalRef;
}

// ---- Shared Win32 synchronization and host file primitives -----------------

static int jniDetachCurrentThread(void) { return 0; }

// Observe the worker at the two real waits. NotifyDebugger runs just before
// the debug wait, so the UI thread must not resume it until we check for
// a leftover wakeup from SuspendDebugger or a previous session.
#define WaitForSingleObject host_wait
#include "win32-sync.inc"
#undef WaitForSingleObject

static HANDLE parked, progress;

DWORD WaitForSingleObject(HANDLE handle, DWORD milliseconds) {
	if (handle == hEventShutdn) {
		// The first wait acknowledges startup. Later SM_INVALID waits are
		// internal state switches. Only a real SHUTDN runs in SM_RUN.
		static BOOL starting = TRUE;
		if (starting || nState == SM_RUN) assert(SetEvent(progress));
		starting = FALSE;
	} else if (handle == hEventDebug) {
		assert(host_wait(handle, 0) == WAIT_TIMEOUT);
		assert(SetEvent(parked));
	}
	return host_wait(handle, milliseconds);
}

BOOL CloseHandle(HANDLE hObject) {
	if (hObject->handleType == HANDLE_TYPE_EVENT) closeEvent(hObject);
	else if (hObject->handleType == HANDLE_TYPE_THREAD) closeThread(hObject);
	else abort();
	return TRUE;
}

#ifdef EMUPLUS_PORT_ANDROID
VOID KeyboardFinish(VOID) {}		// no keys wait here
#endif
void Sleep(int ms) {
	if (ms <= 0) {
		sched_yield();
		return;
	}
	struct timespec ts = { ms / 1000, (ms % 1000) * 1000000L };
	nanosleep(&ts, NULL);
}

BOOL QueryPerformanceFrequency(PLARGE_INTEGER l) {
	l->QuadPart = 10000000;
	return TRUE;
}

BOOL QueryPerformanceCounter(PLARGE_INTEGER l) {
	struct timespec ts;
	clock_gettime(CLOCK_MONOTONIC, &ts);
	l->QuadPart = (uint64_t)ts.tv_sec * 10000000ULL + (uint64_t)(ts.tv_nsec / 100ULL);
	return TRUE;
}

DWORD timeGetTime(VOID) {
	struct timespec ts;
	clock_gettime(CLOCK_MONOTONIC, &ts);
	return (DWORD)(ts.tv_sec * 1000ULL + ts.tv_nsec / 1000000ULL);
}

void InitializeCriticalSection(CRITICAL_SECTION *cs) {
	pthread_mutexattr_t attr;
	pthread_mutexattr_init(&attr);
	pthread_mutexattr_settype(&attr, PTHREAD_MUTEX_RECURSIVE);
	pthread_mutex_init(cs, &attr);
	pthread_mutexattr_destroy(&attr);
}

void EnterCriticalSection(CRITICAL_SECTION *cs) { pthread_mutex_lock(cs); }
void LeaveCriticalSection(CRITICAL_SECTION *cs) { pthread_mutex_unlock(cs); }

BOOL ReadFile(HANDLE hFile, LPVOID lpBuffer, DWORD nToRead, LPDWORD lpRead, LPOVERLAPPED ov) {
	(void)ov;
	return win32TransferResult(read(hFile->fileDescriptor, lpBuffer, nToRead), lpRead);
}

BOOL WriteFile(HANDLE hFile, LPCVOID lpBuffer, DWORD nToWrite, LPDWORD lpWritten, LPOVERLAPPED ov) {
	(void)ov;
	return win32TransferResult(write(hFile->fileDescriptor, lpBuffer, nToWrite), lpWritten);
}

// ---- Core environment & Saturn test VM -------------------------------------

CRITICAL_SECTION csGDILock, csLcdLock, csKeyLock, csIOLock, csT1Lock, csT2Lock, csSlowLock, csDbgLock;
#if EMUXX == 28 || EMUXX == 71
CRITICAL_SECTION csTLock;
#endif
HANDLE hThread = NULL;
HANDLE hEventShutdn = NULL;

BOOL bDocumentAvail = TRUE;
BYTE cCurrentRomType =
#if EMUXX == 48
	'G';
#elif EMUXX == 42
	'L';
#elif EMUXX == 28
	'P';
#else
	'T';
#endif

// 1 MB nibble address space (20-bit Saturn)
static BYTE g_mem[1024 * 1024];
LPBYTE pbyRom = g_mem;
DWORD dwRomSize = 512 * 1024; // 256 KB ROM (512K nibbles)

#if EMUXX == 48
LPBYTE Port0 = g_mem + 0x80000;
LPBYTE Port1 = NULL;
LPBYTE Port2 = NULL;
LPBYTE pbyPort2 = NULL;
DWORD dwPort2Size = 0;
BOOL bPort2Writeable = FALSE;
BOOL bGrayscale = FALSE;
BYTE disp = 0;
LPBYTE RMap[256];
LPBYTE WMap[256];
static BYTE dummy_line_counter(VOID) { return 0; }
static VOID dummy_start_disp(BYTE b) { (void)b; }
static VOID dummy_stop_disp(VOID) {}
BYTE (*GetLineCounter)(VOID) = dummy_line_counter;
VOID (*StartDisplay)(BYTE byInitial) = dummy_start_disp;
VOID (*StopDisplay)(VOID) = dummy_stop_disp;
VOID UpdateContrast(BYTE c) { (void)c; }
VOID UpdateMainDisplay(VOID) {}
VOID UpdateMenuDisplay(VOID) {}
VOID UpdateDisplayPointers(VOID) {}
VOID RefreshDisp0(VOID) {}
VOID UpdateAnnunciators(DWORD m) { (void)m; }
VOID SetHP48Time(VOID) {}
VOID RomSwitch(DWORD bank) { (void)bank; }
VOID IOBit(DWORD d, BYTE b, BOOL s) { (void)d; (void)b; (void)s; }
BOOL CommIsOpen(VOID) { return FALSE; }
BOOL CommOpen(LPTSTR w, LPTSTR ir) { (void)w; (void)ir; return FALSE; }
VOID CommClose(VOID) {}
VOID StartTimers(VOID) {}
VOID StopTimers(VOID) {}
VOID StartBatMeasure(VOID) {}
VOID StopBatMeasure(VOID) {}
VOID Map(BYTE a, BYTE b) { (void)a; (void)b; }
enum MMUMAP MapData(DWORD d) { return d < 0x80000 ? M_ROM : M_RAM; }
#elif EMUXX == 42
LPBYTE mNCE2 = g_mem + 0x80000;
LPBYTE mNCE3 = NULL;
LPBYTE sNCE2 = NULL;
LPBYTE sNCE3 = NULL;
UINT nCurrentHardware = HDW_LEWIS;
DWORD dwPageBits = 8;
DWORD dwAddrBits = 12;
DWORD dwAddrSize = 1 << 12;
LPBYTE RMap[1 << 11];
LPBYTE WMap[1 << 11];
static VOID dummy_map(WORD a, WORD b) { (void)a; (void)b; }
static VOID dummy_contrast(VOID) {}
VOID (*fnMap)(WORD a, WORD b) = dummy_map;
VOID (*UpdateContrast)(VOID) = dummy_contrast;
VOID StartDisplay(VOID) {}
VOID StopDisplay(VOID) {}
VOID SetHPTime(VOID) {}
VOID StartTimers(enum CHIP c) { (void)c; }
VOID StopTimers(enum CHIP c) { (void)c; }
VOID StartTimerBert(VOID) {}
VOID StopTimerBert(VOID) {}
VOID StartBatMeasure(VOID) {}
VOID StopBatMeasure(VOID) {}
enum MMUMAP MapData(DWORD d) { return d < 0x80000 ? M_ROM : M_NCE2; }
#elif EMUXX == 28
LPBYTE RMap[1 << PAGE_BITS];
LPBYTE WMap[1 << PAGE_BITS];
VOID UpdateContrast(BYTE c) { (void)c; }
VOID UpdateMainDisplay(VOID) {}
VOID UpdateAnnunciators(DWORD m) { (void)m; }
VOID StartDisplay(VOID) {}
VOID StopDisplay(VOID) {}
VOID SetHPTime(VOID) {}
VOID StartTimers(enum CHIP c) { (void)c; }
VOID StopTimers(enum CHIP c) { (void)c; }
VOID Map(WORD a, WORD b) { (void)a; (void)b; }
enum MMUMAP MapData(DWORD d) { return d < 0x80000 ? M_ROM : M_RAMM; }
#else // EMUXX == 71
LPBYTE RMap[1 << PAGE_BITS];
LPBYTE WMap[1 << PAGE_BITS];
VOID UpdateContrast(VOID) {}
VOID UpdateMainDisplay(VOID) {}
VOID UpdateAnnunciators(DWORD m) { (void)m; }
VOID StartDisplay(VOID) {}
VOID StopDisplay(VOID) {}
VOID SetHPTime(VOID) {}
VOID StartTimers(VOID) {}
VOID StopTimers(VOID) {}
VOID Map(DWORD a, DWORD b) { (void)a; (void)b; }
#endif

LRESULT OnToolMacroStop(VOID) { return 0; }
LPCTSTR RplGetName(DWORD dwAddr) { (void)dwAddr; return NULL; }

UINT F_s[16] = { 0, 0, 2, 0, 15, 3, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 };
UINT F_l[16] = { 1, 1, 1, 3, 1, 12, 2, 16, 1, 1, 1, 1, 1, 1, 1, 5 };

VOID Npeek(BYTE *a, DWORD d, UINT s) {
	for (UINT i = 0; i < s; ++i) a[i] = g_mem[(d + i) & 0xFFFFFu] & 0xF;
}

VOID Nwrite(BYTE *a, DWORD d, UINT s) {
	for (UINT i = 0; i < s; ++i) g_mem[(d + i) & 0xFFFFFu] = a[i] & 0xF;
}

DWORD Read5(DWORD d) {
	DWORD v = 0;
	for (int i = 4; i >= 0; --i) v = (v << 4) | (g_mem[(d + (DWORD)i) & 0xFFFFFu] & 0xF);
	return v;
}

static void write_nibbles(DWORD addr, const char *hex) {
	for (size_t i = 0; hex[i] != '\0'; ++i) {
		char c = hex[i];
		BYTE v = (c >= '0' && c <= '9') ? (BYTE)(c - '0') :
		         (c >= 'A' && c <= 'F') ? (BYTE)(c - 'A' + 10) : (BYTE)(c - 'a' + 10);
		g_mem[(addr + (DWORD)i) & 0xFFFFFu] = v;
	}
}

// Real Saturn instruction evaluator for the opcodes in our test program.
VOID EvalOpcode(LPBYTE I) {
	Chipset.cycles += 5;
	if (I[0] == 0x0 && I[1] == 0x1) { // RTN
		Chipset.rstkp = (Chipset.rstkp - 1) & 7;
		Chipset.pc = Chipset.rstk[Chipset.rstkp] & 0xFFFFFu;
		return;
	}
	if (I[0] == 0x0 && I[1] == 0x4) { // SETHEX
		Chipset.mode_dec = FALSE;
		Chipset.pc = (Chipset.pc + 2) & 0xFFFFFu;
		if (Chipset.pc == 0x00502 || Chipset.pc == 0x00512) assert(SetEvent(progress));
		return;
	}
	if (I[0] == 0x0 && I[1] == 0x5) { // SETDEC
		Chipset.mode_dec = TRUE;
		Chipset.pc = (Chipset.pc + 2) & 0xFFFFFu;
		return;
	}
	if (I[0] == 0x0 && I[1] == 0xF) { // SHUTDN
		Chipset.pc = (Chipset.pc + 2) & 0xFFFFFu;
		Chipset.Shutdn = TRUE;
		bInterrupt = TRUE;
		return;
	}
	if (I[0] == 0x1 && I[1] == 0x4 && I[2] == 0x0) { // DAT0=A A (write 5 nibbles at D0)
		Nwrite(Chipset.A, Chipset.d0, 5);
		Chipset.pc = (Chipset.pc + 3) & 0xFFFFFu;
		return;
	}
	if (I[0] == 0x1 && I[1] == 0x4 && I[2] == 0x2) { // A=DAT0 A (read 5 nibbles at D0)
		Npeek(Chipset.A, Chipset.d0, 5);
		Chipset.pc = (Chipset.pc + 3) & 0xFFFFFu;
		return;
	}
	if (I[0] == 0x2) { // P= n
		Chipset.P = I[1] & 0xF;
		PCHANGED;
		Chipset.pc = (Chipset.pc + 2) & 0xFFFFFu;
		return;
	}
	if (I[0] == 0x6) { // GOTO rel3
		int rel = (int)(I[1] | (I[2] << 4) | (I[3] << 8));
		if (rel & 0x800) rel -= 0x1000;
		Chipset.pc = (DWORD)((int)Chipset.pc + 1 + rel) & 0xFFFFFu;
		return;
	}
	if (I[0] == 0x7 || (I[0] == 0x8 && (I[1] == 0xE || I[1] == 0xF))) {
		DWORD next, target;
		if (I[0] == 0x7) { // GOSUB rel3
			next = Chipset.pc + 4;
			int rel = I[1] | (I[2] << 4) | (I[3] << 8);
			target = next + (rel & 0x800 ? rel - 0x1000 : rel);
		} else if (I[1] == 0xE) { // GOSUBL rel4
			next = Chipset.pc + 6;
			target = next + (int16_t)Read5(Chipset.pc + 2);
		} else { // GOSBVL addr5
			next = Chipset.pc + 7;
			target = Read5(Chipset.pc + 2);
		}
		Chipset.rstk[Chipset.rstkp & 7] = next & 0xFFFFFu;
		Chipset.rstkp = (Chipset.rstkp + 1) & 7;
		Chipset.pc = target & 0xFFFFFu;
		return;
	}
	if (I[0] == 0x8 && I[1] == 0x0 && I[2] == 0x8 && I[3] == 0xC) { // PC=(A)
		DWORD ptr = 0;
		for (int k = 4; k >= 0; --k) ptr = (ptr << 4) | (Chipset.A[k] & 0xF);
		Chipset.pc = Read5(ptr) & 0xFFFFFu;
		return;
	}
	if (I[0] == 0xC && I[1] == 0x2) // mutate A
		Chipset.A[0] = (Chipset.A[0] + 1) & 0xF;
	Chipset.pc = (Chipset.pc + 2) & 0xFFFFFu;
}

// ---- JNI prototypes from android-debugger.c --------------------------------

extern jboolean JNICALL Java_org_emulator_calculator_DebuggerNative_dbgOpen(JNIEnv *, jclass, jboolean);
extern void     JNICALL Java_org_emulator_calculator_DebuggerNative_dbgClose(JNIEnv *, jclass);
extern jboolean JNICALL Java_org_emulator_calculator_DebuggerNative_dbgIsActive(JNIEnv *, jclass);
extern jboolean JNICALL Java_org_emulator_calculator_DebuggerNative_dbgIsStopped(JNIEnv *, jclass);
extern jboolean JNICALL Java_org_emulator_calculator_DebuggerNative_dbgWaitForStop(JNIEnv *, jclass, jint);
extern jboolean JNICALL Java_org_emulator_calculator_DebuggerNative_dbgRun(JNIEnv *, jclass);
extern jboolean JNICALL Java_org_emulator_calculator_DebuggerNative_dbgStepInto(JNIEnv *, jclass);
extern jboolean JNICALL Java_org_emulator_calculator_DebuggerNative_dbgStepOver(JNIEnv *, jclass);
extern jboolean JNICALL Java_org_emulator_calculator_DebuggerNative_dbgStepOut(JNIEnv *, jclass);
extern jboolean JNICALL Java_org_emulator_calculator_DebuggerNative_dbgRunTo(JNIEnv *, jclass, jint);
extern jboolean JNICALL Java_org_emulator_calculator_DebuggerNative_dbgBreak(JNIEnv *, jclass);
extern jboolean JNICALL Java_org_emulator_calculator_DebuggerNative_dbgSupportsRpl(JNIEnv *, jclass);
extern jintArray JNICALL Java_org_emulator_calculator_DebuggerNative_dbgGetRegs(JNIEnv *, jclass);
extern jboolean JNICALL Java_org_emulator_calculator_DebuggerNative_dbgSetReg(JNIEnv *, jclass, jint, jint);
extern jobjectArray JNICALL Java_org_emulator_calculator_DebuggerNative_dbgDisassemble(JNIEnv *, jclass, jint, jint, jboolean);
extern jintArray JNICALL Java_org_emulator_calculator_DebuggerNative_dbgGetBreakpoints(JNIEnv *, jclass);
extern jint     JNICALL Java_org_emulator_calculator_DebuggerNative_dbgAddBreakpoint(JNIEnv *, jclass, jint, jint);
extern jboolean JNICALL Java_org_emulator_calculator_DebuggerNative_dbgToggleCodeBreakpoint(JNIEnv *, jclass, jint);
extern jboolean JNICALL Java_org_emulator_calculator_DebuggerNative_dbgSetBreakpointEnabled(JNIEnv *, jclass, jint, jboolean);
extern jboolean JNICALL Java_org_emulator_calculator_DebuggerNative_dbgRemoveBreakpoint(JNIEnv *, jclass, jint);
extern void     JNICALL Java_org_emulator_calculator_DebuggerNative_dbgClearBreakpoints(JNIEnv *, jclass);
extern jobjectArray JNICALL Java_org_emulator_calculator_DebuggerNative_dbgGetMemMaps(JNIEnv *, jclass);
extern jboolean JNICALL Java_org_emulator_calculator_DebuggerNative_dbgSetMemMap(JNIEnv *, jclass, jint);
extern jstring  JNICALL Java_org_emulator_calculator_DebuggerNative_dbgReadMem(JNIEnv *, jclass, jint, jint);
extern jint     JNICALL Java_org_emulator_calculator_DebuggerNative_dbgWriteMem(JNIEnv *, jclass, jint, jstring);

static int get_pc(void) {
	jintArray arr = Java_org_emulator_calculator_DebuggerNative_dbgGetRegs(g_env, NULL);
	assert(arr != NULL);
	HostObj *o = (HostObj *)arr;
	int pc = o->ints[0];
	free_obj((jobject)arr);
	return pc;
}

static void wait_for_stop(void) {
	assert(Java_org_emulator_calculator_DebuggerNative_dbgWaitForStop(g_env, NULL, 2000) == JNI_TRUE);
	assert(host_wait(parked, 2000) == WAIT_OBJECT_0);
	assert(Java_org_emulator_calculator_DebuggerNative_dbgIsStopped(g_env, NULL) == JNI_TRUE);
}

static void wait_at(int pc) {
	wait_for_stop();
	assert(get_pc() == pc);
}

static void init_vm(void) {
	InitializeCriticalSection(&csGDILock);
	InitializeCriticalSection(&csLcdLock);
	InitializeCriticalSection(&csKeyLock);
	InitializeCriticalSection(&csIOLock);
	InitializeCriticalSection(&csT1Lock);
	InitializeCriticalSection(&csT2Lock);
	InitializeCriticalSection(&csSlowLock);
	InitializeCriticalSection(&csDbgLock);
#if EMUXX == 28 || EMUXX == 71
	InitializeCriticalSection(&csTLock);
#endif
	memset(g_mem, 0, sizeof(g_mem));
	memset(&Chipset, 0, sizeof(Chipset));
#if EMUXX == 48
	Chipset.Port0Size = 128; // 128 KB RAM -> 262144 nibbles
	for (int i = 0; i < 256; ++i) RMap[i] = WMap[i] = g_mem + (i << 12);
#elif EMUXX == 42
	Chipset.RomSize = dwRomSize;
	Chipset.RomMask = 0x7FFFF;
	Chipset.NCE2Size = 128 * 1024;
	Chipset.NCE2Mask = 0x1FFFF;
	for (int i = 0; i < (1 << 8); ++i) RMap[i] = WMap[i] = g_mem + (i << 12);
#elif EMUXX == 28
	for (int i = 0; i < (1 << PAGE_BITS); ++i) RMap[i] = WMap[i] = g_mem + (i << 10);
#else // EMUXX == 71: Emu71+ pages are 1 << ADDR_BITS nibbles
	for (int i = 0; i < (1 << PAGE_BITS); ++i) RMap[i] = WMap[i] = g_mem + (i << ADDR_BITS);
#endif

	// SETHEX, P=3, GOSBVL 00200, DAT0=A, A=DAT0, SETDEC, mutate A, GOTO 00100.
	write_nibbles(0x00100, "04" "23" "8F00200" "140" "142" "05" "C2" "6AEF");
	// Two relative calls to the same subroutine (P=7, mutate A, RTN).
	write_nibbles(0x00120, "7CD0" "8E6D00");
	write_nibbles(0x00200, "27C201");
	write_nibbles(0x00300, "0F6DFF"); // SHUTDN, GOTO 00300
	write_nibbles(0x00500, "046FFF"); // SETHEX, loop at 00502 until Break
	write_nibbles(0x00510, "046DEB"); // SETHEX, GOTO 00100 after startup or close

	// RPL test stub at 0x00400:
	//   00400: 808C        PC=(A)  (with A=00420, [00420] = 00430)
	//   00420: 03400       pointer -> 00430
	//   00430: 04          SETHEX
	//   00432: 6DFF        GOTO 00430
	// 003FE: 04 SETHEX is the lead-in: a resumed CPU executes its first
	// instruction before the debugger checks again, so PC=(A) must come second.
	write_nibbles(0x003FE, "04");
	write_nibbles(0x00400, "808C");
	write_nibbles(0x00420, "03400");
	write_nibbles(0x00430, "046DFF");

	Chipset.pc = 0x00510;
	Chipset.d0 = 0x80010;
	Chipset.d1 = 0x80020;

	bEnableSlow = FALSE;
	bRealSpeed = FALSE;
	parked = CreateEvent(NULL, FALSE, FALSE, NULL);
	progress = CreateEvent(NULL, FALSE, FALSE, NULL);
	hEventShutdn = CreateEvent(NULL, FALSE, FALSE, NULL);
	assert(parked && progress && hEventShutdn);
	nState = SM_RUN;
	nNextState = SM_INVALID;
	DWORD tid = 0;
	hThread = CreateThread(NULL, 0, (LPTHREAD_START_ROUTINE)WorkerThread, NULL, 0, &tid);
	assert(hThread);
	assert(host_wait(progress, 2000) == WAIT_OBJECT_0 && nState == SM_INVALID);
	SwitchToState(SM_RUN);
	assert(host_wait(progress, 2000) == WAIT_OBJECT_0 && nState == SM_RUN);
}

static void test_disasm_and_regs(void) {
	assert(Java_org_emulator_calculator_DebuggerNative_dbgOpen(g_env, NULL, JNI_TRUE) == JNI_TRUE);
	wait_for_stop();

	// Set PC=00100, D0=80010, D1=80020, P=5 and verify PCHANGED + readback.
	assert(Java_org_emulator_calculator_DebuggerNative_dbgSetReg(g_env, NULL, 0, 0x00100) == JNI_TRUE);
	assert(Java_org_emulator_calculator_DebuggerNative_dbgSetReg(g_env, NULL, 1, 0x80010) == JNI_TRUE);
	assert(Java_org_emulator_calculator_DebuggerNative_dbgSetReg(g_env, NULL, 2, 0x80020) == JNI_TRUE);
	assert(Java_org_emulator_calculator_DebuggerNative_dbgSetReg(g_env, NULL, 3, 5) == JNI_TRUE);
	assert(F_s[0] == 5 && F_l[1] == 6);

	jintArray regs = Java_org_emulator_calculator_DebuggerNative_dbgGetRegs(g_env, NULL);
	assert(regs != NULL);
	HostObj *ro = (HostObj *)regs;
	assert(ro->len == 179);
	assert(ro->ints[0] == 0x00100);
	assert(ro->ints[1] == 0x80010);
	assert(ro->ints[2] == 0x80020);
	assert(ro->ints[161] == 5);
	free_obj((jobject)regs);

	// Disassemble in HP and Class modes via core DISASM.C.
	jobjectArray hp = Java_org_emulator_calculator_DebuggerNative_dbgDisassemble(g_env, NULL, 0x00100, 6, JNI_FALSE);
	jobjectArray cl = Java_org_emulator_calculator_DebuggerNative_dbgDisassemble(g_env, NULL, 0x00100, 6, JNI_TRUE);
	assert(hp != NULL && cl != NULL);
	HostObj *hpo = (HostObj *)hp;
	HostObj *clo = (HostObj *)cl;
	assert(hpo->len == 6 && clo->len == 6);
	assert(strncmp(hpo->objs[0]->str, "00100\t", 6) == 0);
	assert(strncmp(hpo->objs[2]->str, "00104\t", 6) == 0);
	assert(strstr(hpo->objs[2]->str, "GOSBVL") != NULL);
	assert(strcmp(hpo->objs[2]->str, clo->objs[2]->str) != 0); // HP vs Class syntax differs
	free_obj((jobject)hp);
	free_obj((jobject)cl);
	printf("PASS disasm_and_regs (EMUXX=%d)\n", EMUXX);
}

static void test_step_into_over_out_runto(void) {
	// Start at 00100 (SETHEX)
	assert(Java_org_emulator_calculator_DebuggerNative_dbgSetReg(g_env, NULL, 0, 0x00100) == JNI_TRUE);
	// Step Into -> 00102 (P= 3)
	assert(Java_org_emulator_calculator_DebuggerNative_dbgStepInto(g_env, NULL) == JNI_TRUE);
	wait_at(0x00102);

	// Step Over on non-call (P= 3) -> acts like Step Into -> 00104 (GOSBVL 00200), P changed to 3
	assert(Java_org_emulator_calculator_DebuggerNative_dbgStepOver(g_env, NULL) == JNI_TRUE);
	wait_at(0x00104);
	jintArray regs = Java_org_emulator_calculator_DebuggerNative_dbgGetRegs(g_env, NULL);
	HostObj *ro = (HostObj *)regs;
	assert(ro->ints[161] == 3);
	assert((ro->ints[176] & (1 << 12)) != 0); // CHG_P highlighted!
	free_obj((jobject)regs);

	// Each call encoding must step over the entire subroutine.
	const struct { int call, next; } calls[] = {
		{ 0x00104, 0x0010B }, { 0x00120, 0x00124 }, { 0x00124, 0x0012A }
	};
	for (size_t i = 0; i < sizeof calls / sizeof calls[0]; ++i) {
		assert(Java_org_emulator_calculator_DebuggerNative_dbgSetReg(g_env, NULL, 0, calls[i].call) == JNI_TRUE);
		assert(Java_org_emulator_calculator_DebuggerNative_dbgStepOver(g_env, NULL) == JNI_TRUE);
		wait_at(calls[i].next);
	}

	// Now Step Into GOSBVL 00200 -> lands at 00200, then Step Out -> returns to 0010B!
	assert(Java_org_emulator_calculator_DebuggerNative_dbgSetReg(g_env, NULL, 0, 0x00104) == JNI_TRUE);
	assert(Java_org_emulator_calculator_DebuggerNative_dbgStepInto(g_env, NULL) == JNI_TRUE);
	wait_at(0x00200);
	assert(Java_org_emulator_calculator_DebuggerNative_dbgStepOut(g_env, NULL) == JNI_TRUE);
	wait_at(0x0010B);

	// Run To 00113
	assert(Java_org_emulator_calculator_DebuggerNative_dbgRunTo(g_env, NULL, 0x00113) == JNI_TRUE);
	wait_at(0x00113);
	printf("PASS step_into_over_out_runto (EMUXX=%d)\n", EMUXX);
}

static void check_breakpoint_pair(void) {
	const jint expected[] = { 1, BP_EXEC, 0x00104, 1, BP_ACCESS, 0x80010 };
	HostObj *list = (HostObj *)Java_org_emulator_calculator_DebuggerNative_dbgGetBreakpoints(g_env, NULL);
	assert(list && list->len == 6 && !memcmp(list->ints, expected, sizeof expected));
	free_obj((jobject)list);
}

static void round_trip_breakpoints(void) {
	FILE *temp = tmpfile();
	assert(temp);
	struct _HANDLE file = { .handleType = HANDLE_TYPE_FILE, .fileDescriptor = fileno(temp) };
#if EMUXX == 71
	assert(SaveBreakpointList(&file) == TRUE);
#else
	SaveBreakpointList(&file);
#endif
	Java_org_emulator_calculator_DebuggerNative_dbgClearBreakpoints(g_env, NULL);
	assert(lseek(file.fileDescriptor, 0, SEEK_SET) == 0);
	LoadBreakpointList(&file);
	fclose(temp);
}

static void test_breakpoints_and_memory(void) {
	Java_org_emulator_calculator_DebuggerNative_dbgClearBreakpoints(g_env, NULL);

	// Code breakpoint at 00111
	assert(Java_org_emulator_calculator_DebuggerNative_dbgAddBreakpoint(g_env, NULL, BP_EXEC, 0x00111) == 0);
	// Duplicate returns same index
	assert(Java_org_emulator_calculator_DebuggerNative_dbgAddBreakpoint(g_env, NULL, BP_EXEC, 0x00111) == 0);
	assert(Java_org_emulator_calculator_DebuggerNative_dbgSetReg(g_env, NULL, 0, 0x00100) == JNI_TRUE);
	assert(Java_org_emulator_calculator_DebuggerNative_dbgRun(g_env, NULL) == JNI_TRUE);
	wait_at(0x00111);

	// Toggle disabled -> re-enable -> remove
	assert(Java_org_emulator_calculator_DebuggerNative_dbgSetBreakpointEnabled(g_env, NULL, 0, JNI_FALSE) == JNI_TRUE);
	assert(Java_org_emulator_calculator_DebuggerNative_dbgToggleCodeBreakpoint(g_env, NULL, 0x00111) == JNI_TRUE);
	jintArray bpa = Java_org_emulator_calculator_DebuggerNative_dbgGetBreakpoints(g_env, NULL);
	assert(((HostObj *)bpa)->len == 3 && ((HostObj *)bpa)->ints[0] == 1);
	free_obj((jobject)bpa);
	assert(Java_org_emulator_calculator_DebuggerNative_dbgToggleCodeBreakpoint(g_env, NULL, 0x00111) == JNI_FALSE);
	bpa = Java_org_emulator_calculator_DebuggerNative_dbgGetBreakpoints(g_env, NULL);
	assert(((HostObj *)bpa)->len == 0);
	free_obj((jobject)bpa);

	// DAT0=A writes five nibbles starting at 80010, then A=DAT0 reads them.
	const struct { int type, address, pc; } watchpoints[] = {
		{ BP_WRITE, 0x80012, 0x0010B }, { BP_READ, 0x80014, 0x0010E },
		{ BP_ACCESS, 0x80010, 0x0010B }
	};
	for (size_t i = 0; i < sizeof watchpoints / sizeof watchpoints[0]; ++i) {
		Java_org_emulator_calculator_DebuggerNative_dbgClearBreakpoints(g_env, NULL);
		assert(Java_org_emulator_calculator_DebuggerNative_dbgAddBreakpoint(
				g_env, NULL, watchpoints[i].type, watchpoints[i].address) == 0);
		assert(Java_org_emulator_calculator_DebuggerNative_dbgSetReg(g_env, NULL, 0, 0x00100) == JNI_TRUE);
		assert(Java_org_emulator_calculator_DebuggerNative_dbgRun(g_env, NULL) == JNI_TRUE);
		wait_at(watchpoints[i].pc);
	}

#if EMUXX != 71
	assert(Java_org_emulator_calculator_DebuggerNative_dbgSupportsRpl(g_env, NULL) == JNI_TRUE);
	Java_org_emulator_calculator_DebuggerNative_dbgClearBreakpoints(g_env, NULL);
	// Set A = 00420, PC = 003FE (SETHEX, then PC=(A) at 00400), BP_RPL at 00420 -> stops at 00430!
	Chipset.A[0] = 0x0; Chipset.A[1] = 0x2; Chipset.A[2] = 0x4; Chipset.A[3] = 0x0; Chipset.A[4] = 0x0;
	assert(Java_org_emulator_calculator_DebuggerNative_dbgAddBreakpoint(g_env, NULL, BP_RPL, 0x00420) == 0);
	assert(Java_org_emulator_calculator_DebuggerNative_dbgSetReg(g_env, NULL, 0, 0x003FE) == JNI_TRUE);
	assert(Java_org_emulator_calculator_DebuggerNative_dbgRun(g_env, NULL) == JNI_TRUE);
	wait_at(0x00430);
#else
	assert(Java_org_emulator_calculator_DebuggerNative_dbgSupportsRpl(g_env, NULL) == JNI_FALSE);
#endif

	// Persistence + Backup/Restore
	Java_org_emulator_calculator_DebuggerNative_dbgClearBreakpoints(g_env, NULL);
	assert(Java_org_emulator_calculator_DebuggerNative_dbgAddBreakpoint(g_env, NULL, BP_EXEC, 0x00104) == 0);
	assert(Java_org_emulator_calculator_DebuggerNative_dbgAddBreakpoint(g_env, NULL, BP_ACCESS, 0x80010) == 1);
	CreateBackupBreakpointList();

	round_trip_breakpoints();
	check_breakpoint_pair();

	// A full table still round-trips. A 257th address must not appear to
	// have been added, but editing an existing entry needs no free slot.
	for (int i = 2; i < 256; ++i)
		assert(Java_org_emulator_calculator_DebuggerNative_dbgAddBreakpoint(g_env, NULL, BP_EXEC, 0x20000 + i) == i);
	assert(Java_org_emulator_calculator_DebuggerNative_dbgAddBreakpoint(g_env, NULL, BP_EXEC, 0x30000) == -1);
	jboolean added = Java_org_emulator_calculator_DebuggerNative_dbgToggleCodeBreakpoint(g_env, NULL, 0x30000);
	round_trip_breakpoints();
	bpa = Java_org_emulator_calculator_DebuggerNative_dbgGetBreakpoints(g_env, NULL);
	assert(((HostObj *)bpa)->len == 256 * 3);
	assert(((HostObj *)bpa)->ints[256 * 3 - 1] == 0x200FF);
	free_obj((jobject)bpa);
	assert(added == JNI_FALSE);
	assert(Java_org_emulator_calculator_DebuggerNative_dbgRemoveBreakpoint(g_env, NULL, 1) == JNI_TRUE);
	assert(Java_org_emulator_calculator_DebuggerNative_dbgAddBreakpoint(g_env, NULL, BP_EXEC, 0x20002) == 1);
	assert(Java_org_emulator_calculator_DebuggerNative_dbgToggleCodeBreakpoint(g_env, NULL, 0x30000) == JNI_TRUE);

	Java_org_emulator_calculator_DebuggerNative_dbgClearBreakpoints(g_env, NULL);
	RestoreBackupBreakpointList();
	check_breakpoint_pair();
	Java_org_emulator_calculator_DebuggerNative_dbgClearBreakpoints(g_env, NULL);

	// Memory maps, MMU read/write, read-only module map
	jobjectArray maps = Java_org_emulator_calculator_DebuggerNative_dbgGetMemMaps(g_env, NULL);
	assert(maps != NULL && ((HostObj *)maps)->len >= 2);
	free_obj((jobject)maps);

	assert(Java_org_emulator_calculator_DebuggerNative_dbgSetMemMap(g_env, NULL, 0) == JNI_TRUE);
	jstring payload = jni_NewStringUTF(g_env, "CAFE1234");
	assert(Java_org_emulator_calculator_DebuggerNative_dbgWriteMem(g_env, NULL, 0x80100, payload) == 8);
	free_obj((jobject)payload);
	jstring readback = Java_org_emulator_calculator_DebuggerNative_dbgReadMem(g_env, NULL, 0x80100, 8);
	assert(readback != NULL && strcmp(((HostObj *)readback)->str, "CAFE1234") == 0);
	free_obj((jobject)readback);

	// Non-MMU map is read-only
	assert(Java_org_emulator_calculator_DebuggerNative_dbgSetMemMap(g_env, NULL, 1) == JNI_TRUE);
	jstring roWrite = jni_NewStringUTF(g_env, "AAAA");
	assert(Java_org_emulator_calculator_DebuggerNative_dbgWriteMem(g_env, NULL, 0x00100, roWrite) == -1);
	free_obj((jobject)roWrite);
	assert(Java_org_emulator_calculator_DebuggerNative_dbgSetMemMap(g_env, NULL, 0) == JNI_TRUE);

	printf("PASS breakpoints_and_memory (EMUXX=%d)\n", EMUXX);
}

static void close_and_wait_for_resume(void) {
	// Close signals the parked CPU asynchronously. Wait for its first
	// instruction so reopen or teardown cannot race the SHUTDN wakeup.
	assert(Java_org_emulator_calculator_DebuggerNative_dbgSetReg(g_env, NULL, 0, 0x00510) == JNI_TRUE);
	Java_org_emulator_calculator_DebuggerNative_dbgClose(g_env, NULL);
	assert(host_wait(progress, 2000) == WAIT_OBJECT_0);
	assert(Java_org_emulator_calculator_DebuggerNative_dbgIsActive(g_env, NULL) == JNI_FALSE);
}

static void test_break_and_reopen(void) {
	// One run reaches a tight loop. The other enters the core's SHUTDN wait.
	const int starts[] = { 0x00500, 0x00300 };
	for (size_t i = 0; i < sizeof starts / sizeof starts[0]; ++i) {
		assert(Java_org_emulator_calculator_DebuggerNative_dbgSetReg(g_env, NULL, 0, starts[i]) == JNI_TRUE);
		assert(Java_org_emulator_calculator_DebuggerNative_dbgRun(g_env, NULL) == JNI_TRUE);
		assert(host_wait(progress, 2000) == WAIT_OBJECT_0);
		assert(Java_org_emulator_calculator_DebuggerNative_dbgIsStopped(g_env, NULL) == JNI_FALSE);
		assert(Java_org_emulator_calculator_DebuggerNative_dbgBreak(g_env, NULL) == JNI_TRUE);
		wait_at(starts[i] + 2);
	}

	// Reopen as soon as the worker resumes. A stale wakeup must not release the new session.
	close_and_wait_for_resume();
	assert(Java_org_emulator_calculator_DebuggerNative_dbgOpen(g_env, NULL, JNI_TRUE) == JNI_TRUE);
	wait_for_stop();
	int pc = get_pc();
	assert(Java_org_emulator_calculator_DebuggerNative_dbgOpen(g_env, NULL, JNI_TRUE) == JNI_TRUE);
	assert(get_pc() == pc);
	close_and_wait_for_resume();
	printf("PASS break_and_reopen (EMUXX=%d)\n", EMUXX);
}

int main(void) {
	init_host_jni();
	init_vm();
	test_disasm_and_regs();
	test_step_into_over_out_runto();
	test_breakpoints_and_memory();
	test_break_and_reopen();
	SwitchToState(SM_RETURN);
	assert(WaitForSingleObject(hThread, INFINITE) == WAIT_OBJECT_0);
	CloseHandle(hThread);
	CloseHandle(hEventShutdn);
	CloseHandle(parked);
	CloseHandle(progress);
	if (hEventDebug) CloseHandle(hEventDebug);
	printf("ALL HOST DEBUGGER JNI TESTS PASSED (EMUXX=%d)\n", EMUXX);
	return 0;
}
