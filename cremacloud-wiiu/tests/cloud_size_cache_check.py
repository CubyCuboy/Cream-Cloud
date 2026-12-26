"""Exercise production size scheduler and result publication with synthetic threads."""
from pathlib import Path
import os, shutil, subprocess, tempfile

root=Path(__file__).resolve().parents[1]
source=(root/'drive_cloud_size.inc').read_text('utf8')
def cut(a,b):
    i=source.index(a)
    return source[i:source.index(b,i+len(a))]
prefix=r"""
#include "cloud_size.h"
#include <stdio.h>
#include <assert.h>
typedef int64_t OSTime;
typedef int pthread_t;
typedef bool atomic_bool;
#define atomic_store(p,v) (*(p)=(v))
#define atomic_load(p) (*(p))
#define OSSecondsToTicks(x) ((int64_t)(x)*1000)
#define OSMillisecondsToTicks(x) (x)
enum {DRIVE_CLOUD=1,DRIVE_LOCAL=0};
typedef struct {
    bool linked,pending,list_error,auth_error,detail,slot_review;
    unsigned page,count,selected;
    char sizes[10][25];
    bool size_directory[10],listed_size[10];
    unsigned char size_state[10];
} DriveView;
static DriveView view;
static bool active;
static char file_ids[10][160],access_token[2200]="fixture-token";
static int pending_page=-1,pending_library=-1;
static OSTime token_expires=0,now=0;
static OSTime OSGetSystemTime(void){return now;}
static unsigned starts,joins,invalidations;
static void file_browser_size(char *out,size_t cap,uint64_t bytes){snprintf(out,cap,"%llu B",(unsigned long long)bytes);}
"""
decl=cut('enum { CLOUD_SIZE_CACHE_CAP','static void drive_size_interrupt')
helpers=cut('static void drive_size_interrupt','static bool size_user_stop')
runtime=r"""
static void invalidate_listed_metadata(void){++invalidations;}
static void *drive_size_worker(void *unused){(void)unused;return NULL;}
static int pthread_create(pthread_t *t,void *attr,void *(*fn)(void *),void *unused){
    (void)t;(void)attr;(void)fn;(void)unused;++starts;
    assert(!strcmp(size_job.token,"fixture-token"));return 0;
}
static int pthread_join(pthread_t t,void **r){(void)t;(void)r;++joins;return 0;}
"""
cache=cut('static const DriveSizeCache *drive_size_known','static void drive_size_shutdown')
tests=r"""
int main(void){
    view=(DriveView){.linked=true,.page=DRIVE_CLOUD,.count=3,.size_directory={true,false,true}};
    strcpy(file_ids[0],"folder-a");strcpy(file_ids[1],"binary");strcpy(file_ids[2],"folder-b");
    strcpy(view.sizes[1],"31 B");view.size_state[1]=CC_SIZE_KNOWN;
    drive_cloud_measure_visible(true);
    assert(drive_size_queue(now)&&starts==1&&size_active&&view.size_state[0]==CC_SIZE_PENDING);
    assert(!drive_size_queue(now)&&starts==1);
    size_job.result=(CloudSizeResult){.bytes=100,.state=CC_SIZE_KNOWN};size_done=true;
    assert(drive_size_publish(now)&&joins==1&&!size_active&&!strcmp(view.sizes[0],"100 B"));
    assert(drive_size_queue(now)&&starts==2&&!strcmp(size_job.id,"folder-b"));
    size_job.result=(CloudSizeResult){.bytes=80,.state=CC_SIZE_PARTIAL};size_done=true;
    assert(drive_size_publish(now)&&view.size_state[2]==CC_SIZE_PARTIAL&&!strcmp(view.sizes[2],"80 B"));
    assert(!drive_size_queue(now)&&starts==2); /* cache reused */
    drive_size_invalidate();assert(invalidations==1&&view.size_state[0]==CC_SIZE_UNKNOWN&&view.size_state[2]==CC_SIZE_UNKNOWN);
    assert(view.size_state[1]==CC_SIZE_KNOWN&&!strcmp(view.sizes[1],"31 B")); /* direct authoritative data untouched */
    now=1000;assert(drive_size_queue(now)&&starts==3);
    unsigned old=size_job.generation;drive_size_invalidate();assert(size_cancel&&size_generation!=old);
    size_job.result=(CloudSizeResult){.bytes=999,.state=CC_SIZE_KNOWN};size_done=true;
    drive_size_publish(now);assert(!drive_size_known("folder-a",now)&&!*view.sizes[0]); /* stale account/job cannot leak */
    now=2000;view.selected=2;assert(drive_size_queue(now)&&!strcmp(size_job.id,"folder-b"));
    drive_cloud_measure_visible(false);assert(size_cancel);
    size_job.result=(CloudSizeResult){.bytes=200,.state=CC_SIZE_KNOWN};size_done=true;
    drive_size_publish(now);assert(!drive_size_known("folder-b",now)&&view.size_state[2]==CC_SIZE_UNKNOWN);
    now=3000;assert(!drive_size_queue(now));drive_cloud_measure_visible(true);
    active=true;assert(!drive_size_queue(now));active=false;
    token_expires=now+1000;assert(!drive_size_queue(now));token_expires=0;
    assert(drive_size_queue(now)&&starts==5);
    size_job.result=(CloudSizeResult){.state=CC_SIZE_UNKNOWN};size_done=true;drive_size_publish(now);
    assert(drive_size_known("folder-b",now)&&!drive_size_known("folder-b",now+OSSecondsToTicks(CLOUD_SIZE_FAILED_TTL)));
    puts("Drive metadata scheduler: selected-first, pending/partial, exact cache, expiry, cancel and account-generation fence passed.");
}
"""
with tempfile.TemporaryDirectory() as d:
    p=Path(d);(p/'check.c').write_text(prefix+decl+helpers+runtime+cache+tests,encoding='utf8')
    cjson=str(root/'third_party/cJSON.c')
    cmd=(['cl','/nologo','/std:c11','/utf-8','/I'+str(root),'check.c',cjson] if shutil.which('cl')
         else ['cc','-std=c11','-I'+str(root),'check.c',cjson,'-o','check'])
    subprocess.run(cmd,cwd=p,check=True)
    subprocess.run([str(p/('check.exe' if os.name=='nt' else 'check'))],cwd=p,check=True)
