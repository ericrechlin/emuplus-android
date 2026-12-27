#!/usr/bin/env python3
"""Fault-inject every write/allocation in actual SaveDocumentToHandle/SaveBreakpointList/SaveScreenState.

Only platform state and I/O are stubbed. The production function bodies are
extracted unmodified from vendor/emu71plus/FILES.C (the core's checked writes, plus
our SaveDocumentToHandle in cores/emu71plus/patches/FILES.C.patch) and shared/cpp/android-debugger.c, and
compiled with __ANDROID__ under ASAN/UBSAN. A negative control takes out the
checked writes and must make the same assertions fail.
"""
from pathlib import Path
import subprocess
import tempfile
root=Path(__file__).resolve().parents[1]
files=(root/'vendor/emu71plus/FILES.C').read_text(errors='replace').replace('\r\n','\n')
jni=(root/'app/src/main/cpp/emu-jni.c').read_text()
snapshot=jni[jni.index('JNIEXPORT jboolean JNICALL Java_org_emulator_calculator_NativeLib_writeStateToFd'):
             jni.index('JNIEXPORT jboolean JNICALL Java_org_emulator_calculator_NativeLib_canSaveStateAs')]
debug=(root/'../shared/cpp/android-debugger.c').read_text()
blocks=files[files.index('static BOOL WriteBlock('):files.index('static BOOL ReadBlock(')]
ours='#ifdef EMUPLUS_PORT_ANDROID\n// Android: the app saves into'
body=files[files.index('static BOOL WriteDocument(HANDLE hFile)\n{'):files.index(ours)]
start=files.index('BOOL SaveDocumentToHandle(')
body+=files[start:files.index('#else\n',start)]
# CMake links the shared Android debugger, including the Emu71 status return.
bp_type=debug[debug.index('typedef struct {\n\tint32_t  bEnable;'):debug.index('#define MAXBREAKPOINTS')].replace('#endif\n','')
start=debug.index('BOOL SaveBreakpointList(')
breakpoints=debug[start:debug.index('\n}\n',start)+3]
header=r'''
#include <assert.h>
#include <pthread.h>
#define EMUXX 71
typedef const void *LPCVOID;
static pthread_mutex_t dbg_lock = PTHREAD_MUTEX_INITIALIZER;
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
typedef int BOOL,INT; typedef unsigned UINT,DWORD; typedef unsigned short WORD;
typedef short SWORD; typedef unsigned char BYTE,*LPBYTE; typedef char *LPSTR;
typedef void *HANDLE;
typedef char TCHAR; typedef const TCHAR *LPCTSTR;
#define JNIEXPORT
#define JNICALL
typedef int JNIEnv,jboolean,jint;
typedef void *jobject;
#define JNI_TRUE 1
#define JNI_FALSE 0
enum { SM_RUN, SM_INVALID, SM_RETURN, SM_SLEEP, HANDLE_TYPE_FILE };
struct _HANDLE { int handleType, fileDescriptor; };
static BOOL bDocumentAvail = 1;
static UINT state;
static UINT SwitchToState(UINT next){UINT old=state;state=next;return old;}
static UINT PauseCalculator(void){return SwitchToState(SM_INVALID);}
static void ResumeCalculator(UINT before){SwitchToState(before);}
#define TRUE 1
#define FALSE 0
#define VOID void
#define _ASSERT assert
#define _T(x) x
#define FILE_BEGIN 0
#define FILE_CURRENT 1
#define CONST const
#define INVALID_SET_FILE_POINTER ((DWORD)-1)
#define CP_ACP 0
#define WC_COMPOSITECHECK 0
#define ARRAYSIZEOF(x) (sizeof(x)/sizeof((x)[0]))
#define lstrlen strlen
#define TYPE_EMPTY 0
#define TYPE_RAM 1
#define TYPE_ROM 2
#define TYPE_HRD 3
#define TYPE_HPIL 4
typedef struct {DWORD dwBase;BOOL bCfg;} SATCFG;
typedef struct {DWORD dwStructSize,dwCfgSize,nType,dwSize,dwChips;BOOL bHybrid;} INFO;
typedef struct {DWORD dwAddrSize;char *lpszAddrOut;WORD wPortOut,wPortIn;} TCP;
typedef struct PORT {struct PORT *pNext;INFO sInfo;SATCFG *psCfg;DWORD dwNameSize;
 char *pszName;LPBYTE pbyData;TCP *psTcp;} PORT,*PPORTDATA;
typedef struct {DWORD dwStructSize,dwPortRev;} PORTPLUG;
typedef struct {int left,top;} RECT;
typedef struct {int length;RECT rcNormalPosition;} WINDOWPLACEMENT;
static struct {SWORD nPosX,nPosY;WORD wRomCrc;BOOL bExtModulesPlugged;} Chipset;
static HANDLE hCurrentFile=(void*)1,hWnd=(void*)2;
static BYTE bySignature[16]; static const BYTE byScreenTag[sizeof("Emu71+ Screen\x01")]; typedef void *LPOVERLAPPED; typedef const void *LPCVOID_; typedef DWORD *LPDWORD; typedef long LONG,*PLONG; static char szCurrentKml[]="test.kml";
static PPORTDATA psExtPortData[6];
''' + bp_type + r'''
static WORD wBreakpointCount=2;
static BP_T sBreakpoint[2];
static DWORD position;
static int writes,fail_write,short_write,allocs,fail_alloc,live,fail_seek,fail_truncate;
static void *fault_malloc(size_t n){allocs++;if(allocs==fail_alloc)return NULL;void *p=malloc(n?n:1);if(p)live++;return p;}
static void fault_free(void *p){if(p)live--;free(p);}
#define malloc fault_malloc
#define free fault_free
static BOOL WriteFile(HANDLE f,const void *b,DWORD n,DWORD *written,void *overlap){
 (void)f;(void)b;(void)overlap;writes++;*written=n;
 if(writes==fail_write){*written=0;return FALSE;}
 if(writes==short_write){assert(n>0);*written=n-1;}
 position+=*written;
 return TRUE;
}
static DWORD SetFilePointer(HANDLE f,int n,void *h,int origin){
 if(fail_seek) return INVALID_SET_FILE_POINTER;
 position=(origin==FILE_BEGIN?0:position)+n;
 return position;
}
/* the Large Screen: a screen of 100 bytes behind the breakpoint list */
static DWORD HpilVideoStateSize(void){return 100;}
static DWORD HpilVideoSaveState(BYTE *p,DWORD n){memset(p,'x',n);return n;}
static BOOL SetEndOfFile(HANDLE f){return !fail_truncate;}
static BOOL GetWindowPlacement(HANDLE w,WINDOWPLACEMENT *p){p->rcNormalPosition.left=p->rcNormalPosition.top=0;return 1;}
static void AbortMessage(const char *s){}
static void CrcRom(WORD *p){*p=0;}
static int WideCharToMultiByte(int cp,int flags,const char *s,int n,char *out,int len,void *a,void *b){memcpy(out,s,n);return n;}
'''
tail=r'''
static void reset(void){writes=allocs=0;fail_write=short_write=fail_alloc=fail_seek=fail_truncate=0;assert(live==0);}
int main(void){
 PORT ports[4]={0};SATCFG cfg[4]={0};BYTE data[32]={0};TCP tcp={9,"127.0.0.1",60001,60000};
 for(int i=0;i<4;i++){
   ports[i].sInfo=(INFO){sizeof(INFO),sizeof(SATCFG),i+1,sizeof(data),1,1};
   ports[i].psCfg=&cfg[i];ports[i].dwNameSize=8;ports[i].pszName="test.rom";
   ports[i].pbyData=data;ports[i].psTcp=&tcp;psExtPortData[i]=&ports[i];
 }
 // Background autosave can run with the ports dismounted in Port Configuration.
 const UINT states[]={SM_RUN,SM_INVALID,SM_SLEEP};
 for(unsigned i=0;i<ARRAYSIZEOF(states);++i) for(int fail=0;fail<=1;++fail){
   reset();state=states[i];fail_write=fail;
   assert(Java_org_emulator_calculator_NativeLib_writeStateToFd(NULL,NULL,42)==!fail);
   assert(state==states[i]);
 }
 DWORD withBreakpoints=0;
 for(int count=2;count>=0;count-=2){
   wBreakpointCount=count;
   reset();assert(SaveDocumentToHandle(hCurrentFile));int total=writes,allocations=allocs;assert(live==0);
   // The empty marker takes the place of count and size before the screen.
   if(count) withBreakpoints=position;
   else assert(position+sizeof(sBreakpoint)==withBreakpoints);
   for(int i=1;i<=total;i++){
     reset();fail_write=i;assert(!SaveDocumentToHandle(hCurrentFile));assert(live==0);
     reset();short_write=i;assert(!SaveDocumentToHandle(hCurrentFile));assert(live==0);
   }
   /* A buffer that is not there fails the save, except the one for the screen of the Large Screen: it is left out, and the document still loads. */
   int skipped=0;
   for(int i=1;i<=allocations;i++){reset();fail_alloc=i;if(SaveDocumentToHandle(hCurrentFile)) skipped++;assert(live==0);}
   assert(skipped<=1);
   reset();fail_seek=1;assert(!SaveDocumentToHandle(hCurrentFile));assert(writes==0);
   reset();fail_truncate=1;assert(!SaveDocumentToHandle(hCurrentFile));assert(live==0);
   printf("actual state save: %d error writes + %d short writes + %d allocation failures (%d left the screen out) + seek/truncate failures PASS\n",total,total,allocations,skipped);
 }
}
'''
def build(source, exe, text):
    Path(source).write_text(text,encoding="latin-1")
    subprocess.run(['cc','-std=gnu11','-pthread','-g','-O1','-fsanitize=address,undefined','-D__ANDROID__','-DEMUPLUS_PORT','-DEMUPLUS_PORT_ANDROID',str(source),'-o',str(exe)],check=True)

with tempfile.TemporaryDirectory(prefix='emu71-save-test-') as td:
    td=Path(td)
    exe=td/'checked'
    build(td/'test.c',exe,header+breakpoints+blocks+body+snapshot+tail)
    subprocess.run([str(exe)],check=True,timeout=10)

    # Negative control: with the writes not checked, the same assertions must fail.
    whole='return WriteFile(hFile,pData,dwSize,&dwWritten,NULL) && dwWritten == dwSize;'
    assert whole in blocks
    unchecked=blocks.replace(whole,'WriteFile(hFile,pData,dwSize,&dwWritten,NULL); return TRUE;')
    exe=td/'unchecked'
    build(td/'control.c',exe,header+breakpoints+unchecked+body+snapshot+tail)
    regression=subprocess.run([str(exe)],capture_output=True,text=True,timeout=10)
    assert regression.returncode != 0, 'the unchecked writes passed the fault injection'
    print('unchecked writes fail the same fault injection (expected)')
