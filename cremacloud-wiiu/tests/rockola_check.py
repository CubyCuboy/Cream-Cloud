"""Temporary SD Rockola keeps the library exactly as it was and never imports tracks."""
from pathlib import Path
import shutil, subprocess, tempfile, os
root=Path(__file__).resolve().parents[1]
a=(root/'audio.c').read_text(encoding='utf-8')
f=(root/'tests/music_picker_check.py').read_text(encoding='utf-8')
def part(s,b,e):
    i=s.index(b);return s[i:s.index(e,i)]
dirs=part(f,'#if defined(_WIN32)','#endif\ntypedef bool atomic_bool;')+'#endif\n'
state=part(a,'typedef struct {\n    bool active,paused,finished,ready,builtin;','static void audio_path')
backend=part(a,'static bool music_extension(','void audio_play(SoundCue')
stub=r'''
#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <fcntl.h>
#include <errno.h>
#include "cream_paths.h"
#include "audio.h"
#include "music_wav.h"
#include "music_cycle.h"
static MusicCycle music_cycle;
#include "rockola_rules.h"
#ifndef _WIN32
#include <unistd.h>
#endif
'''+dirs+r'''
#ifdef _WIN32
#define mkdir(p,m) _mkdir(p)
#define unlink _unlink
#define open(p,m,a) _open(p,(m)|_O_BINARY,a)
#define close _close
#define fdopen _fdopen
#else
int lstat(const char *,struct stat *);
FILE *fdopen(int,const char *);
#endif
#define CREAM_SYSTEM_MUSIC_CONTENT "system-test-content/"
#define CREAM_VIDEO_AUDIO 1
typedef bool atomic_bool;
typedef int pthread_t;
#define atomic_store(p,v) (*(p)=(v))
#define atomic_load(p) (*(p))
#define atomic_fetch_add(p,v) (*(p)+=(v))
#define atomic_uint unsigned
static int pthread_create(pthread_t *t,void *a,void *(*f)(void *),void *p){(void)t;(void)a;f(p);return 0;}
static int pthread_join(pthread_t t,void *p){(void)t;(void)p;return 0;}
typedef unsigned char Uint8;
typedef short Sint16;
typedef struct {unsigned sampleRate,channels;uint64_t totalPCMFrameCount;} drmp3;
#define DRMP3_UINT64_MAX UINT64_MAX
static uint64_t drmp3_get_pcm_frame_count(drmp3 *d){return d->totalPCMFrameCount;}
static drmp3 *decoder;
static FILE *music;
static MusicWav music_wav;
enum {MUSIC_BUFFER=32768};
static Uint8 music_buffer[MUSIC_BUFFER];
static Sint16 decoded[2048],music_left,music_right;
static unsigned music_rate,phase;
static size_t music_cursor,music_bytes,decoded_index,decoded_count;
static bool muted,music_silenced,repeat_track=true,music_finished,music_ready,video_focus;
static unsigned clip_mode;
static int device,levels[3]={100,100,100};
static char mount_path[192],selected_track[160],choices[32][160],choice_source[32][600];
static size_t choice_count,library_count;
static bool builtin_present,builtin_hidden;
typedef struct {char path[600];} CoverCache;
static CoverCache track_cover;
static void cover_select_track(const char *p){
    snprintf(track_cover.path,sizeof(track_cover.path),"%s",p?p:"");
}
static bool commit_track_with_cover(const char *src,const char *part,const char *dst,const atomic_bool *cancel){
    (void)src;if(*cancel){remove(part);return false;}return rename(part,dst)==0;
}
static FILE *open_builtin_music_at(char *source,size_t capacity);
static bool select_music(const char *,bool,bool);
static void save_playback_preferences(void);
static unsigned SDL_GetTicks(void){return 1234;}
static bool drmp3_init_file(drmp3 *d,const char *p,void *unused){
    (void)unused;FILE *f=fopen(p,"rb");if(!f)return false;
    bool ok=fgetc(f)=='M';fclose(f);d->sampleRate=48000;d->channels=2;d->totalPCMFrameCount=UINT64_MAX;return ok;
}
static size_t drmp3_read_pcm_frames_s16(drmp3 *d,size_t n,Sint16 *pcm){(void)d;(void)pcm;return n;}
static void drmp3_uninit(drmp3 *d){(void)d;}
static bool drmp3_seek_to_pcm_frame(drmp3 *d,unsigned frame){return d && frame==0;}
static void SDL_LockAudioDevice(int d){(void)d;}
static void SDL_UnlockAudioDevice(int d){(void)d;}
enum {SDL_INIT_AUDIO=0,AUDIO_S16SYS=0};
typedef struct {int freq,format,channels,samples;void *callback;} SDL_AudioSpec;
/* Sound preferences belong to the SFX subsystem; exercise its init boundary. */
static unsigned sound_pref_loads;
static void sound_prefs_load(void){++sound_pref_loads;}
static void *mix;
static int SDL_InitSubSystem(int s){(void)s;return 0;}
static int SDL_OpenAudioDevice(void *n,int m,SDL_AudioSpec *s,void *p,int f){
    (void)n;(void)m;(void)s;(void)p;(void)f;return 0;}
static void SDL_PauseAudioDevice(int d,int f){(void)d;(void)f;}
static bool music_convert_supported(MusicPickerKind k){return music_picker_converts(k);}
/* Existing music_convert_check.py tests the real FFmpeg converter. Here we
 * supply valid WAV output to exercise the new exclusive temporary-file path. */
static bool music_convert_output(FILE *in,FILE *out,MusicPickerKind k,const atomic_bool *cancel){
    (void)k;unsigned char buf[64];size_t n;
    while((n=fread(buf,1,sizeof(buf),in))>0)if(*cancel||fwrite(buf,1,n,out)!=n)return false;
    return feof(in) && !*cancel;
}
static void audio_path(char path[440],const char *file){
    snprintf(path,440,"%s" CREAM_CONFIG_DIR "/%s",mount_path,file);
}
'''+part(a,'static atomic_uint music_rendered_frames','\n#ifdef CREAM_MUSIC_PREFETCH')+state+backend+r'''
static void create(const char *path,char ch){FILE *f=fopen(path,"wb");assert(f);fputc(ch,f);assert(!fclose(f));}
static void wave(const char *path){
    const unsigned char b[]={'R','I','F','F',40,0,0,0,'W','A','V','E','f','m','t',' ',16,0,0,0,
        1,0,2,0,0xc0,0x5d,0,0,0,0x77,1,0,4,0,16,0,'d','a','t','a',4,0,0,0,1,2,3,4};
    FILE *f=fopen(path,"wb");assert(f);assert(fwrite(b,1,sizeof(b),f)==sizeof(b));assert(!fclose(f));
}
static size_t find(const char *name){
    for(size_t i=0;i<audio_rockola_count();++i)
        if(!strcmp(audio_rockola_name(i),name))return i;
    assert(0);return 0;
}
static bool exists(const char *path){struct stat st;return stat(path,&st)==0;}
static bool pref_is(const char *file,const char *expected){
    char path[440],line[180];audio_path(path,file);FILE *f=fopen(path,"r");assert(f);
    bool ok=fgets(line,sizeof(line),f) && !strcmp(line,expected);fclose(f);return ok;
}
int main(void){
    /* Shuffle is a permutation of eligible alternatives, never repeats a
       candidate and reaches all first slots over independent seeds. */
    unsigned seen_first=0;
    for(uint32_t seed=1;seed<=256;++seed){
        uint16_t slots[]={0,2,4,8,9};uint32_t state=seed*0x9e3779b9u;
        music_order_shuffle(slots,5,&state);unsigned seen=0;
        for(unsigned i=0;i<5;++i){assert(!(seen&(1u<<slots[i])));seen|=1u<<slots[i];}
        assert(seen==((1u<<0)|(1u<<2)|(1u<<4)|(1u<<8)|(1u<<9)));
        seen_first|=1u<<slots[0];
    }
    assert(seen_first==((1u<<0)|(1u<<2)|(1u<<4)|(1u<<8)|(1u<<9)));
    assert(!mkdir("fixture",0777));assert(!mkdir("fixture/wiiu",0777));assert(!mkdir("fixture/wiiu/apps",0777));
    assert(!mkdir("fixture/wiiu/apps/Cream_Cloud",0777));assert(!mkdir("fixture" CREAM_CONFIG_DIR,0777));
    assert(!mkdir("fixture" CREAM_CONFIG_DIR "/music",0777));assert(!mkdir("fixture/CreamCloud SD",0777));
    assert(!mkdir("fixture" CREAM_MEDIA_DIR,0777));
    const char *library="fixture" CREAM_CONFIG_DIR "/music/Library.mp3";
    create(library,'M');
    const char *first="fixture" CREAM_MEDIA_DIR "/A.wav";
    const char *second="fixture" CREAM_MEDIA_DIR "/B.opus";
    wave(first);wave(second);create("fixture" CREAM_MEDIA_DIR "/Wrong.mp3",'!');
    audio_init("fixture");assert(sound_pref_loads==1);
    assert(audio_list_tracks()==1 && !strcmp(audio_current(),"Library.mp3"));
    assert(audio_toggle_music());assert(audio_paused_music());
    assert(pref_is("music.cfg","-:Library.mp3\n"));
    drmp3 *keep=decoder;
    decoded_index=2;decoded_count=6;decoded[2]=12345;music_buffer[7]=42;
    music_cursor=7;music_bytes=10;phase=999;music_ready=true;music_left=321;
    assert(audio_picker_open()==3);
    assert(audio_rockola_select(find("A.wav")) && audio_picker_busy());
    assert(audio_picker_tick()==1 && audio_rockola_active() && audio_has_tracks());
    assert(!strcmp(audio_current(),"A.wav") && !audio_paused_music() && music && !decoder);
    assert(audio_list_tracks()==1 && !audio_library_current(0));
    assert(pref_is("music.cfg","-:Library.mp3\n"));
    audio_toggle_music_silence();audio_toggle_music_loop();assert(audio_toggle_music());
    assert(audio_music_silenced() && !audio_loop_music() && audio_paused_music());
    assert(audio_skip_track(1) && audio_picker_tick()==1 && !strcmp(audio_current(),"B.opus"));
    assert(rockola.owned[0] && exists(rockola.owned));
    char temporary[440];snprintf(temporary,sizeof(temporary),"%s",rockola.owned);
    assert(audio_rockola_select(find("Wrong.mp3")) && audio_picker_tick()==-1);
    assert(!strcmp(audio_current(),"B.opus") && exists(temporary));
    assert(audio_rockola_select(find("A.wav")));audio_picker_cancel();
    assert(audio_picker_tick()==-2 && !strcmp(audio_current(),"B.opus"));
    audio_rockola_stop();
    assert(!audio_rockola_active() && decoder==keep && audio_paused_music());
    assert(decoded_index==2 && decoded_count==6 && decoded[2]==12345 && music_buffer[7]==42);
    assert(music_cursor==7 && music_bytes==10 && phase==999 && music_ready && music_left==321);
    assert(audio_music_silenced() && !audio_loop_music() && !exists(temporary));
    assert(pref_is("music-playback.cfg","1 0 0\n"));
    assert(exists(first) && exists(second) && exists(library) && pref_is("music.cfg","-:Library.mp3\n"));
    /* The bounded last-conversion cache avoids a second full transcode. */
    assert(audio_rockola_select(find("B.opus")) && audio_picker_tick()==1);
    snprintf(temporary,sizeof(temporary),"%s",rockola.owned);
    assert(audio_rockola_select(find("A.wav")) && audio_picker_tick()==1);
    assert(exists(temporary) && !strcmp(temporary,recent_conversion.path));
    assert(audio_rockola_select(find("B.opus")) && picker_import.reused_conversion);
    assert(audio_picker_tick()==1 && !strcmp(rockola.owned,temporary));
    assert(!recent_conversion.path[0]);
    audio_rockola_stop();assert(!exists(temporary));
    assert(audio_library_remove("Library.mp3") && !audio_has_tracks());
    assert(audio_rockola_select(find("A.wav")) && audio_picker_tick()==1 && audio_has_tracks() && audio_toggle_music());
    assert(audio_rockola_active() && audio_paused_music());audio_rockola_stop();
    assert(!audio_has_tracks() && audio_paused_music() && pref_is("music.cfg","!\n"));
    assert(audio_rockola_select(find("B.opus")));
    snprintf(temporary,sizeof(temporary),"%s",picker_import.temporary_output);
    assert(exists(temporary));audio_rockola_stop();
    assert(audio_picker_tick()==-2 && !exists(temporary) && !audio_rockola_active());
    /* The system song remains independently selectable even after the library
     * entry has been hidden. Rules persist without modifying any audio. */
    const char *bundled="fixture" CREAM_CONFIG_DIR "/background.pcm";
    create(bundled,'C');
    audio_init("fixture");
    assert(builtin_present && audio_rockola_count()==audio_picker_count()+1);
    assert(audio_library_remove("") && !audio_has_tracks() && exists(bundled));
    const char *third="fixture" CREAM_MEDIA_DIR "/C.wav";wave(third);
    assert(audio_picker_open()==4 && audio_rockola_count()==5 && audio_rockola_is_builtin(0));
    assert(!strcmp(audio_rockola_name(0),CREAM_SYSTEM_DEFAULT_NAME));
    assert(audio_rockola_toggle_rule(0,AUDIO_ROCKOLA_FAVORITE));
    assert(audio_rockola_toggle_rule(0,AUDIO_ROCKOLA_EXCLUDED));
    assert(audio_rockola_flags(0)==3 && !audio_rockola_select(0));
    assert(audio_rockola_toggle_rule(find("A.wav"),AUDIO_ROCKOLA_FAVORITE));
    assert(audio_rockola_toggle_rule(find("B.opus"),AUDIO_ROCKOLA_EXCLUDED));
    assert(!audio_rockola_select(find("B.opus")));
    assert(audio_rockola_select(find("A.wav")) && audio_picker_tick()==1);
    music_finished=true;assert(audio_music_tick() && audio_picker_rockola_automatic());
    assert(audio_picker_tick()==1 && !strcmp(audio_current(),"C.wav"));
    assert(audio_rockola_toggle_rule(find("C.wav"),AUDIO_ROCKOLA_EXCLUDED));
    assert(!audio_rockola_active() && !audio_has_tracks()); /* exclusion stops the playing track */
    assert(audio_rockola_toggle_rule(0,AUDIO_ROCKOLA_EXCLUDED));
    assert(audio_rockola_flags(0)==AUDIO_ROCKOLA_FAVORITE && audio_rockola_select(0) && audio_picker_tick()==1);
    assert(audio_rockola_builtin_active() && !strcmp(audio_current(),CREAM_SYSTEM_DEFAULT_NAME) && audio_has_tracks());
    audio_rockola_stop();assert(!audio_has_tracks() && !audio_rockola_active());
    char rule_path[440];audio_path(rule_path,"rockola-rules.cfg");
    rockola_rules.count=0;rockola_rules_load(&rockola_rules,rule_path);
    assert(audio_rockola_flags(0)==AUDIO_ROCKOLA_FAVORITE);
    assert(audio_rockola_flags(find("A.wav"))==AUDIO_ROCKOLA_FAVORITE);
    assert(audio_rockola_flags(find("B.opus"))==AUDIO_ROCKOLA_EXCLUDED);
    assert(audio_rockola_flags(find("C.wav"))==AUDIO_ROCKOLA_EXCLUDED);
    assert(!mkdir("fixture" CREAM_MEDIA_DIR "/Other",0777));wave("fixture" CREAM_MEDIA_DIR "/Other/A.wav");
    audio_picker_open();assert(audio_rockola_enter(find("Other")) && audio_rockola_count()==2);
    assert(audio_rockola_is_builtin(0) && audio_rockola_flags(find("A.wav"))==0);
    assert(audio_picker_go_up() && audio_rockola_flags(find("A.wav"))==AUDIO_ROCKOLA_FAVORITE);
    assert(!rockola_rules_toggle(&rockola_rules,"missing/place.cfg","/music/Test.wav",AUDIO_ROCKOLA_FAVORITE));
    assert(!rockola_rule_flags(&rockola_rules,"/music/Test.wav"));
    assert(!rockola_id_valid("/../secret") && !rockola_id_valid("/sd//track.wav") && !rockola_id_valid("bad"));
    assert(exists(first) && exists(second) && exists(third) && exists(bundled));
    mkdir("system-test-content",0777);create("system-test-content/puzzle-loops-01.mp3",'M');
    discover_system_music();size_t bundled_id=find("Tide Clock");
    assert(audio_rockola_is_builtin(bundled_id) && audio_rockola_select(bundled_id));
    assert(audio_picker_rockola_pending());
    assert(audio_picker_tick()==1 && !strcmp(audio_current(),"Tide Clock"));
    assert(!audio_picker_rockola_pending());
    audio_list_tracks();assert(audio_library_current(0));
    assert(pref_is("music.cfg","@system:puzzle-loops-01\n"));
    /* After handing control back to Sonido, choosing the already-playing
     * system song is not a restart; playback/loop state remains shared. */
    drmp3 *playing=decoder;phase=777;decoded_index=2;
    assert(audio_library_select(0) && decoder==playing && phase==777 && decoded_index==2);
    assert(audio_loop_music()==false && audio_music_silenced());
    audio_toggle_music_loop();assert(audio_loop_music() && pref_is("music-playback.cfg","1 1 0\n"));
    assert(audio_rockola_toggle_rule(bundled_id,AUDIO_ROCKOLA_FAVORITE));
    assert(rockola_rule_flags(&rockola_rules,"@system:puzzle-loops-01")==AUDIO_ROCKOLA_FAVORITE);
    create("system-test-content/puzzle-loops-02.mp3",'M');discover_system_music();
    music_finished=true;
    assert(!audio_music_tick()); /* continuous repeat never auto-advances */
    audio_toggle_music_loop();
    assert(audio_music_tick() && audio_picker_rockola_pending());
    assert(audio_picker_tick()==1 && !strcmp(audio_current(),"Quiet Library"));
    assert(audio_music_order()==MUSIC_ORDER_SEQUENTIAL);
    assert(pref_is("music.cfg","@system:puzzle-loops-02\n"));
    assert(!audio_loop_music() && audio_music_silenced());
    audio_rockola_stop();
    /* Menu and Rest keep independent decoders, position and pause. */
    assert(audio_set_music("@system:puzzle-loops-01",false));
    assert(audio_toggle_music());assert(audio_paused_music());
    drmp3 *menu=decoder;phase=995;decoded_index=5;
    assert(audio_cycle_music_order(1)&&audio_music_order()==MUSIC_ORDER_SHUFFLE);
    audio_rest_mode(true);assert(decoder!=menu && audio_paused_music());
    assert(audio_music_order()==MUSIC_ORDER_SEQUENTIAL);
    assert(audio_cycle_music_order(-1)&&audio_music_order()==MUSIC_ORDER_MANUAL);
    assert(audio_rockola_select(find("A.wav")));assert(audio_picker_tick()==1);
    FILE *rest=music;phase=197;music_cursor=3;
    assert(!audio_paused_music());
    music_finished=true;assert(!audio_music_tick() && !audio_picker_busy());
    music_finished=false;
    audio_rest_mode(false);assert(decoder==menu && phase==995 && decoded_index==5 && audio_paused_music());
    assert(audio_music_order()==MUSIC_ORDER_SHUFFLE);
    audio_rest_mode(true);assert(audio_music_order()==MUSIC_ORDER_MANUAL);
    assert(music==rest && phase==197 && music_cursor==3 && !audio_paused_music());
    assert(audio_toggle_music());assert(audio_paused_music());
    audio_rest_mode(false);assert(decoder==menu && audio_paused_music());
    audio_toggle_shared_playback();assert(audio_shared_playback());
    audio_rest_mode(true);assert(decoder==menu && !music_session && audio_music_order()==MUSIC_ORDER_SHUFFLE);
    assert(pref_is("music-order.cfg","1 2\n"));
    audio_rest_mode(false);assert(decoder==menu && pref_is("music-playback.cfg","1 0 1\n"));
    free(picker_entries);
    return 0;
}
'''
with tempfile.TemporaryDirectory() as d:
    d=Path(d);(d/'check.c').write_text(stub,encoding='utf-8')
    exe='check.exe' if os.name=='nt' else 'check'
    cmd=['cl','/nologo','/std:c11','/utf-8',f'/I{root}','check.c'] if shutil.which('cl') else ['cc','-std=c11','-I',str(root),'check.c','-o',exe]
    subprocess.run(cmd,cwd=d,check=True)
    subprocess.run([str(d/exe)],cwd=d,check=True)
print("Rockola: direct SD playback, temporary conversion ownership, cancellation, exact restoration, system track, persistent independent favorites/exclusions, raw SD EOF, manual/shared mode, shuffle permutation and empty library passed.")
