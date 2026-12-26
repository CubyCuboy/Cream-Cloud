"""Exercise the actual row worker/fence and cached converter with padded changing frames."""
import os,shutil,subprocess,tempfile
from pathlib import Path
root=Path(__file__).resolve().parents[1]
stub="""#pragma once
#include <stdint.h>
typedef struct {int width,height,format,flags,colorspace,color_range,linesize[8];uint8_t *data[8];} AVFrame;
enum {AV_FRAME_FLAG_INTERLACED=1,AV_PIX_FMT_NV12,AV_PIX_FMT_YUV420P,AV_PIX_FMT_YUVJ420P,AVCOL_SPC_UNSPECIFIED,AVCOL_SPC_BT709,AVCOL_SPC_SMPTE170M,AVCOL_SPC_BT470BG,AVCOL_RANGE_JPEG};
"""
cc=r"""
#include <assert.h>
#include <stdio.h>
#include <string.h>
#ifdef _WIN32
#include <windows.h>
#include <process.h>
typedef HANDLE pthread_t; typedef int pthread_attr_t; typedef CRITICAL_SECTION pthread_mutex_t;typedef CONDITION_VARIABLE pthread_cond_t;
#define pthread_mutex_lock EnterCriticalSection
#define pthread_mutex_unlock LeaveCriticalSection
#define pthread_cond_signal WakeConditionVariable
#define pthread_mutex_destroy DeleteCriticalSection
#define pthread_cond_destroy(c) ((void)0)
#define pthread_mutex_init(m,a) (InitializeCriticalSection(m),0)
#define pthread_cond_init(c,a) (InitializeConditionVariable(c),0)
#define pthread_cond_wait(c,m) SleepConditionVariableCS(c,m,INFINITE)
#define pthread_attr_init(a) (*(a)=0,0)
#define pthread_attr_setstacksize(a,s) (*(a)=(s),0)
#define pthread_attr_destroy(a) ((void)0)
typedef struct {void*(*fn)(void*);void *arg;} Start;
static unsigned __stdcall run(void *p){Start s=*(Start*)p;free(p);s.fn(s.arg);return 0;}
static int pthread_create(pthread_t *t,const pthread_attr_t *a,void *(*f)(void*),void *arg){
    Start *s=malloc(sizeof(*s));assert(s);*s=(Start){f,arg};*t=(HANDLE)_beginthreadex(NULL,*a,run,s,0,NULL);return *t?0:1;}
static void pthread_join(pthread_t t,void *p){(void)p;assert(WaitForSingleObject(t,5000)==WAIT_OBJECT_0);CloseHandle(t);}
#else
#include <pthread.h>
#endif
#include "video_fast.h"
#include "video_rows.h"
static unsigned char y[1344*736],u[1344*368],v[1344*368];static uint32_t actual[640*360+1],reference[640*360+1];
int main(void){
    ClipRows r={0};memset(actual,0xad,sizeof(actual));memset(reference,0xad,sizeof(reference));
    for(unsigned i=0;i<sizeof(y);++i)y[i]=(i*39+i/257)%256;
    for(unsigned i=0;i<sizeof(u);++i){u[i]=(i*17+i/91)%256;v[i]=(i*7)%256;}
    for(unsigned k=0;k<18;++k){
        unsigned w=k%3?640:401,h=k%3?360:219,stride=(w+63)&~63;
        AVFrame f={.width=1280,.height=720,.format=k%2?AV_PIX_FMT_NV12:AV_PIX_FMT_YUV420P,
            .color_range=k%5?AVCOL_RANGE_JPEG:0,.colorspace=k%4?AVCOL_SPC_BT709:AVCOL_SPC_SMPTE170M,
            .data={y,u,v},.linesize={1344,1344,1344}};
        y[0]^=0xf3;u[0]^=0x93;
        assert(clip_convert_rows(&r,&f,actual,w,h,stride,false));
        assert(clip_fast_rgba_stride(&f,reference,w,h,stride));
        assert(memcmp(actual,reference,sizeof(actual))==0);
        assert(actual[640*360]==0xadadadadu);
        f.linesize[1]=1;assert(!clip_convert_rows(&r,&f,actual,w,h,stride,false));
    }
    assert(r.started);clip_rows_close(&r);return 0;
}
"""
with tempfile.TemporaryDirectory() as d:
    p=Path(d);(p/"libavutil").mkdir()
    (p/"libavutil/frame.h").write_text(stub);(p/"libavutil/pixfmt.h").write_text('#include "frame.h"')
    for name in ("video_fast.h","video_rows.h"):shutil.copyfile(root/name,p/name)
    (p/'check.c').write_text(cc);exe="check.exe" if os.name=="nt" else "check"
    args=['cl','/nologo','/std:c11','/I.','check.c'] if shutil.which('cl') else ['cc','-std=c11','-pthread','-I.','check.c','-o',exe]
    subprocess.run(args,cwd=d,check=True);subprocess.run([str(p/exe)],check=True,timeout=15)
print("Dual-core row handoff, scalar fallback, changing colour matrix/layout/size, padding and completion fence passed.")
