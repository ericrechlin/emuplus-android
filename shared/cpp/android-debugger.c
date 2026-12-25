// Android debugger and disassembler bridge, the JNI face of the Windows
// Emu48/42/28/71 debugger (DEBUGGER.C) for org.emulator.calculator.DebuggerNative.
//
// It supplies the engine hooks that core/debugger.h declares (breakpoint table,
// NotifyDebugger, DisableDebugger, breakpoint-list persistence) and exposes the
// core's own machinery through JNI: the Debugger()/hEventDebug stop mechanism in
// engine.c, the disassembler in DISASM.C and the memory mappings in DISMEM.C.
// The disassembler is not reimplemented; every mnemonic comes from the core.
//
// Threads. WorkerThread (engine.c) runs the CPU and only ever takes dbg_lock,
// briefly, inside CheckBreakpoint() and NotifyDebugger(). Every JNI entry runs
// on the app's main thread, like the rest of emu-jni.c. CPU state is read or
// written only while WorkerThread cannot touch it: either it is parked inside
// Debugger() on hEventDebug (dbg_stopped), or dbg_inspect() first parks it in
// SM_INVALID with the core's own SwitchToState() barrier, the one onFileSave()
// and the other JNI entry points already use. dbg_lock is never held across
// SwitchToState(), so WorkerThread can always finish a CheckBreakpoint() call.
//
// This program is free software; you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the
// Free Software Foundation; either version 2 of the License, or (at your
// option) any later version.

#include "core/pch.h"
#include "emu.h"
#include "core/debugger.h"
#include "core/Opcodes.h"
#include "win32-layer.h"

#include <errno.h>
#include <jni.h>
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#if EMUXX == 42
typedef CHIPSET_M DBG_CHIPSET_T;			// Emu42: master Lewis chipset
#else
typedef CHIPSET DBG_CHIPSET_T;
#endif

#ifndef MAXBREAKPOINTS						// a core that has its own (Emu28+'s DEBUGGER.H) keeps it
// Windows DEBUGGER.C writes a breakpoint as {BOOL, UINT, DWORD}; fixed widths
// keep state files made here readable by the Windows programs and vice versa.
typedef struct {
	int32_t  bEnable;
	uint32_t nType;
	uint32_t dwAddr;
} BP_T;

#define MAXBREAKPOINTS 256					// max. number of breakpoints
#endif

// Register block layout. Keep in sync with DebuggerModel.java.
enum {
	DBG_pc, DBG_d0, DBG_d1, DBG_rstkp,
	DBG_rstk, DBG_rstk_last = DBG_rstk + 7,
	DBG_A, DBG_A_last = DBG_A + 15,
	DBG_B, DBG_B_last = DBG_B + 15,
	DBG_C, DBG_C_last = DBG_C + 15,
	DBG_D, DBG_D_last = DBG_D + 15,
	DBG_R0, DBG_R0_last = DBG_R0 + 15,
	DBG_R1, DBG_R1_last = DBG_R1 + 15,
	DBG_R2, DBG_R2_last = DBG_R2 + 15,
	DBG_R3, DBG_R3_last = DBG_R3 + 15,
	DBG_R4, DBG_R4_last = DBG_R4 + 15,
	DBG_ST, DBG_ST_last = DBG_ST + 3,
	DBG_HST, DBG_P, DBG_out, DBG_in,
	DBG_carry, DBG_softint, DBG_shutdn, DBG_inte, DBG_intk, DBG_intd, DBG_mode_dec,
	DBG_cycles_lo, DBG_cycles_hi, DBG_state, DBG_stopped, DBG_stop_reason,
	DBG_changed, DBG_stop_seq, DBG_bank_ff,
	DBG_REGS_COUNT
};

// DBG_changed bits.
#define DBG_CHG_A      (1u << 0)
#define DBG_CHG_B      (1u << 1)
#define DBG_CHG_C      (1u << 2)
#define DBG_CHG_D      (1u << 3)
#define DBG_CHG_R0     (1u << 4)
#define DBG_CHG_R1     (1u << 5)
#define DBG_CHG_R2     (1u << 6)
#define DBG_CHG_R3     (1u << 7)
#define DBG_CHG_R4     (1u << 8)
#define DBG_CHG_PC     (1u << 9)
#define DBG_CHG_D0     (1u << 10)
#define DBG_CHG_D1     (1u << 11)
#define DBG_CHG_P      (1u << 12)
#define DBG_CHG_ST     (1u << 13)
#define DBG_CHG_HST    (1u << 14)
#define DBG_CHG_OUT    (1u << 15)
#define DBG_CHG_IN     (1u << 16)
#define DBG_CHG_CY     (1u << 17)
#define DBG_CHG_MODE   (1u << 18)
#define DBG_CHG_INTE   (1u << 19)
#define DBG_CHG_INTK   (1u << 20)
#define DBG_CHG_RSTK   (1u << 21)
#define DBG_CHG_BANK   (1u << 22)

// DBG_stop_reason bits.
#define DBG_STOP_CODE  1						// enabled code breakpoint at PC
#define DBG_STOP_RPL   2						// RPL breakpoint (NotifyDebugger type)

// Editable registers.
enum { DBGREG_PC, DBGREG_D0, DBGREG_D1, DBGREG_P };

static pthread_mutex_t dbg_lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t  dbg_cond;
static pthread_once_t  dbg_cond_once = PTHREAD_ONCE_INIT;

static BOOL    dbg_active = FALSE;			// a debugger session is open
static BOOL    dbg_stopped;					// CPU parked inside Debugger()
static INT     dbg_stop_type;				// NotifyDebugger() type of the last stop
static UINT    dbg_stop_seq;				// increments on every stop

static DBG_CHIPSET_T dbg_old_chipset;		// chipset at the last run/step command
static DWORD   dwDbgRefCycles = 0;			// last cpu cycle counter reference

static WORD  wBreakpointCount = 0;			// number of breakpoints
static BP_T  sBreakpoint[MAXBREAKPOINTS];	// breakpoint table
static int   nBreakpointFast = 0;			// lock-free copy of the count

static WORD  wBackupBreakpointCount = 0;	// number of backups
static BP_T  sBackupBreakpoint[MAXBREAKPOINTS]; // breakpoint table backup

static void dbg_init_cond(void) {
	pthread_condattr_t attr;
	pthread_condattr_init(&attr);
	pthread_condattr_setclock(&attr, CLOCK_MONOTONIC);
	pthread_cond_init(&dbg_cond, &attr);
	pthread_condattr_destroy(&attr);
}

static void dbg_ensure_cond(void) {
	pthread_once(&dbg_cond_once, dbg_init_cond);
}

// Emulation present, debugger session open, CPU parked in Debugger().
static BOOL dbg_can_inspect_locked(void) {
	return dbg_active && dbg_stopped && nDbgState > DBG_OFF && nState == SM_RUN;
}

static BOOL dbg_emulation_running_locked(void) {
	return pbyRom != NULL && bDocumentAvail && nState == SM_RUN;
}

// ---- engine hooks (core/debugger.h) ----------------------------------------

// handle upper 32 bit of cpu cycle counter (WorkerThread)
VOID UpdateDbgCycleCounter(VOID) {
	DWORD dwCycles = (DWORD)(Chipset.cycles & 0xFFFFFFFFu);
	if (dwCycles < dwDbgRefCycles) ++Chipset.cycles_reserved;
	dwDbgRefCycles = dwCycles;
}

// enabled entry whose address lies in [dwAddr, dwAddr + dwRange) and whose
// type overlaps nType. Caller holds dbg_lock.
static BOOL dbg_breakpoint_hit_locked(DWORD dwAddr, DWORD dwRange, UINT nType) {
	UINT i;
	for (i = 0; i < wBreakpointCount; ++i) {
		if (sBreakpoint[i].bEnable
			&& sBreakpoint[i].dwAddr >= dwAddr && sBreakpoint[i].dwAddr < dwAddr + dwRange
			&& (sBreakpoint[i].nType & nType) != 0)
			return TRUE;
	}
	return FALSE;
}

// called by WorkerThread before every instruction while the debugger is active
BOOL CheckBreakpoint(DWORD dwAddr, DWORD dwRange, UINT nType) {
	if (__atomic_load_n(&nBreakpointFast, __ATOMIC_ACQUIRE) == 0) return FALSE;
	pthread_mutex_lock(&dbg_lock);
	BOOL hit = dbg_breakpoint_hit_locked(dwAddr, dwRange, nType);
	pthread_mutex_unlock(&dbg_lock);
	return hit;
}

// called by WorkerThread just before it parks on hEventDebug (WorkerThread)
VOID NotifyDebugger(INT nType) {
	dbg_ensure_cond();
	pthread_mutex_lock(&dbg_lock);
	dbg_stopped = TRUE;
	dbg_stop_type = nType;
	++dbg_stop_seq;
	pthread_cond_broadcast(&dbg_cond);
	pthread_mutex_unlock(&dbg_lock);
}

// end the debugger session and release a parked CPU (main thread)
VOID DisableDebugger(VOID) {
	dbg_ensure_cond();
	pthread_mutex_lock(&dbg_lock);
	// Kick the worker out of its opcode loop only to leave a session. Without
	// one, SwitchToState(SM_RETURN) calls this before setting nNextState, and an
	// extra kick lets the worker clear its own stop request (lost wakeup).
	BOOL bLeaveSession = dbg_active || nDbgState != DBG_OFF;
	dbg_active = FALSE;
	dbg_stopped = FALSE;
	dbg_stop_type = BN_ASM;
	nDbgState = DBG_OFF;
	dwDbgStopPC = (DWORD)-1;
#if EMUXX != 71
	bDbgRPL = FALSE;
	dwDbgRplPC = (DWORD)-1;
#endif
	bDbgSkipInt = FALSE;
	if (bLeaveSession) bInterrupt = TRUE;
	if (hEventDebug) SetEvent(hEventDebug);
	pthread_cond_broadcast(&dbg_cond);
	pthread_mutex_unlock(&dbg_lock);
}

LRESULT OnToolDebug(VOID) {					// the UI opens its own panel
	return 0;
}

// ---- breakpoint list persistence (core/files.c, main thread) ----------------

static void dbg_breakpoint_count_changed_locked(void) {
	__atomic_store_n(&nBreakpointFast, (int)wBreakpointCount, __ATOMIC_RELEASE);
}

VOID LoadBreakpointList(HANDLE hFile)		// NULL = clear breakpoint list
{
	DWORD lBytesRead = 0;

	pthread_mutex_lock(&dbg_lock);
	wBreakpointCount = 0;
	if (hFile) ReadFile(hFile, &wBreakpointCount, sizeof(wBreakpointCount), &lBytesRead, NULL);

	// breakpoints found
	if (lBytesRead == sizeof(wBreakpointCount) && wBreakpointCount <= MAXBREAKPOINTS)
	{
		WORD wBreakpointSize = 0;
		BYTE aData[MAXBREAKPOINTS * sizeof(BP_T)];

		// read size of one breakpoint
		lBytesRead = 0;
		ReadFile(hFile, &wBreakpointSize, sizeof(wBreakpointSize), &lBytesRead, NULL);
		if (lBytesRead == sizeof(wBreakpointSize) && wBreakpointSize == sizeof(sBreakpoint[0]))
		{
			// read breakpoints
			DWORD dwSize = wBreakpointCount * sizeof(sBreakpoint[0]);
			lBytesRead = 0;
			ReadFile(hFile, aData, dwSize, &lBytesRead, NULL);
			if (lBytesRead == dwSize)
				memcpy(sBreakpoint, aData, dwSize);
			else
				wBreakpointCount = 0;		// short read
		}
		else
		{
			wBreakpointCount = 0;			// changed breakpoint structure
		}
	}
	else
	{
		wBreakpointCount = 0;				// no breakpoints or buffer too small
	}
	dbg_breakpoint_count_changed_locked();
	pthread_mutex_unlock(&dbg_lock);
}

BOOL SaveBreakpointList(HANDLE hFile)		// files.c checks the result
{
	BOOL bOk = TRUE;

	pthread_mutex_lock(&dbg_lock);
	if (wBreakpointCount)					// defined breakpoints
	{
		DWORD lBytesWritten;
		WORD wBreakpointSize = sizeof(sBreakpoint[0]);
		DWORD dwSize = wBreakpointCount * sizeof(sBreakpoint[0]);

		// write number of breakpoints
		bOk = WriteFile(hFile, (LPCVOID)&wBreakpointCount, sizeof(wBreakpointCount), &lBytesWritten, NULL)
			  && lBytesWritten == sizeof(wBreakpointCount);

		// write size of one breakpoint
		bOk = bOk && WriteFile(hFile, (LPCVOID)&wBreakpointSize, sizeof(wBreakpointSize), &lBytesWritten, NULL)
			  && lBytesWritten == sizeof(wBreakpointSize);

		// write breakpoints
		bOk = bOk && WriteFile(hFile, (LPCVOID)sBreakpoint, dwSize, &lBytesWritten, NULL)
			  && lBytesWritten == dwSize;
	}
	pthread_mutex_unlock(&dbg_lock);

	return bOk;
}

// The list of the user's backup is held aside while the slot serves New or Open.
static WORD wHeldBreakpointCount;
static BP_T sHeldBreakpoint[MAXBREAKPOINTS];

VOID HoldBackupBreakpointList(VOID) {
	pthread_mutex_lock(&dbg_lock);
	wHeldBreakpointCount = wBackupBreakpointCount;
	memcpy(sHeldBreakpoint, sBackupBreakpoint, sizeof(sHeldBreakpoint));
	pthread_mutex_unlock(&dbg_lock);
}

VOID ReturnBackupBreakpointList(VOID) {
	pthread_mutex_lock(&dbg_lock);
	wBackupBreakpointCount = wHeldBreakpointCount;
	memcpy(sBackupBreakpoint, sHeldBreakpoint, sizeof(sBackupBreakpoint));
	pthread_mutex_unlock(&dbg_lock);
}

VOID CreateBackupBreakpointList(VOID) {
	pthread_mutex_lock(&dbg_lock);
	wBackupBreakpointCount = wBreakpointCount;
	if (wBreakpointCount > 0)				// list not empty
		memcpy(sBackupBreakpoint, sBreakpoint, wBreakpointCount * sizeof(sBreakpoint[0]));
	pthread_mutex_unlock(&dbg_lock);
}

VOID RestoreBackupBreakpointList(VOID) {
	pthread_mutex_lock(&dbg_lock);
	wBreakpointCount = wBackupBreakpointCount;
	if (wBreakpointCount > 0)				// list not empty
		memcpy(sBreakpoint, sBackupBreakpoint, wBreakpointCount * sizeof(sBreakpoint[0]));
	dbg_breakpoint_count_changed_locked();
	pthread_mutex_unlock(&dbg_lock);
}

// ---- memory mappings (core/dismem.c) ---------------------------------------

#if EMUXX == 48
static const char *const aMapNames[] = { "MMU", "NCE1", "NCE2", "CE1", "CE2", "NCE3" };
#elif EMUXX == 42
static const char *const aMapNames[] = { "MMU", "NCE1-M", "NCE2-M", "NCE3-M", "NCE1-S", "NCE2-S", "NCE3-S" };
#elif EMUXX == 28
static const char *const aMapNames[] = { "MMU", "ROM", "RAMM", "IOM", "RAMS", "IOS" };
#else
static const char *const aMapNames[] = { "MMU", "ROM" };
#endif

#define DBG_NUM_MAPS ((int)(sizeof(aMapNames) / sizeof(aMapNames[0])))

// Caller holds dbg_lock and the CPU is parked.
static BOOL dbg_map_select_locked(int nMap) {
	if (nMap < 0 || nMap >= DBG_NUM_MAPS) return FALSE;
#if EMUXX == 48 || EMUXX == 42
	SetMemRomType(cCurrentRomType);		// set current model
	if (nMap != MEM_MMU && !GetMemAvail((enum MEM_MAPPING)nMap)) return FALSE;
#else
	// Emu28 and Emu71 have no probe; ROM needs an image, the other views are chipset RAM
	if (nMap == MEM_ROM && (pbyRom == NULL || dwRomSize == 0)) return FALSE;
#endif
	if (!SetMemMapType((enum MEM_MAPPING)nMap)) return FALSE;
	if (GetMemDataSize() == 0)			// module present but empty
	{
		SetMemMapType(MEM_MMU);
		return FALSE;
	}
	return TRUE;
}

// ---- running code while WorkerThread is parked ------------------------------

typedef void (*DBG_PARKED_FN)(void *pArg);

// Park WorkerThread in SM_INVALID with the core's SwitchToState() barrier,
// run fn with dbg_lock held, then resume emulation. The Windows dialog reaches
// the same state through SuspendDebugger()/ResumeDebugger(). Caller holds no lock.
static BOOL dbg_run_parked(DBG_PARKED_FN fn, void *pArg) {
	pthread_mutex_lock(&dbg_lock);
	BOOL bRunning = dbg_emulation_running_locked();
	pthread_mutex_unlock(&dbg_lock);
	if (!bRunning) return FALSE;

	UINT nPrevState = SwitchToState(SM_INVALID);
	if (nPrevState != SM_RUN)					// emulation was not running
	{
		SwitchToState(nPrevState);
		return FALSE;
	}

	// SuspendDebugger() signals hEventDebug although nobody waits for it; left
	// latched, that wakeup would release the next real stop at once.
	if (hEventDebug) ResetEvent(hEventDebug);

	pthread_mutex_lock(&dbg_lock);
	dbg_stopped = FALSE;						// CPU is parked in SM_INVALID, not Debugger()
	fn(pArg);
	pthread_mutex_unlock(&dbg_lock);

	SwitchToState(SM_RUN);
	return TRUE;
}

// Read or change CPU-visible state with WorkerThread parked. A stopped CPU is
// inspected in place (it is parked inside Debugger()); a running one is parked
// for the duration of the call. Caller holds no lock.
static BOOL dbg_inspect(DBG_PARKED_FN fn, void *pArg) {
	pthread_mutex_lock(&dbg_lock);
	BOOL bStopped = dbg_can_inspect_locked();
	if (bStopped) fn(pArg);
	BOOL bRunning = dbg_emulation_running_locked();
	pthread_mutex_unlock(&dbg_lock);
	if (bStopped) return TRUE;
	if (!bRunning) return FALSE;
	return dbg_run_parked(fn, pArg);
}

// ---- session and run control -----------------------------------------------
// The Windows debugger's F5/F7/F8/F9/F11 semantics. Run and step commands
// release a stopped CPU; they are refused while it is running.

static void dbg_start_session(void *pArg) {
	BOOL bStartPaused = *(BOOL *)pArg;
	if (!hEventDebug) hEventDebug = CreateEvent(NULL, FALSE, FALSE, NULL);
	ResetEvent(hEventDebug);
	dbg_active = TRUE;
	dbg_stopped = FALSE;
	dbg_stop_type = BN_ASM;
	dwDbgRefCycles = (DWORD)(Chipset.cycles & 0xFFFFFFFFu);
	dwDbgStopPC = (DWORD)-1;				// no step cursor
#if EMUXX != 71
	dwDbgRplPC = (DWORD)-1;				// no RPL stop address
#endif
	bDbgSkipInt = FALSE;
	nDbgState = bStartPaused ? DBG_STEPINTO : DBG_RUN;
	dbg_map_select_locked(MEM_MMU);		// begin in the mapped view
}

typedef struct {
	jint nAddr;
	BOOL bAccepted;
} DBG_RUNTO;

static void dbg_break_cpu(void *pArg) {
	(void)pArg;
	dbg_stopped = FALSE;
	dwDbgStopPC = (DWORD)-1;
	nDbgState = DBG_STEPINTO;				// state "step into": stop before the next instruction
}

static void dbg_set_rpl_break(void *pArg) {
#if EMUXX != 71
	bDbgRPL = *(BOOL *)pArg ? TRUE : FALSE;	// halt on RPL entry
#else
	(void)pArg;							// the HP-71B has no RPL
#endif
}

static jboolean dbg_release_locked(UINT nNewState) {
	if (!dbg_can_inspect_locked()) return JNI_FALSE;
	dbg_old_chipset = Chipset;				// reference for the change highlight
	dwDbgStopPC = (DWORD)-1;
	nDbgState = nNewState;
	dbg_stopped = FALSE;
	SetEvent(hEventDebug);					// run emulation
	return JNI_TRUE;
}

static void dbg_run_to_cursor(void *pArg) {
	DBG_RUNTO *r = (DBG_RUNTO *)pArg;
	if (!dbg_can_inspect_locked()) return;
	dbg_old_chipset = Chipset;				// reference for the change highlight
	dwDbgStopPC = r->nAddr & 0xFFFFFu;		// stop address for goto cursor
	nDbgState = DBG_RUN;					// run until dwDbgStopPC or breakpoint
	dbg_stopped = FALSE;
	SetEvent(hEventDebug);					// run emulation
	r->bAccepted = TRUE;
}

JNIEXPORT jboolean JNICALL Java_org_emulator_calculator_DebuggerNative_dbgOpen(
		JNIEnv *env, jclass cls, jboolean bStartPaused) {
	(void)env;
	(void)cls;
	dbg_ensure_cond();

	pthread_mutex_lock(&dbg_lock);
	BOOL bOpen = dbg_active && nDbgState > DBG_OFF && nState == SM_RUN;
	pthread_mutex_unlock(&dbg_lock);
	if (bOpen) return JNI_TRUE;				// re-attaching to the open session

	BOOL bPaused = bStartPaused ? TRUE : FALSE;
	return dbg_run_parked(dbg_start_session, &bPaused) ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT void JNICALL Java_org_emulator_calculator_DebuggerNative_dbgClose(
		JNIEnv *env, jclass cls) {
	(void)env;
	(void)cls;
	DisableDebugger();
}

JNIEXPORT jboolean JNICALL Java_org_emulator_calculator_DebuggerNative_dbgIsActive(
		JNIEnv *env, jclass cls) {
	(void)env;
	(void)cls;
	pthread_mutex_lock(&dbg_lock);
	BOOL bOpen = dbg_active && nDbgState > DBG_OFF && nState == SM_RUN;
	pthread_mutex_unlock(&dbg_lock);
	return bOpen ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL Java_org_emulator_calculator_DebuggerNative_dbgIsStopped(
		JNIEnv *env, jclass cls) {
	(void)env;
	(void)cls;
	pthread_mutex_lock(&dbg_lock);
	BOOL bStopped = dbg_can_inspect_locked();
	pthread_mutex_unlock(&dbg_lock);
	return bStopped ? JNI_TRUE : JNI_FALSE;
}

// Wait, at most timeoutMs, for the next stop. Returns TRUE when stopped.
JNIEXPORT jboolean JNICALL Java_org_emulator_calculator_DebuggerNative_dbgWaitForStop(
		JNIEnv *env, jclass cls, jint timeoutMs) {
	(void)env;
	(void)cls;
	dbg_ensure_cond();
	if (timeoutMs < 0) timeoutMs = 0;

	struct timespec ts;
	clock_gettime(CLOCK_MONOTONIC, &ts);
	ts.tv_sec += timeoutMs / 1000;
	ts.tv_nsec += (long)(timeoutMs % 1000) * 1000000L;
	if (ts.tv_nsec >= 1000000000L) {
		++ts.tv_sec;
		ts.tv_nsec -= 1000000000L;
	}

	BOOL bStopped;
	pthread_mutex_lock(&dbg_lock);
	while (!(bStopped = dbg_can_inspect_locked()) && dbg_active && nDbgState > DBG_OFF
	       && nState == SM_RUN && timeoutMs > 0) {
		if (pthread_cond_timedwait(&dbg_cond, &dbg_lock, &ts) == ETIMEDOUT) break;
	}
	bStopped = dbg_can_inspect_locked();
	pthread_mutex_unlock(&dbg_lock);
	return bStopped ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL Java_org_emulator_calculator_DebuggerNative_dbgRun(JNIEnv *env, jclass cls) {
	(void)env;
	(void)cls;
	pthread_mutex_lock(&dbg_lock);
	jboolean ok = dbg_release_locked(DBG_RUN);
	pthread_mutex_unlock(&dbg_lock);
	return ok;
}

JNIEXPORT jboolean JNICALL Java_org_emulator_calculator_DebuggerNative_dbgStepInto(JNIEnv *env, jclass cls) {
	(void)env;
	(void)cls;
	pthread_mutex_lock(&dbg_lock);
	jboolean ok = dbg_release_locked(DBG_STEPINTO);
	pthread_mutex_unlock(&dbg_lock);
	return ok;
}

static void dbg_step_over(void *pArg) {
	BYTE byOpcode[2];
	jboolean *pOk = (jboolean *)pArg;
	*pOk = JNI_FALSE;
	if (!dbg_can_inspect_locked()) return;
	Npeek(byOpcode, Chipset.pc, 2);		// the opcode at PC
	dwDbgRstkp = Chipset.rstkp;			// save stack level
	// GOSUB 7aaa, GOSUBL 8Eaaaa, GOSBVL 8Faaaaa
	*pOk = dbg_release_locked((byOpcode[0] == 0x7
		|| (byOpcode[0] == 0x8 && (byOpcode[1] == 0xE || byOpcode[1] == 0xF)))
		? DBG_STEPOVER : DBG_STEPINTO);
}

static void dbg_step_out(void *pArg) {
	jboolean *pOk = (jboolean *)pArg;
	*pOk = JNI_FALSE;
	if (!dbg_can_inspect_locked()) return;
	dwDbgRstkp = (Chipset.rstkp - 1) & 7;	// save stack data
	dwDbgRstk = Chipset.rstk[dwDbgRstkp];
	*pOk = dbg_release_locked(DBG_STEPOUT);
}

JNIEXPORT jboolean JNICALL Java_org_emulator_calculator_DebuggerNative_dbgStepOver(JNIEnv *env, jclass cls) {
	(void)env;
	(void)cls;
	jboolean ok = JNI_FALSE;
	pthread_mutex_lock(&dbg_lock);
	dbg_step_over(&ok);
	pthread_mutex_unlock(&dbg_lock);
	return ok;
}

JNIEXPORT jboolean JNICALL Java_org_emulator_calculator_DebuggerNative_dbgStepOut(JNIEnv *env, jclass cls) {
	(void)env;
	(void)cls;
	jboolean ok = JNI_FALSE;
	pthread_mutex_lock(&dbg_lock);
	dbg_step_out(&ok);
	pthread_mutex_unlock(&dbg_lock);
	return ok;
}

JNIEXPORT jboolean JNICALL Java_org_emulator_calculator_DebuggerNative_dbgRunTo(
		JNIEnv *env, jclass cls, jint nAddr) {
	(void)env;
	(void)cls;
	if (nAddr < 0 || nAddr > 0xFFFFF) return JNI_FALSE;
	DBG_RUNTO runTo;
	runTo.nAddr = nAddr;
	runTo.bAccepted = FALSE;
	pthread_mutex_lock(&dbg_lock);
	dbg_run_to_cursor(&runTo);
	pthread_mutex_unlock(&dbg_lock);
	return runTo.bAccepted;
}

// F11: stop before the next instruction, waking a shut-down CPU for the session.
JNIEXPORT jboolean JNICALL Java_org_emulator_calculator_DebuggerNative_dbgBreak(JNIEnv *env, jclass cls) {
	(void)env;
	(void)cls;
	pthread_mutex_lock(&dbg_lock);
	BOOL bStopped = dbg_can_inspect_locked();
	BOOL bOpen = dbg_active && nDbgState > DBG_OFF && nState == SM_RUN;
	pthread_mutex_unlock(&dbg_lock);
	if (bStopped) return JNI_TRUE;
	if (!bOpen) return JNI_FALSE;
	return dbg_run_parked(dbg_break_cpu, NULL) ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL Java_org_emulator_calculator_DebuggerNative_dbgSupportsRpl(JNIEnv *env, jclass cls) {
	(void)env;
	(void)cls;
#if EMUXX != 71
	return JNI_TRUE;
#else
	return JNI_FALSE;
#endif
}

JNIEXPORT jboolean JNICALL Java_org_emulator_calculator_DebuggerNative_dbgGetRplBreak(JNIEnv *env, jclass cls) {
	(void)env;
	(void)cls;
#if EMUXX != 71
	pthread_mutex_lock(&dbg_lock);
	BOOL bOn = bDbgRPL;
	pthread_mutex_unlock(&dbg_lock);
	return bOn ? JNI_TRUE : JNI_FALSE;
#else
	return JNI_FALSE;
#endif
}

JNIEXPORT void JNICALL Java_org_emulator_calculator_DebuggerNative_dbgSetRplBreak(
		JNIEnv *env, jclass cls, jboolean bEnabled) {
	(void)env;
	(void)cls;
	BOOL bOn = bEnabled ? TRUE : FALSE;
	pthread_mutex_lock(&dbg_lock);
	BOOL bStopped = dbg_can_inspect_locked();
	if (bStopped) dbg_set_rpl_break(&bOn);
	pthread_mutex_unlock(&dbg_lock);
	if (!bStopped) dbg_run_parked(dbg_set_rpl_break, &bOn);
}

// ---- registers -------------------------------------------------------------

// fields changed since the last run/step command, for the debugger's highlighting
static UINT dbg_changed_mask_locked(void) {
	UINT uMask = 0;
	#define NIBS_CHANGED(reg) (memcmp(Chipset.reg, dbg_old_chipset.reg, sizeof(Chipset.reg)) != 0)
	if (NIBS_CHANGED(A))  uMask |= DBG_CHG_A;
	if (NIBS_CHANGED(B))  uMask |= DBG_CHG_B;
	if (NIBS_CHANGED(C))  uMask |= DBG_CHG_C;
	if (NIBS_CHANGED(D))  uMask |= DBG_CHG_D;
	if (NIBS_CHANGED(R0)) uMask |= DBG_CHG_R0;
	if (NIBS_CHANGED(R1)) uMask |= DBG_CHG_R1;
	if (NIBS_CHANGED(R2)) uMask |= DBG_CHG_R2;
	if (NIBS_CHANGED(R3)) uMask |= DBG_CHG_R3;
	if (NIBS_CHANGED(R4)) uMask |= DBG_CHG_R4;
	#undef NIBS_CHANGED
	if (Chipset.pc       != dbg_old_chipset.pc)       uMask |= DBG_CHG_PC;
	if (Chipset.d0       != dbg_old_chipset.d0)       uMask |= DBG_CHG_D0;
	if (Chipset.d1       != dbg_old_chipset.d1)       uMask |= DBG_CHG_D1;
	if (Chipset.P        != dbg_old_chipset.P)        uMask |= DBG_CHG_P;
	if (memcmp(Chipset.ST, dbg_old_chipset.ST, sizeof(Chipset.ST)) != 0) uMask |= DBG_CHG_ST;
	if (Chipset.HST      != dbg_old_chipset.HST)      uMask |= DBG_CHG_HST;
	if (Chipset.out      != dbg_old_chipset.out)      uMask |= DBG_CHG_OUT;
	if (Chipset.in       != dbg_old_chipset.in)       uMask |= DBG_CHG_IN;
	if (Chipset.carry    != dbg_old_chipset.carry)    uMask |= DBG_CHG_CY;
	if (Chipset.mode_dec != dbg_old_chipset.mode_dec) uMask |= DBG_CHG_MODE;
	if (Chipset.inte     != dbg_old_chipset.inte)     uMask |= DBG_CHG_INTE;
	if (Chipset.intk     != dbg_old_chipset.intk)     uMask |= DBG_CHG_INTK;
	if (Chipset.rstkp    != dbg_old_chipset.rstkp
		|| memcmp(Chipset.rstk, dbg_old_chipset.rstk, sizeof(Chipset.rstk)) != 0)
		uMask |= DBG_CHG_RSTK;
#if EMUXX == 48
	if ((Chipset.Bank_FF & 0x7F) != (dbg_old_chipset.Bank_FF & 0x7F)) uMask |= DBG_CHG_BANK;
#endif
	return uMask;
}

typedef struct {
	jint aRegs[DBG_REGS_COUNT];
} DBG_REGS;

static void dbg_collect_regs(void *pArg) {
	jint *r = ((DBG_REGS *)pArg)->aRegs;
	int i;

	memset(r, 0, sizeof(((DBG_REGS *)pArg)->aRegs));
	r[DBG_pc]   = (jint)(Chipset.pc   & 0xFFFFFu);
	r[DBG_d0]   = (jint)(Chipset.d0   & 0xFFFFFu);
	r[DBG_d1]   = (jint)(Chipset.d1   & 0xFFFFFu);
	r[DBG_rstkp] = (jint)(Chipset.rstkp & 7u);
	for (i = 0; i < 8; ++i) r[DBG_rstk + i] = (jint)(Chipset.rstk[i] & 0xFFFFFu);
	for (i = 0; i < 16; ++i) {
		r[DBG_A  + i] = Chipset.A[i]  & 0xF;
		r[DBG_B  + i] = Chipset.B[i]  & 0xF;
		r[DBG_C  + i] = Chipset.C[i]  & 0xF;
		r[DBG_D  + i] = Chipset.D[i]  & 0xF;
		r[DBG_R0 + i] = Chipset.R0[i] & 0xF;
		r[DBG_R1 + i] = Chipset.R1[i] & 0xF;
		r[DBG_R2 + i] = Chipset.R2[i] & 0xF;
		r[DBG_R3 + i] = Chipset.R3[i] & 0xF;
		r[DBG_R4 + i] = Chipset.R4[i] & 0xF;
	}
	for (i = 0; i < 4; ++i) r[DBG_ST + i] = Chipset.ST[i] & 0xF;
	r[DBG_HST]      = Chipset.HST & 0xF;
	r[DBG_P]        = Chipset.P & 0xF;
	r[DBG_out]      = (jint)(Chipset.out & 0xFFFu);
	r[DBG_in]       = (jint)(Chipset.in & 0xFFFFu);
	r[DBG_carry]    = Chipset.carry ? 1 : 0;
	r[DBG_softint]  = Chipset.SoftInt ? 1 : 0;
	r[DBG_shutdn]   = Chipset.Shutdn ? 1 : 0;
	r[DBG_inte]     = Chipset.inte ? 1 : 0;
	r[DBG_intk]     = Chipset.intk ? 1 : 0;
	r[DBG_intd]     = Chipset.intd ? 1 : 0;
	r[DBG_mode_dec] = Chipset.mode_dec ? 1 : 0;
	r[DBG_cycles_lo] = (jint)(DWORD)(Chipset.cycles & 0xFFFFFFFFu);
	r[DBG_cycles_hi] = (jint)Chipset.cycles_reserved;
	r[DBG_state]    = (jint)nDbgState;
	r[DBG_stopped]  = dbg_stopped ? 1 : 0;
	r[DBG_stop_reason] = (dbg_stop_type != BN_ASM ? DBG_STOP_RPL : 0)
		| (dbg_breakpoint_hit_locked(Chipset.pc, 1, BP_EXEC) ? DBG_STOP_CODE : 0);
	r[DBG_changed]  = (jint)dbg_changed_mask_locked();
	r[DBG_stop_seq] = (jint)(dbg_stop_seq & 0x7FFFFFFFu);
#if EMUXX == 48
	// not 38/48S // CdB for HP: add Apples type
	r[DBG_bank_ff] = (cCurrentRomType != 'A' && cCurrentRomType != 'S' && cCurrentRomType != '6')
		? (jint)(Chipset.Bank_FF & 0x7F) : -1;
#else
	r[DBG_bank_ff] = -1;
#endif
}

JNIEXPORT jintArray JNICALL Java_org_emulator_calculator_DebuggerNative_dbgGetRegs(JNIEnv *env, jclass cls) {
	(void)cls;
	DBG_REGS regs;
	if (!dbg_inspect(dbg_collect_regs, &regs)) return NULL;

	jintArray out = (*env)->NewIntArray(env, DBG_REGS_COUNT);
	if (out != NULL) (*env)->SetIntArrayRegion(env, out, 0, DBG_REGS_COUNT, regs.aRegs);
	return out;
}

typedef struct {
	jint nRegId;
	jint nValue;
	jboolean bOk;
} DBG_SETREG;

// the Windows debugger's editable register fields
static void dbg_set_reg(void *pArg) {
	DBG_SETREG *p = (DBG_SETREG *)pArg;
	p->bOk = JNI_FALSE;
	if (!dbg_can_inspect_locked()) return;
	switch (p->nRegId) {
	case DBGREG_PC:  Chipset.pc = ((DWORD)p->nValue) & 0xFFFFFu; break;
	case DBGREG_D0:  Chipset.d0 = ((DWORD)p->nValue) & 0xFFFFFu; break;
	case DBGREG_D1:  Chipset.d1 = ((DWORD)p->nValue) & 0xFFFFFu; break;
	case DBGREG_P:   Chipset.P = (BYTE)((UINT)p->nValue & 0xFu); PCHANGED; break;
	default: return;
	}
	p->bOk = JNI_TRUE;
}

JNIEXPORT jboolean JNICALL Java_org_emulator_calculator_DebuggerNative_dbgSetReg(
		JNIEnv *env, jclass cls, jint nRegId, jint nValue) {
	(void)env;
	(void)cls;
	if (nValue < 0 || nValue > 0xFFFFF) return JNI_FALSE;
	DBG_SETREG setReg;
	setReg.nRegId = nRegId;
	setReg.nValue = nValue;
	setReg.bOk = JNI_FALSE;
	pthread_mutex_lock(&dbg_lock);
	dbg_set_reg(&setReg);
	pthread_mutex_unlock(&dbg_lock);
	return setReg.bOk;
}

// ---- disassembly (core/DISASM.C) -------------------------------------------

#define DBG_LINE_BYTES 128

typedef struct {
	jint     nStart;
	jint     nCount;
	jboolean bClass;
	char     aLines[200][DBG_LINE_BYTES];
	int      nProduced;
} DBG_DISASM;

// The Windows code window: PCO prologues are shown as data, never at PC
#if EMUXX == 42
#define DBG_SHOW_PCO() (nCurrentHardware == HDW_LEWIS)	// Clamshell series
#elif EMUXX == 71
#define DBG_SHOW_PCO() 0									// no RPL objects
#else
#define DBG_SHOW_PCO() 1
#endif

static void dbg_disassemble(void *pArg) {
	DBG_DISASM *p = (DBG_DISASM *)pArg;
	enum MEM_MAPPING eMapMode = GetMemMapType();
	BOOL bMode = disassembler_mode;
	DWORD dwAddr = ((DWORD)p->nStart) & 0xFFFFFu;
	int i;

	p->nProduced = 0;
	SetMemMapType(MEM_MMU);				// disassemble in mapped mode
	disassembler_mode = p->bClass ? CLASS_MNEMONICS : HP_MNEMONICS;

	for (i = 0; i < p->nCount; ++i) {
		TCHAR szMnemonic[96];
		DWORD dwLineAddr = dwAddr;
		DWORD dwNxtAddr = (dwAddr + 5) & 0xFFFFFu;

		// address content is a PCO (Primitive Code Object)
		if (DBG_SHOW_PCO() && dwAddr != Chipset.pc && Read5(dwAddr) == dwNxtAddr) {
			if (disassembler_mode == HP_MNEMONICS) {
				strcpy(szMnemonic, "CON(5)  (*)+5");
			} else {
				sprintf(szMnemonic, "dcr.5   $%05x", (unsigned)dwNxtAddr);
			}
			dwAddr = dwNxtAddr;
		} else {
			dwAddr = disassemble(dwAddr, szMnemonic) & 0xFFFFFu;
		}
		snprintf(p->aLines[i], DBG_LINE_BYTES, "%05lX\t%s", (unsigned long)dwLineAddr, szMnemonic);
		++p->nProduced;
	}

	disassembler_mode = bMode;
	dbg_map_select_locked((int)eMapMode);	// switch back to old map mode
}

// nCount NUL-terminated strings, each stride bytes apart
static jobjectArray dbg_string_array(JNIEnv *env, const char *aText, int nStride, int nCount) {
	jclass strCls = (*env)->FindClass(env, "java/lang/String");
	if (strCls == NULL) return NULL;
	jobjectArray arr = (*env)->NewObjectArray(env, nCount, strCls, NULL);
	if (arr != NULL) {
		int i;
		for (i = 0; i < nCount; ++i) {
			jstring str = (*env)->NewStringUTF(env, aText + (size_t)i * (size_t)nStride);
			if (str == NULL) break;
			(*env)->SetObjectArrayElement(env, arr, i, str);
			(*env)->DeleteLocalRef(env, str);
		}
	}
	(*env)->DeleteLocalRef(env, strCls);
	return arr;
}

JNIEXPORT jobjectArray JNICALL Java_org_emulator_calculator_DebuggerNative_dbgDisassemble(
		JNIEnv *env, jclass cls, jint nStart, jint nCount, jboolean bClass) {
	(void)cls;
	if (nCount < 1) nCount = 1;
	if (nCount > 200) nCount = 200;

	DBG_DISASM *p = (DBG_DISASM *)calloc(1, sizeof(DBG_DISASM));
	if (p == NULL) return NULL;
	p->nStart = nStart & 0xFFFFF;
	p->nCount = nCount;
	p->bClass = bClass;

	if (!dbg_inspect(dbg_disassemble, p) || p->nProduced == 0) {
		free(p);
		return NULL;
	}
	jobjectArray arr = dbg_string_array(env, p->aLines[0], DBG_LINE_BYTES, p->nProduced);
	free(p);
	return arr;
}

// ---- breakpoints -----------------------------------------------------------
// The Windows breakpoint table: an entry is {enabled, type, address}. The
// table is only consulted while a session is open (engine.c: nDbgState > DBG_OFF).

typedef struct {
	jint aEntries[MAXBREAKPOINTS * 3];		// enabled, type, address
	jint nCount;
} DBG_BPLIST;

static void dbg_collect_breakpoints(void *pArg) {
	DBG_BPLIST *p = (DBG_BPLIST *)pArg;
	UINT i;
	p->nCount = (jint)wBreakpointCount;
	for (i = 0; i < wBreakpointCount; ++i) {
		p->aEntries[i * 3 + 0] = sBreakpoint[i].bEnable ? 1 : 0;
		p->aEntries[i * 3 + 1] = (jint)sBreakpoint[i].nType;
		p->aEntries[i * 3 + 2] = (jint)(sBreakpoint[i].dwAddr & 0xFFFFFu);
	}
}

JNIEXPORT jintArray JNICALL Java_org_emulator_calculator_DebuggerNative_dbgGetBreakpoints(JNIEnv *env, jclass cls) {
	(void)cls;
	DBG_BPLIST list;
	pthread_mutex_lock(&dbg_lock);
	dbg_collect_breakpoints(&list);
	pthread_mutex_unlock(&dbg_lock);

	jintArray out = (*env)->NewIntArray(env, list.nCount * 3);
	if (out != NULL && list.nCount > 0) {
		(*env)->SetIntArrayRegion(env, out, 0, list.nCount * 3, list.aEntries);
	}
	return out;
}

// The table can hold MAXBREAKPOINTS records, including on disk. Only
// inserting a new entry requires a free slot. All edits hold dbg_lock.
static jint dbg_find_breakpoint_locked(UINT type, DWORD address) {
	for (UINT i = 0; i < wBreakpointCount; ++i)
		if (sBreakpoint[i].nType == type && sBreakpoint[i].dwAddr == address) return (jint)i;
	return -1;
}

static jint dbg_append_breakpoint_locked(UINT type, DWORD address) {
	if (wBreakpointCount >= MAXBREAKPOINTS) return -1;
	jint index = wBreakpointCount++;
	sBreakpoint[index] = (BP_T){ TRUE, type, address };
	dbg_breakpoint_count_changed_locked();
	return index;
}

static BOOL dbg_remove_breakpoint_locked(jint index) {
	if (index < 0 || (UINT)index >= wBreakpointCount) return FALSE;
	--wBreakpointCount;
	memmove(&sBreakpoint[index], &sBreakpoint[index + 1],
	        (wBreakpointCount - index) * sizeof(sBreakpoint[0]));
	dbg_breakpoint_count_changed_locked();
	return TRUE;
}

JNIEXPORT jint JNICALL Java_org_emulator_calculator_DebuggerNative_dbgAddBreakpoint(
		JNIEnv *env, jclass cls, jint nType, jint nAddr) {
	(void)env;
	(void)cls;
#if EMUXX != 71
	UINT nValid = BP_EXEC | BP_READ | BP_WRITE | BP_RPL;
#else
	UINT nValid = BP_EXEC | BP_READ | BP_WRITE;
#endif
	if (nAddr < 0 || nAddr > 0xFFFFF) return -1;
	UINT type = ((UINT)nType) & nValid;
	if (type == 0) return -1;
	pthread_mutex_lock(&dbg_lock);
	jint index = dbg_find_breakpoint_locked(type, nAddr);
	if (index < 0)
		index = dbg_append_breakpoint_locked(type, nAddr);
	else
		sBreakpoint[index].bEnable = TRUE;
	pthread_mutex_unlock(&dbg_lock);
	return index;
}

// Windows ToggleBreakpoint: a disabled code breakpoint is re-enabled, an
// enabled one is removed, and an address without one gets a code breakpoint.
JNIEXPORT jboolean JNICALL Java_org_emulator_calculator_DebuggerNative_dbgToggleCodeBreakpoint(
		JNIEnv *env, jclass cls, jint nAddr) {
	(void)env;
	(void)cls;
	if (nAddr < 0 || nAddr > 0xFFFFF) return JNI_FALSE;
	pthread_mutex_lock(&dbg_lock);
	jint index = dbg_find_breakpoint_locked(BP_EXEC, nAddr);
	if (index < 0) {
		index = dbg_append_breakpoint_locked(BP_EXEC, nAddr);
	} else if (!sBreakpoint[index].bEnable) {
		sBreakpoint[index].bEnable = TRUE;
	} else {
		dbg_remove_breakpoint_locked(index);
		index = -1;
	}
	pthread_mutex_unlock(&dbg_lock);
	return index >= 0 ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL Java_org_emulator_calculator_DebuggerNative_dbgSetBreakpointEnabled(
		JNIEnv *env, jclass cls, jint nIndex, jboolean bEnabled) {
	(void)env;
	(void)cls;
	pthread_mutex_lock(&dbg_lock);
	BOOL bOk = nIndex >= 0 && (UINT)nIndex < wBreakpointCount;
	if (bOk) sBreakpoint[nIndex].bEnable = bEnabled ? TRUE : FALSE;
	pthread_mutex_unlock(&dbg_lock);
	return bOk ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL Java_org_emulator_calculator_DebuggerNative_dbgRemoveBreakpoint(
		JNIEnv *env, jclass cls, jint nIndex) {
	(void)env;
	(void)cls;
	pthread_mutex_lock(&dbg_lock);
	BOOL bOk = dbg_remove_breakpoint_locked(nIndex);
	pthread_mutex_unlock(&dbg_lock);
	return bOk ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT void JNICALL Java_org_emulator_calculator_DebuggerNative_dbgClearBreakpoints(JNIEnv *env, jclass cls) {
	(void)env;
	(void)cls;
	pthread_mutex_lock(&dbg_lock);
	wBreakpointCount = 0;
	dbg_breakpoint_count_changed_locked();
	pthread_mutex_unlock(&dbg_lock);
}

// ---- memory (core/DISMEM.C) ------------------------------------------------

#define DBG_MAX_READ 1024

typedef struct {
	char aEntries[DBG_NUM_MAPS][64];
	int  nCount;
} DBG_MAPS;

static void dbg_collect_maps(void *pArg) {
	DBG_MAPS *p = (DBG_MAPS *)pArg;
	enum MEM_MAPPING eMapMode = GetMemMapType();
	int i;
	p->nCount = 0;
	for (i = 0; i < DBG_NUM_MAPS; ++i) {
		char *szEntry = p->aEntries[p->nCount++];
		if (dbg_map_select_locked(i)) {
			snprintf(szEntry, 64, "%d:%s:%lu:1", i, aMapNames[i], (unsigned long)GetMemDataSize());
		} else {
			snprintf(szEntry, 64, "%d:%s:0:0", i, aMapNames[i]);
		}
	}
	dbg_map_select_locked((int)eMapMode);	// switch back to old map mode
}

JNIEXPORT jobjectArray JNICALL Java_org_emulator_calculator_DebuggerNative_dbgGetMemMaps(JNIEnv *env, jclass cls) {
	(void)cls;
	DBG_MAPS maps;
	memset(&maps, 0, sizeof(maps));
	if (!dbg_inspect(dbg_collect_maps, &maps) || maps.nCount == 0) return NULL;
	return dbg_string_array(env, maps.aEntries[0], sizeof(maps.aEntries[0]), maps.nCount);
}

JNIEXPORT jint JNICALL Java_org_emulator_calculator_DebuggerNative_dbgGetMemMap(JNIEnv *env, jclass cls) {
	(void)env;
	(void)cls;
	pthread_mutex_lock(&dbg_lock);
	jint nMap = (jint)GetMemMapType();
	pthread_mutex_unlock(&dbg_lock);
	return nMap;
}

typedef struct {
	jint     nMap;
	jboolean bOk;
} DBG_MAPSEL;

static void dbg_select_map(void *pArg) {
	DBG_MAPSEL *p = (DBG_MAPSEL *)pArg;
	p->bOk = dbg_map_select_locked((int)p->nMap) ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL Java_org_emulator_calculator_DebuggerNative_dbgSetMemMap(
		JNIEnv *env, jclass cls, jint nMap) {
	(void)env;
	(void)cls;
	DBG_MAPSEL sel;
	sel.nMap = nMap;
	sel.bOk = JNI_FALSE;
	if (!dbg_inspect(dbg_select_map, &sel)) return JNI_FALSE;
	return sel.bOk;
}

typedef struct {
	jint nAddr;
	jint nNibbles;
	char szHex[DBG_MAX_READ + 1];
} DBG_MEMREAD;

// n nibbles at addr through the current mapping, wrapping inside it
static void dbg_read_mem(void *pArg) {
	DBG_MEMREAD *p = (DBG_MEMREAD *)pArg;
	DWORD dwMask = GetMemDataMask();
	int i;
	for (i = 0; i < p->nNibbles; ++i) {
		BYTE byNibble;
		GetMemPeek(&byNibble, ((((DWORD)p->nAddr) & dwMask) + (DWORD)i) & dwMask, 1);
		p->szHex[i] = "0123456789ABCDEF"[byNibble & 0xF];
	}
	p->szHex[i] = '\0';
}

JNIEXPORT jstring JNICALL Java_org_emulator_calculator_DebuggerNative_dbgReadMem(
		JNIEnv *env, jclass cls, jint nAddr, jint nNibbles) {
	(void)cls;
	if (nNibbles < 1) nNibbles = 1;
	if (nNibbles > DBG_MAX_READ) nNibbles = DBG_MAX_READ;
	DBG_MEMREAD *p = (DBG_MEMREAD *)calloc(1, sizeof(DBG_MEMREAD));
	if (p == NULL) return NULL;
	p->nAddr = nAddr;
	p->nNibbles = nNibbles;
	if (!dbg_inspect(dbg_read_mem, p)) {
		free(p);
		return NULL;
	}
	jstring str = (*env)->NewStringUTF(env, p->szHex);
	free(p);
	return str;
}

typedef struct {
	jint nAddr;
	BYTE aNibble[DBG_MAX_READ];
	int  nCount;
	jint nWritten;
} DBG_MEMWRITE;

// write hex nibbles through the MMU, as the CPU would; module views are read-only
static void dbg_write_mem(void *pArg) {
	DBG_MEMWRITE *p = (DBG_MEMWRITE *)pArg;
	p->nWritten = -1;						// write refused (not in the MMU view)
	if (GetMemMapType() != MEM_MMU) return;
	Nwrite(p->aNibble, ((DWORD)p->nAddr) & 0xFFFFFu, (UINT)p->nCount);
	p->nWritten = p->nCount;
}

JNIEXPORT jint JNICALL Java_org_emulator_calculator_DebuggerNative_dbgWriteMem(
		JNIEnv *env, jclass cls, jint nAddr, jstring hexNibbles) {
	(void)cls;
	if (hexNibbles == NULL || nAddr < 0 || nAddr > 0xFFFFF) return -1;
	const char *szHex = (*env)->GetStringUTFChars(env, hexNibbles, NULL);
	if (szHex == NULL) return -1;

	DBG_MEMWRITE *p = (DBG_MEMWRITE *)calloc(1, sizeof(DBG_MEMWRITE));
	int nResult = -1;
	if (p != NULL) {
		int i;
		for (i = 0; szHex[i] != '\0' && i < DBG_MAX_READ; ++i) {
			char c = szHex[i];
			if (c >= '0' && c <= '9')      p->aNibble[i] = (BYTE)(c - '0');
			else if (c >= 'A' && c <= 'F') p->aNibble[i] = (BYTE)(c - 'A' + 10);
			else if (c >= 'a' && c <= 'f') p->aNibble[i] = (BYTE)(c - 'a' + 10);
			else break;						// not a hex digit
		}
		if (szHex[i] == '\0' && i > 0) {
			p->nAddr = nAddr;
			p->nCount = i;
			if (dbg_inspect(dbg_write_mem, p)) nResult = p->nWritten;
		}
		free(p);
	}
	(*env)->ReleaseStringUTFChars(env, hexNibbles, szHex);
	return nResult;
}


