"""Run the native async music browser state machine with a manually scheduled worker."""
from pathlib import Path
import os, shutil, subprocess, tempfile
root=Path(__file__).resolve().parents[1]
a=(root/'audio.c').read_text(encoding='utf8')
f=(root/'tests/music_picker_check.py').read_text(encoding='utf8')
def part(s,b,e):
 i=s.index(b);return s[i:s.index(e,i)]
dirs=part(f,'#if defined(_WIN32)','#endif\ntypedef bool atomic_bool;')+'#endif\n'
# The CRT returns ENOENT at normal _findnext EOF; POSIX readdir leaves errno unset.
dirs=dirs.replace('if(!d->first && _findnext(d->handle,&d->data))return NULL;', 'if(!d->first && _findnext(d->handle,&d->data)){if(errno==ENOENT)errno=0;return NULL;}')
src=r'''
#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>
#include <sys/stat.h>
#include <errno.h>
#include "cream_paths.h"
#include "music_picker.h"
#include "music_wav.h"
'''+dirs+r'''
#define CREAM_PICKER_ASYNC 1
typedef bool atomic_bool;
typedef struct drmp3 drmp3;
typedef int16_t Sint16;
typedef int pthread_t;
typedef int pthread_attr_t;
#define atomic_load(p) (*(p))
#define atomic_store(p,v) (*(p)=(v))
#define atomic_load_explicit(p,o) (*(p))
#define atomic_store_explicit(p,v,o) (*(p)=(v))
static void *(*scheduled)(void *);
static void *scheduled_arg;
static unsigned yielded;
static int pthread_attr_init(pthread_attr_t *p){*p=0;return 0;}
static int pthread_attr_setstacksize(pthread_attr_t *p,size_t n){(void)p;assert(n>=262144);return 0;}
static void pthread_attr_destroy(pthread_attr_t *p){(void)p;}
static int pthread_create(pthread_t *t,const pthread_attr_t *a,void *(*f)(void *),void *arg){
    (void)t;(void)a;assert(!scheduled);scheduled=f;scheduled_arg=arg;return 0;
}
static int pthread_join(pthread_t t,void *p){(void)t;(void)p;assert(!scheduled);return 0;}
static void run_worker(void){assert(scheduled);void *(*f)(void *)=scheduled;scheduled=NULL;f(scheduled_arg);}
static void SDL_Delay(unsigned ms){assert(ms>0);++yielded;}
static char mount_path[]="fixture";
static int skip_requested;
static bool rockola_skip(int direction){skip_requested=direction;return true;}
'''+part(a,'enum { MUSIC_PICK_LIMIT','static bool picker_copy(void)')+r'''
static void mkdir_ok(const char *p){assert(!MAKE_DIR(p));}
static void create(const char *p){FILE *f=fopen(p,"wb");assert(f);fclose(f);}
static size_t find(const char *name){
 for(size_t i=0;i<audio_picker_count();++i)if(!strcmp(audio_picker_name(i),name))return i;
 assert(0);return 0;
}
int main(void){
 mkdir_ok("fixture");mkdir_ok("fixture/CreamCloud SD");mkdir_ok("fixture" CREAM_RECEIVED_DIR);
 mkdir_ok("fixture/Music");create("fixture" CREAM_RECEIVED_DIR "/One.wav");
 create("fixture/Music/Two.mp3");
 assert(audio_picker_open()==0 && audio_picker_scanning() && !*audio_picker_folder());
 assert(audio_picker_scan_tick()==0); /* No worker yet. */
 run_worker();assert(!audio_picker_count() && !*audio_picker_folder()); /* private list, no premature publish */
 assert(audio_picker_scan_tick()==1 && audio_picker_count()==1 && !strcmp(audio_picker_folder(),CREAM_RECEIVED_DIR));
 assert(!strcmp(audio_picker_name(0),"One.wav") && !audio_picker_scanning());
 assert(audio_picker_go_up()); /* cancellation before scan doesn't lose list */
 atomic_store(&picker_scan.cancel,true);run_worker();
 assert(audio_picker_scan_tick()==-2 && !strcmp(audio_picker_folder(),CREAM_RECEIVED_DIR) && audio_picker_count()==1);
 assert(audio_picker_go_up());run_worker();atomic_store(&picker_scan.cancel,true);
 assert(audio_picker_scan_tick()==-2 && !strcmp(audio_picker_folder(),CREAM_RECEIVED_DIR) && audio_picker_count()==1);
 assert(audio_picker_go_up());run_worker();assert(audio_picker_scan_tick()==1 && !strcmp(audio_picker_folder(),CREAM_SD_DIR));
 assert(audio_picker_go_up());run_worker();assert(audio_picker_scan_tick()==1 && !strcmp(audio_picker_folder(),"/"));
 size_t music=find("Music");assert(audio_picker_enter(music));assert(!strcmp(audio_picker_folder(),"/"));
 run_worker();assert(audio_picker_scan_tick()==1 && !strcmp(audio_picker_folder(),"/Music"));
 assert(!strcmp(audio_picker_name(0),"Two.mp3"));
 /* Missing directory fails atomically and a queued cross-folder skip invokes only after publish. */
 assert(picker_scan_start("/Missing",false,0));run_worker();
 assert(audio_picker_scan_tick()==-1 && !strcmp(audio_picker_folder(),"/Music") && audio_picker_count()==1);
 assert(picker_scan_start(CREAM_RECEIVED_DIR,false,-1));assert(!skip_requested);run_worker();
 assert(!skip_requested && !strcmp(audio_picker_folder(),"/Music"));
 assert(audio_picker_scan_tick()==1 && skip_requested==-1 && !strcmp(audio_picker_folder(),CREAM_RECEIVED_DIR));
 mkdir_ok("fixture" CREAM_MEDIA_DIR);create("fixture" CREAM_MEDIA_DIR "/0123456789abcdef_Title.wav");
 for(unsigned i=0;i<35;++i){char p[160];snprintf(p,sizeof(p),"fixture" CREAM_MEDIA_DIR "/nonmusic%u.txt",i);create(p);}
 yielded=0;assert(audio_picker_open()==1);run_worker();assert(yielded>=2);
 assert(audio_picker_scan_tick()==1 && audio_picker_count()==1 && !strcmp(audio_picker_name(0),"Title.wav"));
 free(picker_entries);return 0;
}
'''
with tempfile.TemporaryDirectory() as d:
 d=Path(d);(d/'check.c').write_text(src,encoding='utf8')
 exe='check.exe' if os.name=='nt' else 'check'
 cmd=['cl','/nologo','/std:c11','/utf-8',f'/I{root}','check.c'] if shutil.which('cl') else ['cc','-std=c11','-I',str(root),'check.c','-o',exe]
 subprocess.run(cmd,cwd=d,check=True)
 subprocess.run([str(d/exe)],cwd=d,check=True)
print('Async picker: delayed publish, cancel before/after completion, failure preserves previous list, fallback, cross-folder skip and cooperative yielding passed.')
