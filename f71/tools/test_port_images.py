#!/usr/bin/env python3
"""Fault-inject the module image reader and independent RAM picker callbacks."""
from pathlib import Path
import subprocess
import tempfile

cpp = Path(__file__).resolve().parents[1] / 'app/src/main/cpp'
files = (cpp.parents[3] / 'vendor/emu71plus/FILES.C').read_text(encoding='latin-1').replace('\r\n', '\n')
jni = (cpp / 'emu-jni.c').read_text()
reader = files[files.index('BOOL MapFile('):files.index('//#    BEEP Patch check')]
ports = (cpp / 'android-portcfg.c').read_text(encoding='latin-1')
emu = (cpp.parents[3] / 'vendor/emu71plus/EMU71.H').read_text(encoding='latin-1').replace('\r\n', '\n')
types = emu[emu.index('enum MODULETYPE {'):emu.index('} PORTDATA, *PPORTDATA;') + len('} PORTDATA, *PPORTDATA;')]
reset = files[files.index('VOID ResetPortModule('):files.index('VOID ResetDocument(')]
save = ports[ports.index('VOID SaveCurrPortConfig('):ports.index('/*static*/ VOID Cleanup(')]
delete = ports[ports.index('static VOID FreePortCfg('):ports.index('VOID DelPortCfg(')]
callbacks = jni[jni.index('JNIEXPORT jboolean JNICALL Java_org_emulator_seventy_one_PortSettingsFragment_applyPort'):
                jni.index('JNIEXPORT void JNICALL Java_org_emulator_seventy_one_PortSettingsFragment_modifyOriginalTCPData')]
shim = r'''
#include <assert.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include "lif71.h"
typedef unsigned char BYTE, *LPBYTE;
typedef uint32_t DWORD, *LPDWORD;
typedef uint64_t QWORD;
typedef const char *LPCTSTR;
typedef int BOOL, HANDLE, jint, jboolean, jobject, jstring;
#define JNIEXPORT
#define JNICALL
#define JNI_TRUE 1
#define JNI_FALSE 0
#define TRUE 1
#define FALSE 0
#define CONST const
#define CLL(x) UINT64_C(x)
#define MAXDWORD UINT32_MAX
#define INVALID_FILE_SIZE MAXDWORD
#define GetLastError() 0
#define NO_ERROR 0
#define _ASSERT(x) ((void)0)
#define AbortMessage(x) ((void)0)
#define SetCurrentDirectory(x) ((void)0)
#define INVALID_HANDLE_VALUE (-1)
#define CreateFile(...) (open_error ? -1 : 1)
#define GetFileSize(f,h) file_size
#define CopyMemory memcpy
typedef char TCHAR,*LPTSTR,*LPSTR;
typedef unsigned short WORD;
typedef unsigned UINT;
typedef int INT;
typedef void VOID;
typedef struct {DWORD dwBase; BOOL bCfg;} SATCFG,*PSATCFG;
#define MAX_PATH 256
#define ARRAYSIZEOF(a) (sizeof(a)/sizeof((a)[0]))
#define VERIFY(x) ((void)(x))
#define InfoMessage(x) ((void)0)
#define _tcsncpy strncpy
#define lstrlen strlen
#define DuplicateString(s) strcpy(malloc(strlen(s)+1),s)
#define MP 1
static struct { int HST; } Chipset;
static BYTE ram[16384], image[sizeof(ram)/2], saved[sizeof(image)];
''' + types + r'''
#include "android-portcfg.h"
static PORTCFG portcfg = { .nType=TYPE_RAM, .pbyData=ram, .dwSize=sizeof(ram) };
static PPORTCFG psPortCfg[1];
static PPORTDATA psExtPortData[1];
BOOL bChanged[1];
#define CfgModule(port) (&psPortCfg[port])
#define getPortCfg(p,i) (&portcfg)
static DWORD Npack(const BYTE *data,int count) {
    DWORD v=0;
    while(count) v=(v<<4) | data[--count];
    return v;
}
typedef const struct Methods *JNIEnv;
struct Methods {
    const char *(*GetStringUTFChars)(JNIEnv *,jstring,void *);
    void (*ReleaseStringUTFChars)(JNIEnv *,jstring,const char *);
};
static const char *get(JNIEnv *env,jstring filename,void *isCopy) { return "ram"; }
static void release(JNIEnv *env,jstring filename,const char *s) {}
static int open_error, read_error, short_tail, write_error, short_write, truncate_error, close_error;
static DWORD file_size=sizeof(image), pos, closes;
static BOOL ReadFile(HANDLE f,void *p,DWORD n,DWORD *done,void *o) {
    if (read_error) { *done=MAXDWORD; return TRUE; } /* the shared shim can return (DWORD)-1 */
    if (short_tail && pos) --n;
    assert(pos+n<=sizeof(image));
    memcpy(p,image+pos,n);
    pos+=n;
    *done=n;
    return TRUE;
}
static BOOL WriteFile(HANDLE f,const void *p,DWORD n,DWORD *done,void *o) {
    if (write_error) { *done=0; return FALSE; }
    if (short_write) --n;
    assert(pos+n<=sizeof(saved));
    memcpy(saved+pos,p,n);
    pos+=n;
    *done=n;
    return TRUE;
}
static BOOL SetEndOfFile(HANDLE f) { return !truncate_error; }
static BOOL CloseHandle(HANDLE f) { ++closes; return !close_error; }
'''
checks = r'''
int main(void) {
    const struct Methods methods={get,release};
    JNIEnv env=&methods;
    #define load() Java_org_emulator_seventy_one_PortSettingsFragment_dataLoad(&env,0,0,0,0)
    #define save() Java_org_emulator_seventy_one_PortSettingsFragment_dataSave(&env,0,0,0,0)
    image[0]=0x3b; image[1]=image[2]=0xdd; image[3]=0xed; image[sizeof(image)-1]=0x53;
    // A document provider can disappear between Apply and Save.
    for (int type=TYPE_RAM;type<=TYPE_HPIL;++type) {
        psPortCfg[0]=calloc(1,sizeof(PORTCFG));
        psPortCfg[0]->nIndex=(UINT)-1;
        if (type==TYPE_HPIL) psPortCfg[0]->lpszAddrOut=DuplicateString("localhost");
        open_error=0; pos=0;
        assert(Java_org_emulator_seventy_one_PortSettingsFragment_applyPort(&env,0,0,type,0,0,0,1));
        open_error=1;
        SaveCurrPortConfig();
        DelPort(0);
        PPORTDATA module=psExtPortData[0];
        assert(module->sInfo.nType==type);
        if (type==TYPE_HPIL) {
            assert(module->sInfo.dwSize==16 && module->pbyData[0]==0);
            module=module->pNext;
            assert(module->sInfo.nType==TYPE_ROM);
        }
        assert(module->pbyData && module->pbyData[0]==11 && module->pbyData[sizeof(ram)-1]==5);
        ResetPortData(&psExtPortData[0]);
    }
    open_error=0; Chipset.HST=0; pos=0;
    short_tail=1;
    assert(!load() && !Chipset.HST && !ram[0]);
    short_tail=0; read_error=1; pos=0;
    assert(!load() && !Chipset.HST && !ram[0]);
    read_error=0; open_error=1;
    assert(!load() && !Chipset.HST && !ram[0]);
    open_error=0; pos=0;
    assert(load() && Chipset.HST && ram[0]==11 && ram[sizeof(ram)-1]==5);
    pos=0;
    assert(save() && pos==sizeof(image) && !memcmp(image,saved,sizeof(image)));
    int *errors[]={&write_error,&short_write,&truncate_error,&close_error};
    for (int i=0;i<4;++i) {
        pos=closes=0; *errors[i]=1;
        assert(!save() && closes==1);
        *errors[i]=0;
    }
}
'''
with tempfile.TemporaryDirectory() as tmp:
    source = Path(tmp) / 'test.c'
    exe = Path(tmp) / 'test'
    source.write_text(shim + reader + reset + save + delete + callbacks + checks)
    subprocess.run(['cc', '-std=c11', '-g', '-O1', '-fsanitize=address,undefined', '-D__ANDROID__','-DEMUPLUS_PORT','-DEMUPLUS_PORT_ANDROID',
                    '-I', cpp, source, cpp / 'lif71.c', '-o', exe], check=True)
    subprocess.run([exe], check=True, timeout=10)
