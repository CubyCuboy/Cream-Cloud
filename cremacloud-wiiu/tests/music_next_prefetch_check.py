"""Real next-track planning/promotion; synthetic source handles only."""
from pathlib import Path
import os,shutil,subprocess,tempfile
root=Path(__file__).resolve().parents[1]
a=(root/'audio.c').read_text('utf8')
u=(root/'ui.c').read_text('utf8')
def part(b,e):
 i=a.index(b);return a[i:a.index(e,i+len(b))]
rock=part('static size_t rockola_candidates(','static bool rockola_skip(')
lib=part('static size_t library_candidates(','#ifdef __WIIU__\n/* A queued')
state=part('typedef struct {\n    bool valid,worker_live,ready,failed,is_rockola','static bool next_music_convert(')
plan=part('static bool next_music_matches(','/* Transfer the exact pre-opened')
publish=part('static int next_music_publish_library(','#else\nbool audio_next_music_waiting')
cover=part('static bool cover_take_next(void){','\n#endif\nstatic void cover_select_track')
assert 'NEXT_MUSIC_PREFETCH_MS=12000' in state
assert 'const size_t index=candidates[0]' in plan
assert 'pthread_mutex_trylock(&music_source_lock)' in publish
assert 'audio_picker_busy()' in plan and 'music_order_auto(audio_music_order(),repeat_track)' in plan
assert 'next_music_publish()' in a and 'if(result==0)return false;' in a
assert 'audio_music_art_pending()' in u and 'music_pending_dots' in u
assert 'music_convert_preview_output(in,out,kind,&picker_import.cancel)' in a
code=r"""
#include <assert.h>
#include <stdio.h>
#include <stdint.h>
#include <stdbool.h>
#include <string.h>
#include <stdlib.h>
#include "music_picker.h"
#include "music_order.h"
#include "music_wav.h"
#include "music_cycle.h"
typedef bool atomic_bool;
#define atomic_store(p,v) (*(p)=(v))
#define atomic_load(p) (*(p))
#define atomic_load_explicit(p,v) (*(p))
typedef int pthread_t;
typedef short Sint16;
typedef struct{unsigned sampleRate;} drmp3;
enum{ROCKOLA_ID_MAX=880,MUSIC_PICK_LIMIT=12,SYSTEM_SONG_COUNT=2,AUDIO_ROCKOLA_EXCLUDED=2};
static struct{bool active,builtin;char folder[640],entry[256];} rockola;
static struct{char id[32],path[80];}system_songs[2];
static struct{char name[256];MusicPickerKind kind;}picker_entries[3]={{"A.wav",MUSIC_PICK_WAV},{"B.wav",MUSIC_PICK_WAV},{"C.wav",MUSIC_PICK_WAV}};
static char picker_folder[640]="/songs",mount_path[100]="/sd",selected_track[160]="A";
static size_t picker_count=3,library_count=3;
static unsigned revision=1,music_session,library_generation=1,picker_generation=1,rules_generation=1,play_order_random=0x12345678;
static unsigned close_count,worker_count,join_count,cover_count,save_count;
static uint32_t at=87000,duration=100000;
static bool repeat_track,muted,effect_audition,video_focus,clip_mode,music_finished,auto_advance_tried,music_ready;
static unsigned order=MUSIC_ORDER_SEQUENTIAL;
static FILE *music;static drmp3 *decoder;
static MusicWav music_wav;static MusicCycle music_cycle;
static unsigned music_rate,music_cursor,music_bytes,decoded_index,decoded_count,phase;
static Sint16 music_left,music_right,decoded[2048];
static int device;
static struct{FILE *prepared_file;drmp3 *prepared_mp3;MusicWav prepared_wav;uint32_t prepared_duration;
 Sint16 warm[2048];size_t warm_count;uint64_t source_length;int64_t source_mtime;
 char source[880],name[160],folder[640],entry[256],builtin_cover_source[880],temporary_output[440];
 MusicPickerKind kind;bool temporary,builtin,automatic,joined,reused_conversion,cancel,done,active;int result;} picker_import;
typedef struct {unsigned value;} AlbumPlanes;
typedef struct {AlbumPlanes *planes;char path[880];uint64_t identity;unsigned serial;int tags;
 unsigned width,height,small_w,small_h,player_w,player_h,toast_w,toast_h;bool loaded,requested;} CoverCache;
static AlbumPlanes p1={1},p2={2};static CoverCache track_cover={.planes=&p1},next_cover={.planes=&p2};
static unsigned cover_promote_serial,cover_token;
static bool cover_accept_prepared;
static void cover_set_identity(CoverCache *c,const char *p,uint64_t tok,int64_t modified){
 (void)modified;snprintf(c->path,sizeof c->path,"%s",p?p:"");c->identity=tok;c->serial++;c->loaded=false;c->requested=*c->path!=0;
}
static void cover_request_next(const char *p){cover_count++;cover_set_identity(&next_cover,p,++cover_token,0);}
static void cover_cancel_next(void){cover_set_identity(&next_cover,NULL,0,0);}
"""+cover+r"""
static void cover_select_track(const char *path){
 snprintf(track_cover.path,sizeof track_cover.path,"%s",path);track_cover.serial++;
 if(cover_accept_prepared)(void)cover_take_next();cover_accept_prepared=false;
}
static unsigned audio_music_revision(void){return revision;}
static MusicOrder audio_music_order(void){return (MusicOrder)order;}
static bool audio_music_timeline(uint32_t *p,uint32_t *d){*p=at;*d=duration;return duration>0;}
static bool audio_picker_busy(void){return picker_import.active;}
static size_t audio_rockola_count(void){return picker_count;}
static size_t rockola_systems(void){return 0;}
static int rockola_song(size_t n){(void)n;return -1;}
static bool audio_rockola_is_builtin(size_t i){(void)i;return false;}
static size_t rockola_picker_index(size_t i){return i;}
static MusicPickerKind audio_rockola_kind(size_t i){return picker_entries[i].kind;}
static unsigned flags[3];
static unsigned audio_rockola_flags(size_t i){return flags[i];}
static const char *audio_rockola_name(size_t i){return picker_entries[i].name;}
static bool rockola_entry_id(size_t i,char *id){return music_picker_path(id,ROCKOLA_ID_MAX,picker_folder,picker_entries[i].name);}
static const char *audio_library_id(size_t i){static const char *ids[]={"A","B","C"};return i<3?ids[i]:NULL;}
static bool audio_library_current(size_t i){return !strcmp(audio_library_id(i),selected_track);}
static bool music_same_system(const char *a,const char *b){return !strcmp(a,b);}
static int system_song_index(const char *id){(void)id;return -1;}
static bool library_path(const char *id,char *p){snprintf(p,440,"/library/%s.wav",id);return true;}
static bool music_extension(const char *id,bool *w){(void)id;*w=true;return true;}
static bool music_new_system(const char*id){(void)id;return false;}
static void SDL_LockAudioDevice(int d){(void)d;}
static void SDL_UnlockAudioDevice(int d){(void)d;}
static void music_timeline_new(uint32_t ms){duration=ms;revision++;}
static void save_music_preference(void){save_count++;}
static void close_track(FILE*f,drmp3*m){if(f||m)close_count++;}
static int pthread_create(pthread_t*t,void*x,void*(*f)(void*),void*p){(void)x;(void)f;(void)p;*t=1;worker_count++;return 0;}
static int pthread_join(pthread_t t,void *p){(void)p;assert(t==1);join_count++;return 0;}
"""+rock+lib+state+r"""
static void *next_music_worker(void*p){(void)p;return NULL;} /* deterministic scheduling spy; no audio decoded */
"""+plan+publish+r"""
static void done(void){
 queued_next.file=(FILE*)1;queued_next.duration=123000;queued_next.warm_count=2;
 queued_next.warm[0]=queued_next.warm[1]=0; /* fixture silence, not audio generation */
 snprintf(queued_next.cover_source,sizeof queued_next.cover_source,"%s",queued_next.source);
 queued_next.done=true;next_cover.loaded=true;next_cover.width=220;next_cover.tags=7;
 next_music_poll();
 assert(queued_next.ready&&!queued_next.worker_live);
}
static void reset(void){
 memset(&queued_next,0,sizeof queued_next);memset(&picker_import,0,sizeof picker_import);
 next_attempted=false;revision++;music_session=0;order=MUSIC_ORDER_SEQUENTIAL;repeat_track=false;
 muted=video_focus=clip_mode=effect_audition=music_finished=auto_advance_tried=false;
 rockola.active=rockola.builtin=false;duration=100000;at=88000;strcpy(selected_track,"A");strcpy(picker_folder,"/songs");
 memset(flags,0,sizeof flags);
}
int main(void){
 reset();at=87000;next_music_poll();assert(!queued_next.valid);
 at=88000;next_music_poll();assert(queued_next.worker_live&&!strcmp(queued_next.id,"B")&&!strcmp(next_cover.path,"/library/B.wav"));
 unsigned w=worker_count;next_music_poll();assert(worker_count==w&&!strcmp(queued_next.id,"B"));
 music_finished=true;assert(audio_next_music_waiting()&&next_music_publish()==0);
 AlbumPlanes *prepared=next_cover.planes;done();assert(!audio_next_music_waiting()&&next_music_publish()==1);
 assert(!strcmp(selected_track,"B")&&music==(FILE*)1&&duration==123000&&decoded_count==2&&save_count==1);
 assert(track_cover.loaded&&track_cover.planes==prepared&&track_cover.tags==7);
 reset();order=MUSIC_ORDER_SHUFFLE;uint32_t expected_rng=play_order_random;
 uint16_t seq[]={1,2};music_order_shuffle(seq,2,&expected_rng);next_music_poll();
 assert(!strcmp(queued_next.id,audio_library_id(seq[0]))&&play_order_random==expected_rng);
 next_music_poll();assert(play_order_random==expected_rng);
 order=MUSIC_ORDER_MANUAL;next_music_poll();assert(!queued_next.valid&&queued_next.cancel);
 queued_next.done=true;next_music_poll();assert(!queued_next.worker_live);
 reset();repeat_track=true;next_music_poll();assert(!queued_next.valid);
 repeat_track=false;next_music_poll();assert(queued_next.valid);
 at=10000;next_music_poll();assert(!queued_next.valid&&queued_next.cancel);
 queued_next.done=true;next_music_poll();assert(!queued_next.worker_live);
 reset();rockola.active=true;strcpy(rockola.entry,"A.wav");strcpy(rockola.folder,"/songs");
 flags[2]=AUDIO_ROCKOLA_EXCLUDED;next_music_poll();assert(queued_next.valid&&!strcmp(queued_next.entry,"B.wav")&&!strcmp(queued_next.source,"/sd/songs/B.wav"));
 done();assert(next_music_publish()==1&&picker_import.active&&picker_import.joined&&picker_import.automatic);
 assert(picker_import.prepared_file==(FILE*)1&&picker_import.prepared_duration==123000&&!strcmp(picker_import.entry,"B.wav"));
 reset();rockola.active=true;strcpy(rockola.folder,"/songs");strcpy(picker_folder,"/different");next_music_poll();assert(!queued_next.valid);
 // A stale cover from any different source is never promoted.
 cover_request_next("/wrong");next_cover.loaded=true;
 strcpy(track_cover.path,"/right");AlbumPlanes *old=track_cover.planes;assert(!cover_take_next()&&track_cover.planes==old);
 puts("Queued music: true 12s window, sequential/shuffle identity reserved once, manual/repeat/seek cancellation, playing-folder fence, warmed decoder/cover handoff, wait and no wrong artwork.");
}
"""
with tempfile.TemporaryDirectory() as d:
 p=Path(d);(p/'check.c').write_text(code,'utf8')
 exe='check.exe' if os.name=='nt' else 'check'
 cmd=['cl','/nologo','/std:c11','/O2','/utf-8','/I'+str(root),'check.c'] if shutil.which('cl') else ['cc','-O2','-std=c11','-I'+str(root),'check.c','-o',exe]
 subprocess.run(cmd,cwd=p,check=True);subprocess.run([str(p/exe)],cwd=p,check=True)
