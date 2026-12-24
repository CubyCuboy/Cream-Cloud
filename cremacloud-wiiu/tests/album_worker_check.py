"""Manual scheduling of the shipped portrait worker; no SDL audio or user files."""
from pathlib import Path
import os,shutil,struct,subprocess,tempfile,zlib
root=Path(__file__).resolve().parents[1]
s=(root/"audio.c").read_text("utf8")
def part(a,b):
 i=s.index(a);return s[i:s.index(b,i)]
src=r"""
#include "music_art.h"
#include "music_metadata.h"
#include "album_raster.h"
#include <assert.h>
typedef unsigned atomic_uint;
typedef bool atomic_bool;
#define AUDIO_SPECTRUM_BARS 8
#define atomic_load_explicit(p,o) (*(p))
#define atomic_store_explicit(p,v,o) (*(p)=(v))
#define atomic_store(p,v) (*(p)=(v))
static const char *audio_current(void){return "fixture";}
"""+part("#define STB_IMAGE_STATIC","#include <SDL.h>")+r"""
#define __WIIU__ 1
typedef int pthread_t,pthread_attr_t,pthread_mutex_t,OSThread;
#define PTHREAD_MUTEX_INITIALIZER 0
#define OS_THREAD_ATTRIB_AFFINITY_CPU0 1
#define OS_THREAD_ATTRIB_AFFINITY_CPU2 4
static OSThread *OSGetCurrentThread(void){return NULL;}
static void OSSetThreadAffinity(OSThread *t,int m){(void)t;(void)m;}
static int OSGetThreadPriority(OSThread *t){(void)t;return 23;}
static void OSSetThreadPriority(OSThread *t,int p){(void)t;(void)p;}
static void pthread_mutex_lock(pthread_mutex_t *m){(void)m;}
static void pthread_mutex_unlock(pthread_mutex_t *m){(void)m;}
static void *(*schedule)(void *);
static void *arg;
static int pthread_attr_init(pthread_attr_t *a){(void)a;return 0;}
static int pthread_attr_setstacksize(pthread_attr_t *a,size_t n){(void)a;assert(n>=512*1024);return 0;}
static void pthread_attr_destroy(pthread_attr_t *a){(void)a;}
static int pthread_create(pthread_t *t,pthread_attr_t *a,void *(*f)(void *),void *context){
 (void)t;(void)a;assert(!schedule);schedule=f;arg=context;return 0;
}
static int pthread_join(pthread_t t,void *p){(void)t;(void)p;assert(!schedule);return 0;}
static void finish(void){assert(schedule);void *(*f)(void *)=schedule;schedule=NULL;f(arg);}
"""+part("typedef struct { uint32_t big[","void audio_music_spectrum(")+r"""
int main(void){
 unsigned w,h; const uint32_t *p;
 cover_select_track("a.mp3");
 assert(audio_music_art_pending()&&!audio_cover_tick()&&schedule);
 // Let a worker decode old red before its result can be published.
 finish();
 cover_select_track("b.mp3");cover_select_track("a.mp3");
 assert(!audio_cover_tick()&&schedule&&audio_music_art_pending());
 assert(!audio_music_art_toast(&w,&h)&&w==0&&h==0); // same filename, stale request
 finish();
 assert(audio_cover_tick()&&!schedule&&!audio_music_art_pending());
 p=audio_music_art_toast(&w,&h);assert(p&&w==68&&h==68&&p[0]==0xff0000ff);
 // A track request made during another view's worker must not let
 // the preview plane or tags overwrite the selected track's cover.
 audio_update_preview_art_revision("b.mp3",12,4);
 assert(!audio_cover_tick()&&schedule);finish();
 cover_select_track("b.mp3");assert(audio_cover_tick()&&schedule);
 assert(!audio_music_art_full(&w,&h)&&audio_music_art_pending());
 p=audio_preview_art(true,&w,&h);assert(p&&p[0]==0x0000ffff);
 finish();assert(audio_cover_tick()&&!schedule);
 p=audio_music_art_full(&w,&h);assert(p&&p[0]==0x0000ffff);
 // Same selected preview identity is retained, but a changed mtime/key
 // invalidates its loaded raster and cannot publish an obsolete worker.
 audio_update_preview_art_revision("b.mp3",12,4);assert(!audio_cover_tick()&&!schedule);
 audio_update_preview_art_revision("b.mp3",12,5);assert(!audio_cover_tick()&&schedule);finish();
 audio_update_preview_art_revision("b.mp3",12,6);assert(!audio_cover_tick()&&schedule);
 assert(!audio_preview_art(true,&w,&h));finish();assert(audio_cover_tick());
 assert(audio_preview_art(true,&w,&h));
 return 0;
}
"""
def png(rgb):
 def chunk(typ,data): return struct.pack(">I",len(data))+typ+data+struct.pack(">I",zlib.crc32(typ+data))
 return b"\x89PNG\r\n\x1a\n"+chunk(b"IHDR",struct.pack(">IIBBBBB",2,2,8,2,0,0,0))+chunk(b"IDAT",zlib.compress((b"\0"+rgb*2)*2))+chunk(b"IEND",b"")
with tempfile.TemporaryDirectory() as tmp:
 d=Path(tmp)
 (d/"check.c").write_text(src,"utf8")
 for n,rgb in [("a",bytes([255,0,0])),("b",bytes([0,0,255]))]:
  (d/(n+".mp3")).write_bytes(b"fixture no embedded tags")
  (d/(n+".mp3.cover")).write_bytes(png(rgb))
 exe=d/("check.exe" if os.name=="nt" else "check")
 cmd=["cl","/nologo","/std:c11","/O2","/I"+str(root),"check.c"] if shutil.which("cl") else ["cc","-std=c11","-O2","-I",str(root),"check.c","-lm","-o",str(exe)]
 subprocess.run(cmd,cwd=d,check=True);subprocess.run([str(exe)],cwd=d,check=True)
print("Album worker: no stale same-path generation, track/preview separation, readiness, and revised preview identity.")
