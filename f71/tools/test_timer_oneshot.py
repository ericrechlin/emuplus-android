#!/usr/bin/env python3
"""ASAN the actual shim timer code, forcing a one-shot free before return."""
import pathlib
import re
import subprocess
import tempfile

root = pathlib.Path(__file__).resolve().parents[1]
s = (root.parent / 'shared/cpp/win32-layer.c').read_text(errors='replace')
body = s[s.index('struct timerEvent {'):s.index('MMRESULT timeGetDevCaps(')]
clock = s[s.index('DWORD timeGetTime(void) {'):s.index('BOOL GetSystemPowerStatus(')]
# Only scheduling is instrumented: creator unlock waits for the worker's
# actual exit counter, after the production callback/free path has run.
# Counters exist only in this extracted harness; scheduling and timer bodies
# are the actual Android implementation.
body = body.replace('pthread_detach(timerThreadId);',
    'assert(pthread_detach(timerThreadId)==0); __atomic_add_fetch(&metrics[0],1,__ATOMIC_RELEASE); __atomic_add_fetch(&metrics[2],1,__ATOMIC_RELEASE);')
body = body.replace('timerThreadId = 0;\n\tpthread_mutex_unlock',
    'timerThreadId = 0; __atomic_add_fetch(&metrics[1],1,__ATOMIC_RELEASE);\n\tpthread_mutex_unlock')
body = body.replace('pthread_mutex_unlock(', 'test_unlock(')
header = r'''
#include <assert.h>
#include <errno.h>
#include <pthread.h>
#include <sched.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>
#include <unistd.h>
typedef unsigned UINT, MMRESULT, DWORD;
typedef uintptr_t DWORD_PTR;
typedef uint64_t ULONGLONG;
typedef int BOOL;
typedef void (*LPTIMECALLBACK)(UINT,UINT,DWORD,DWORD,DWORD);
#define TRUE 1
#define FALSE 0
#define TIME_ONESHOT 0
#define TIME_PERIODIC 1
#define TIMER_LOGD(...) ((void)0)
static ULONGLONG GetTickCount64(void) {
 struct timespec t; clock_gettime(CLOCK_MONOTONIC,&t);
 return (uint64_t)t.tv_sec*1000+t.tv_nsec/1000000;
}
static void Sleep(unsigned ms) {usleep(ms*1000);}
static void jniDetachCurrentThread(void) {}
static unsigned metrics[4];
static unsigned emuTimerMetric(unsigned i) { return __atomic_load_n(&metrics[i],__ATOMIC_ACQUIRE); }
static pthread_t creator;
static unsigned target, callback_id;
static int test_unlock(pthread_mutex_t *mutex);
'''
tail = r'''
static int test_unlock(pthread_mutex_t *mutex) {
 int result = pthread_mutex_unlock(mutex);
 if (pthread_equal(pthread_self(),creator)) {
   while (emuTimerMetric(1) < target) sched_yield();
 }
 return result;
}
static void callback(UINT id,UINT msg,DWORD user,DWORD a,DWORD b) {
 (void)msg;(void)user;(void)a;(void)b;
 __atomic_store_n(&callback_id,id,__ATOMIC_RELEASE);
}
int main(void) {
 alarm(30); creator=pthread_self(); initTimer();
 DWORD before=timeGetTime(); usleep(20000);
 DWORD elapsed=timeGetTime()-before; assert(elapsed>=10 && elapsed<500);
 pthread_mutex_init(&timerEventsLock,NULL);
 for (target=1;target<=1000;target++) {
   MMRESULT id=timeSetEvent(0,0,callback,0,TIME_ONESHOT);
   assert(id==target);
   assert(id==__atomic_load_n(&callback_id,__ATOMIC_ACQUIRE));
 }
 assert(emuTimerMetric(0)==1000 && emuTimerMetric(1)==1000);
 assert(emuTimerMetric(2)==1000 && emuTimerMetric(3)==0);
 usleep(10000);
 puts("actual timer: 1000 immediate one-shots freed before return; IDs and lifecycle balanced PASS");
}
'''
with tempfile.TemporaryDirectory(prefix='emu-web-timer-') as tmp:
    tmp = pathlib.Path(tmp)
    def run(name, source, clock_source=clock):
        c = tmp / (name + '.c'); exe = tmp / name
        c.write_text(header + clock_source + source + tail)
        subprocess.run(['cc','-pthread','-g','-O1','-fsanitize=address,undefined',
                        str(c),'-o',str(exe)], check=True, capture_output=True)
        return subprocess.run([str(exe)], capture_output=True, text=True, timeout=40)
    fixed = run('fixed', body)
    assert fixed.returncode == 0, fixed.stderr
    print(fixed.stdout.strip())
    old = body.replace('return timerId;',
                       'return (MMRESULT) newTimer->timerId;')
    assert old != body
    regression = run('old-return', old)
    assert regression.returncode != 0 and 'heap-use-after-free' in regression.stderr, regression.stderr
    print('pre-fix return under identical scheduling barrier: ASAN heap-use-after-free reproduced (expected)')

    coarse_clock = re.sub(r'return \(DWORD\) ?GetTickCount64\(\);', 'return (DWORD)(time(NULL)*1000);', clock)
    assert coarse_clock != clock
    regression = run('coarse-clock', body, coarse_clock)
    assert regression.returncode != 0 and 'elapsed>=10' in regression.stderr, regression.stderr
    print('pre-fix whole-second clock fails subsecond timing assertion (expected)')
