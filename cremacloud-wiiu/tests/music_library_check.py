"""Drive the shared Wii U music library on a synthetic host SD, never real files."""
from pathlib import Path
from locale_fixture import tx, spanish_c, EN
import os
import shutil
import subprocess
import tempfile

root=Path(__file__).resolve().parents[1]
audio=(root/"audio.c").read_text(encoding="utf8")
ui=(root/"ui.c").read_text(encoding="utf8")
main=(root/"main.c").read_text(encoding="utf8")
picker=(root/"tests/music_picker_check.py").read_text(encoding="utf8")
def part(source,a,b):
    start=source.index(a)
    return source[start:source.index(b,start)]
dirs=part(picker,"#if defined(_WIN32)","static void audio_path(")
# The existing host picker fixture also supplies its root-path variables.
dirs=dirs[:dirs.index("static char mount_path")] if "static char mount_path" in dirs else dirs
assert "opendir" in dirs
library=part(audio,"static bool music_extension(","static bool music_valid(")
library+=part(audio,"const char *audio_current(void)","void audio_play(SoundCue")
touch=part(ui,"static const Rect library_back","static Rect music_pick_row")
router_end="            buttons=0;hit=UI_NONE;\n        }"
router=part(main,"        if(view.settings_open && view.settings_page==4 && !view.cache_page",router_end)+router_end
assert "return sound_control_enabled((size_t)i)?i:UI_NONE;" in ui
assert "audio_has_tracks()" in main and "audio_has_tracks()" in ui
assert "bool allowed=sound_control_enabled(i),focus=view->settings_selected==i&&allowed;" in ui
assert "return (i>=4&&i!=8)||(audio_has_tracks()&&audio_music_output_available());" in ui
source=r"""
#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <errno.h>
#ifndef _WIN32
#include <unistd.h>
#endif
#include "cream_paths.h"
#include "rockola_rules.h"
#include "music_cycle.h"
#include "music_order.h"
MusicOrder audio_music_order(void);
bool audio_set_music_order(MusicOrder);
static MusicCycle music_cycle;
""" + dirs + r"""
#ifndef _WIN32
#include <strings.h>
#endif
#define atomic_store(p,v) (*(p)=(v))
#define atomic_load(p) (*(p))
#define atomic_fetch_add(p,v) (*(p)+=(v))
#define atomic_uint unsigned
#define atomic_bool bool
#define CREAM_SYSTEM_MUSIC_CONTENT "system-test-content/"
typedef struct {unsigned sampleRate;uint64_t totalPCMFrameCount;} drmp3;
#define DRMP3_UINT64_MAX UINT64_MAX
static uint64_t drmp3_get_pcm_frame_count(drmp3 *d){return d->totalPCMFrameCount;}
typedef struct {unsigned rate,channels;long start,end;} MusicWav;
static drmp3 *decoder;
static FILE *music;
static MusicWav music_wav;
static unsigned music_rate,music_cursor,music_bytes,decoded_index,decoded_count,phase;
static int music_left,music_right,device,levels[3];
static bool muted,music_silenced,repeat_track=true,music_finished,music_ready,video_focus;
static unsigned clip_mode;
static char mount_path[192],selected_track[160],choices[32][160],choice_source[32][600];
static size_t choice_count,library_count;
static bool builtin_present,builtin_hidden;
static bool select_music(const char *,bool,bool);
bool audio_set_music(const char *,bool);
bool audio_paused_music(void);
bool audio_toggle_music(void);
static struct {bool active,builtin;char name[160],entry[256];} rockola;
static RockolaRules rockola_rules;
static unsigned music_session;static bool shared_playback;
static MusicOrder play_order[2];static uint32_t play_order_random;static bool auto_advance_tried;
static bool audio_rockola_active(void){return rockola.active;}
static void audio_rockola_stop(void){rockola.active=false;}
static bool rockola_skip(int direction){(void)direction;return false;}
static size_t rockola_systems(void){return 0;}
static int rockola_song(size_t i){(void)i;return -1;}
static unsigned audio_rockola_flags(size_t i){(void)i;return 0;}
static bool rockola_start_builtin(size_t i){(void)i;return false;}
enum {AUDIO_ROCKOLA_EXCLUDED=2};
static bool audio_picker_busy(void){return false;}
static unsigned SDL_GetTicks(void){return 1000;}
static void audio_path(char path[440],const char *file) {
    snprintf(path,440,"%s" CREAM_CONFIG_DIR "/%s",mount_path,file);
}
static bool music_wav_open(FILE *f,MusicWav *out) {
    if(fgetc(f)!='W')return false;
    *out=(MusicWav){48000,2,0};return true;
}
static bool drmp3_init_file(drmp3 *d,const char *path,void *unused) {
    (void)unused;FILE *f=fopen(path,"rb");
    if(!f)return false;
    bool result=fgetc(f)=='M';fclose(f);d->sampleRate=48000;d->totalPCMFrameCount=UINT64_MAX;return result;
}
static void drmp3_uninit(drmp3 *d){(void)d;}
static bool drmp3_seek_to_pcm_frame(drmp3 *d,unsigned frame){return d && frame==0;}
static void SDL_LockAudioDevice(int d){(void)d;}
static void SDL_UnlockAudioDevice(int d){(void)d;}
static void cover_select_track(const char *path){(void)path;}
enum {SDL_INIT_AUDIO=0,AUDIO_S16SYS=0};
typedef struct {int freq,format,channels,samples;void *callback;} SDL_AudioSpec;
/* Sound preferences belong to the SFX subsystem; exercise its init boundary. */
static unsigned sound_pref_loads;
static void sound_prefs_load(void){++sound_pref_loads;}
static void *mix;
static int SDL_InitSubSystem(int s){(void)s;return 0;}
static int SDL_OpenAudioDevice(void *n,int m,SDL_AudioSpec *s,void *p,int f){
    (void)n;(void)m;(void)s;(void)p;(void)f;return 0;
}
static void SDL_PauseAudioDevice(int d,int f){(void)d;(void)f;}
#if defined(_WIN32)
#define mkdir(p,m) _mkdir(p)
#define unlink _unlink
#endif
""" + part(audio,"static atomic_uint music_rendered_frames","\n#ifdef CREAM_MUSIC_PREFETCH") + library + r"""
typedef struct {int x,y,w,h;} Rect;
typedef struct {
    bool settings_open,cache_page,queue_open,offer_open,delete_dialog,music_remove;
    size_t settings_selected,music_count;
    unsigned settings_page;
    char music_remove_id[160],settings_notice[160];
} UiView;
enum {ROWS_SHOWN=4,UI_NONE=-1,UI_QUEUE=-2,UI_BACK=-3,UI_MUSIC_REMOVE=-209,
      UI_MUSIC_REMOVE_ACCEPT=-210,UI_MUSIC_REMOVE_CANCEL=-211,UI_MUSIC_ADD=-212,UI_MUSIC_RESTORE=-629};
enum {VPAD_BUTTON_A=1,VPAD_BUTTON_B=2,VPAD_BUTTON_X=4,VPAD_BUTTON_Y=8,
      VPAD_BUTTON_UP=16,VPAD_BUTTON_DOWN=32,VPAD_BUTTON_L=64};
enum {SOUND_BACK,SOUND_ACCEPT,SOUND_ERROR,SOUND_OPEN,SOUND_MOVE};
static bool contains(Rect r,int x,int y){return x>=r.x && x<r.x+r.w && y>=r.y && y<r.y+r.h;}
static void audio_play(int c){(void)c;}
static void audio_scroll_step(bool h,int d){(void)h;(void)d;}
static void audio_picker_open(void){}
""" + touch + "\nstatic void input(UiView *model,int hit,uint32_t buttons){\nUiView view=*model;bool dirty=false;\n" + router + r"""
*model=view;(void)dirty;
}
static void write_byte(const char *file,char value) {
    FILE *f=fopen(file,"wb");assert(f);assert(fputc(value,f)==value);assert(fclose(f)==0);
}
static bool exists(const char *file){struct stat st;return stat(file,&st)==0;}
int main(void) {
    const char *mount="fixture";
    assert(mkdir(mount,0777)==0);
    assert(mkdir("fixture/wiiu",0777)==0);
    assert(mkdir("fixture/wiiu/apps",0777)==0);
    assert(mkdir("fixture/wiiu/apps/Cream_Cloud",0777)==0);
    assert(mkdir("fixture" CREAM_CONFIG_DIR,0777)==0);
    assert(mkdir("fixture" CREAM_CONFIG_DIR "/music",0777)==0);
    const char *included="fixture" CREAM_CONFIG_DIR "/background.pcm";
    const char *marker="fixture" CREAM_CONFIG_DIR "/music-builtin.disabled";
    const char *copy="fixture" CREAM_CONFIG_DIR "/music/Travel.mp3";
    const char *original="fixture/Travel.mp3";
    write_byte(included,'C');write_byte(copy,'M');write_byte(original,'M');
    audio_init(mount);assert(sound_pref_loads==1);
    assert(audio_has_tracks() && audio_list_tracks()==2);
    assert(audio_library_builtin(0) && audio_library_current(0));
    assert(!strcmp(audio_library_name(0),CREAM_SYSTEM_DEFAULT_NAME) && !strcmp(audio_current(),CREAM_SYSTEM_DEFAULT_NAME));
    assert(audio_skip_track(1) && !strcmp(audio_current(),"Travel.mp3") && audio_library_current(1));
    UiView v={.settings_open=true,.settings_page=4,.music_count=audio_list_tracks()};
    int click=music_library_touch(&v,library_remove.x+2,library_remove.y+2);
    assert(click==UI_MUSIC_REMOVE);
    input(&v,click,0);
    assert(v.music_remove && !exists(marker) && !v.music_remove_id[0]);
    assert(music_library_touch(&v,library_add.x+1,library_add.y+1)==UI_NONE);
    input(&v,UI_NONE,VPAD_BUTTON_B);assert(!v.music_remove && !exists(marker));
    input(&v,UI_NONE,VPAD_BUTTON_X);assert(v.music_remove);
    click=music_library_touch(&v,library_accept.x+2,library_accept.y+2);
    input(&v,click,0);
    assert(exists(marker) && exists(included) && !v.music_remove && v.music_count==1);
    assert(!audio_library_builtin(0) && audio_library_current(0));
    assert(!audio_library_remove("../Travel.mp3") && !audio_library_remove("fixture/Travel.mp3"));
    input(&v,UI_NONE,VPAD_BUTTON_X);
    assert(exists(copy) && exists(original) && v.music_remove);
    input(&v,UI_NONE,VPAD_BUTTON_A);
    assert(!exists(copy) && exists(original) && !audio_has_tracks() && v.music_count==0);
    assert(!*audio_current() && audio_paused_music());
    assert(!audio_toggle_music() && !audio_skip_track(1));
    bool old_repeat=audio_loop_music(),old_silent=audio_music_silenced();
    audio_toggle_music_loop();audio_toggle_music_silence();
    assert(audio_loop_music()==old_repeat && audio_music_silenced()==old_silent);
    assert(music_library_touch(&v,library_remove.x+2,library_remove.y+2)==UI_NONE);
    assert(music_library_touch(&v,library_add.x+2,library_add.y+2)==UI_MUSIC_ADD);
    builtin_hidden=false;builtin_present=false;memset(mount_path,0,sizeof(mount_path));
    audio_init(mount); /* Simulated restart must not restore bundled music. */
    assert(!audio_has_tracks() && !*audio_current() && exists(included));
    write_byte(copy,'M');
    assert(audio_list_tracks()==1 && audio_toggle_music() && !strcmp(audio_current(),"Travel.mp3"));
    mkdir("system-test-content",0777);
    const char *installed="system-test-content/saucer-lane-01.mp3";
    write_byte(installed,'M');discover_system_music();
    assert(audio_list_tracks()==2 && audio_library_builtin(0));
    assert(!strcmp(audio_library_name(0),"Morning Pour") && audio_library_select(0));
    assert(!strcmp(audio_current(),"Morning Pour"));
    assert(audio_library_remove("@system:saucer-lane-01") && exists(installed) && audio_has_hidden_system_music());
    discover_system_music();assert(audio_list_tracks()==1 && !audio_library_builtin(0));
    assert(!audio_library_remove("@system:../../escape"));
    assert(audio_restore_system_music() && audio_list_tracks()==3 && !audio_has_hidden_system_music());
    repeat_track=false;muted=false;music_finished=true;auto_advance_tried=false;
    assert(audio_music_order()==MUSIC_ORDER_SEQUENTIAL);
    assert(audio_cycle_music_order(1)&&audio_music_order()==MUSIC_ORDER_SHUFFLE);
    assert(audio_cycle_music_order(1)&&audio_music_order()==MUSIC_ORDER_MANUAL);
    assert(!audio_music_tick() && music_finished);
    assert(audio_cycle_music_order(1)&&audio_music_order()==MUSIC_ORDER_SEQUENTIAL);
    assert(audio_music_tick()&&!music_finished);
    char previous[160];snprintf(previous,sizeof(previous),"%s",selected_track);
    assert(audio_cycle_music_order(1)&&audio_music_order()==MUSIC_ORDER_SHUFFLE);
    music_finished=true;assert(audio_music_tick()&&!music_finished&&!music_same_system(previous,selected_track));
    select_music(NULL,true,false);
    shared_playback=true;
    assert(audio_now_playing_enabled());assert(audio_set_now_playing_enabled(false)&&shared_playback);
    now_playing_enabled=true;now_playing_load();assert(!audio_now_playing_enabled()&&shared_playback);
    shared_playback=false;
    assert(audio_set_now_playing_enabled(true));now_playing_enabled=false;now_playing_load();assert(audio_now_playing_enabled()&&!shared_playback);
    return 0;
}
"""
with tempfile.TemporaryDirectory() as temp:
    sc_fn=next(l for l in (root/'scroll_viewport.inc').read_text(encoding='utf8').splitlines() if l.startswith('static size_t sc_index('))
    src=source.replace('#include <stdio.h>', '#include <stdio.h>\nstatic int sc_hit; static size_t sc_hit_first;\n'+sc_fn)
    path=Path(temp);(path/"check.c").write_text(spanish_c(src),encoding="utf8")
    name="check.exe" if os.name=="nt" else "check"
    cmd=["cl","/nologo","/std:c11","/utf-8",f"/I{root}","check.c"] if shutil.which("cl") else [
        "cc","-std=c11","-I",str(root),"check.c","-o",name]
    subprocess.run(cmd,cwd=path,check=True)
    subprocess.run([str(path/name)],cwd=path,check=True)
print("Shared library: bundled persistence, safe confirmed removal, empty disable and re-import passed.")
