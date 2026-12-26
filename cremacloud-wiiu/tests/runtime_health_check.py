"""Exercise the local-only log, bounded ring, pressure mode and exact scratch allowlist."""
import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import time

root=Path(__file__).resolve().parents[1]
src=(root/'runtime_health.c').read_text(encoding='utf-8')
src=src.replace('#include <pthread.h>','').replace('#include <coreinit/thread.h>','').replace('#include <coreinit/time.h>','')
prefix=r"""
#include <assert.h>
#include <stdint.h>
#include <stddef.h>
#include <errno.h>
#include <sys/stat.h>
#ifdef _WIN32
#define lstat stat
#ifndef S_ISREG
#define S_ISREG(m) (((m)&_S_IFMT)==_S_IFREG)
#endif
#ifndef ENOTSUP
#define ENOTSUP EINVAL
#endif
#endif
#include <stdlib.h>
#ifndef _WIN32
#include <pthread.h>
#define pthread_create cc_test_pthread_create
#define pthread_join cc_test_pthread_join
#else
typedef int pthread_t;
#endif
typedef int OSThread;
static OSThread *OSGetCurrentThread(void){return 0;}
static void OSSetThreadPriority(OSThread *t,int p){(void)t;(void)p;}
static unsigned OSMillisecondsToTicks(unsigned n){return n;}
static unsigned OSGetSystemTime(void){return 123;}
static unsigned test_decoded,test_dropped,test_unique;
unsigned video_present_fps(void){return 60;}
unsigned video_decoded_frames(void){return test_decoded;}
unsigned video_dropped_frames(void){return test_dropped;}
unsigned video_unique_presented_frames(void){return test_unique;}
#include "video.h"
VideoWork video_work(void){return (VideoWork){.decode=test_decoded*100u,.convert=test_decoded*20u,.upload=test_unique*5u,.scene=test_unique/20u,
 .seek_drop=test_decoded?2u:0u,.rate_drop=test_decoded?3u:0u,.late_drop=test_decoded?5u:0u,.pts_backwards=test_decoded?1u:0u,
 .demux=test_decoded*3u,.audio_decode=test_decoded*4u,.audio_backpressure=test_decoded?12u:0u,.audio_overflow=test_decoded?9u:0u,
 .audio_trim=test_decoded?5u:0u,.audio_staged_peak=test_decoded?1024u:0u,
 .tv_swap=test_unique*10u,.pad_swap=test_unique*13u,.gpu_compose=test_unique*15u,.output_count=test_unique};}
static unsigned OSTicksToMilliseconds(unsigned n){return n;}
static void OSSleepTicks(unsigned n){(void)n;}
static void *(*task)(void *);
static int pthread_create(pthread_t *t,void *attr,void *(*fn)(void *),void *arg){
 (void)t;(void)attr;(void)arg;task=fn;return 0;
}
static int pthread_join(pthread_t t,void *out){(void)t;(void)out;task(0);return 0;}
"""
suffix=r"""
int main(int argc,char **argv){
 assert(argc==2);
 cc_runtime_init(argv[1]);
 assert(running && task); assert(!cc_debug_verbose()); cc_debug_set_verbose(true);
 cc_runtime_tick(0,0,0,false,0,0,1000);
 assert(!cc_runtime_pressure());
 for(unsigned i=0;i<3;++i)cc_runtime_present(32000);
 cc_runtime_tick(0,0,0,false,0,0,1100);
 assert(cc_runtime_pressure());
 cc_runtime_tick(0,0,0,false,0,0,3300);
 assert(!cc_runtime_pressure());
 cc_runtime_tick(2,2,0,true,100,1,4000);
 assert(cc_runtime_pressure());
 test_decoded=240;test_dropped=10;test_unique=210;
 cc_runtime_tick(2,2,1,false,100,1,6500);
 assert(!cc_runtime_pressure());
 CcDiagPerformance measured=cc_runtime_performance();assert(measured.frames==3&&measured.slow_frames==3&&measured.max_us==32000&&measured.interval_ms==5500);
 cc_runtime_pause();assert(cc_runtime_performance().interval_ms==0);
 assert(!cc_runtime_pressure());
 cc_runtime_event(CC_LOG_UPLOAD,-1);
 for(unsigned i=0;i<LOG_CAP+50;++i)enqueue("record");
 assert(atomic_load(&head)-atomic_load(&tail)==LOG_CAP);
 assert(dropped>0);
 cc_runtime_shutdown();
 assert(!running);
 return 0;
}
"""
with tempfile.TemporaryDirectory(prefix='cream-runtime-health-') as d:
    d=Path(d);mount=d/'sd'
    config=mount/'wiiu/apps/Cream_Cloud/confi'
    scratch=mount/'CreamCloud SD/Temporal'
    cache=config/'cache/media'
    cache.mkdir(parents=True);scratch.mkdir(parents=True)
    old=time.time()-90000
    old_files=[cache/'pending.tmp',scratch/'drive-system-metadata.part',scratch/'drive-tree.part']
    retained=[scratch/'.creamcloud-antes-restaurar.part',scratch/'save.zip',scratch/'.lan.part',cache/'011.bin']
    for f in old_files+retained:
        f.write_bytes(b'test');os.utime(f,(old,old))
    c=d/'test.c';c.write_text(prefix+src+suffix,encoding='utf-8')
    exe=d/('test.exe' if os.name=='nt' else 'test')
    if shutil.which('cl'):
        cmd=['cl','/nologo','/std:c11','/experimental:c11atomics','/utf-8','/I'+str(root),str(c),'/Fe:'+str(exe)]
    else:
        cmd=[os.environ.get('CC','cc'),'-std=gnu11','-I',str(root),str(c),'-o',str(exe)]
    subprocess.run(cmd,cwd=d,check=True)
    subprocess.run([str(exe),str(mount)],cwd=d,check=True)
    assert all(not f.exists() for f in old_files)
    assert all(f.read_bytes()==b'test' for f in retained)
    log=(config/'runtime.log').read_text()
    assert 'stale-scratch=3' in log and 'video-state 0 -> 2 backend=2' in log and 'event=1 result=-1' in log and 'present=3' in log
    assert 'video-metrics target-hz=60 decoded=240 unique-presented=210 skipped=10' in log
    assert 'video-work decode-us=24000 convert-us=4800 upload-us=1050 scene-redraws=10' in log
    assert 'video-drops seek=2 rate=3 late=5 pts-backwards=1' in log
    assert 'video-audio demux-us=720 audio-decode-us=960 ring-backpressure-polls=12 overflow-samples=9 trim-samples=5 stage-peak-samples=1024' in log
    assert 'video-output frames=210 tv-swap-us=2100 pad-swap-us=2730 composite-us=3150' in log
    assert len(log.encode())<128*1024
    assert str(mount) not in log
print("Runtime pressure, bounded logging, safe exact scratch cleanup and preserved recovery/transfer files passed.")
