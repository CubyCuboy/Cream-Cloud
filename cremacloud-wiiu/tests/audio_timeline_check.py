"""Actual duration metadata, async seek worker and pointer slider ownership (no playback/device I/O)."""
from pathlib import Path
import os, shutil, subprocess, tempfile
root=Path(__file__).resolve().parents[1]
a=(root/'audio.c').read_text('utf8'); m=(root/'main.c').read_text('utf8')
def cut(s,start,end):
    i=s.index(start);return s[i:s.index(end,i)]
metadata=cut(a,'static atomic_uint music_rendered_frames','\n#ifdef CREAM_MUSIC_PREFETCH')
public=cut(a,'bool audio_music_timeline(','typedef struct { uint32_t big')
seek=cut(a,'static bool music_seek_locked(','static unsigned music_fill_locked(')
source=r'''
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdbool.h>
#include <stdatomic.h>
#include "music_wav.h"
#include "music_cycle.h"
#include "music_prefetch.h"
#define DR_MP3_IMPLEMENTATION
#include "dr_mp3.h"
static FILE *music;static drmp3 *decoder;static MusicWav music_wav;static MusicCycle music_cycle;
static unsigned music_rate;static bool repeat_track,music_worker_running=true;static atomic_bool music_finished,music_restart_requested,music_callback_reset;
static unsigned music_cursor,music_bytes,decoded_index,decoded_count,phase;static bool music_ready;static int music_left,music_right;
static MusicPrefetch music_prefetch;static unsigned recovery;static int device;
static void SDL_LockAudioDevice(int d){(void)d;}static void SDL_UnlockAudioDevice(int d){(void)d;}
static void music_reset_recovery(void){++recovery;}
#define CREAM_MUSIC_PREFETCH 1
'''+metadata+public+seek+r'''
int main(void){
  music=tmpfile();assert(music);unsigned char empty[960]={0};
  for(unsigned i=0;i<400;++i)assert(fwrite(empty,1,sizeof(empty),music)==sizeof(empty));
  assert(!fseek(music,0,SEEK_SET));music_rate=24000;
  uint32_t len=music_exact_ms(music,NULL,(MusicWav){0},music_rate);assert(len==4000&&ftell(music)==0);
  music_timeline_new(len);assert(audio_music_revision()==1);uint32_t now,total;
  assert(audio_music_timeline(&now,&total)&&now==0&&total==4000);
  atomic_store(&music_rendered_frames,48000);assert(audio_music_timeline(&now,&total)&&now==1000&&total==4000);
  assert(audio_music_seek(2000)&&atomic_exchange(&music_seek_request,0)==2001);
  assert(music_seek_locked(2000)&&ftell(music)==192000&&recovery==1&&atomic_load(&music_callback_reset));
  assert(audio_music_timeline(&now,&total)&&now==2000&&total==4000&&audio_music_revision()==1);
  music_cycle.system=true;assert(music_seek_locked(7000)&&ftell(music)==288000&&music_cycle.completed==1&&music_cycle.position==72000);
  assert(audio_music_timeline(&now,&total)&&now==7000&&total==12000);
  repeat_track=true;assert(audio_music_timeline(&now,&total)&&now==3000&&total==4000);
  fclose(music);music=NULL;
  drmp3 allocated;decoder=&allocated;
  assert(drmp3_init_file(decoder,TRACK,NULL));music_rate=decoder->sampleRate;
  uint32_t song=music_exact_ms(NULL,decoder,(MusicWav){0},music_rate);assert(song>1000);
  music_timeline_new(song);repeat_track=false;music_cycle.system=false;
  assert(audio_music_timeline(&now,&total)&&now==0&&total==song);
  assert(music_seek_locked(song/2)&&audio_music_timeline(&now,&total)&&now==song/2);
  drmp3_uninit(decoder);decoder=NULL;music_timeline_new(0);
  assert(!audio_music_timeline(&now,&total)&&!duration_placeholder);
  return 0;
}
'''.replace('&&!duration_placeholder','&&now==0&&total==0')
# Use only local licensed track metadata for real seek; no audio is output or generated.
track=root/'content/system-music/saucer-lane-01.mp3'
if not track.is_file(): track=next((root/'content').rglob('saucer-lane-01.mp3'))
source='#define TRACK "'+track.as_posix().replace('"','\\"')+'"\n'+source
contact=cut(m,'typedef struct {bool active;unsigned kind,value;','static int controller_preview_remote')
h=(root/'ui.h').read_text('utf8')
slider_first=next(line for line in h.splitlines() if line.startswith('#define UI_MUSIC_SLIDER_FIRST '))
settings_pages=next(line for line in h.splitlines() if line.startswith('enum { UI_LANGUAGE_PAGE=18,'))
second=r'''
#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
typedef struct{unsigned audio_slider_active,settings_selected,settings_page,rest_seek_preview;bool resting,settings_open;} UiView;
'''+slider_first+'\n'+settings_pages+r'''
enum{SOUND_ACCEPT};
static unsigned control_kind,level,persist_count,preview_count,seek_count;static bool valid=true;
static unsigned applied_seek,draft_value,draft_changes;static bool preview_held;
static bool ui_music_custom_slider(UiView *v,unsigned k,unsigned p){assert(v->settings_page==UI_MUSIC_CUSTOM_PAGE&&k>=UI_MUSIC_SLIDER_FIRST);draft_value=p;draft_changes++;return true;}
static void audio_remote_preview_hold(bool held){preview_held=held;}
static bool ui_audio_slider_valid(const UiView *v,unsigned k){return valid&&k==control_kind;}
static int ui_audio_slider_hit(const UiView *v,int x,int y,int *l,int *r){if(!valid||y!=40)return -1;*l=100;*r=200;return control_kind;}
static bool audio_set_level(unsigned k,int v,bool persist){level=v;persist_count+=persist;return true;}
static bool audio_set_remote_speaker_level(unsigned v,bool persist){level=v;persist_count+=persist;return true;}
static void audio_preview_cue(int a){++preview_count;}
static bool audio_music_timeline(uint32_t *a,uint32_t *d){*d=10000;return true;}
static bool audio_music_seek(uint32_t pos){++seek_count;applied_seek=pos;return true;}
'''+contact+r'''
int main(void){UiView v={0};v.settings_open=true;v.settings_page=2;bool dirty=false;control_kind=3;
 assert(audio_slider_contact(&v,0,true,true,false,120,40,100,&dirty)&&v.audio_slider_active==4&&level==20&&dirty&&v.settings_selected==10&&preview_held);
 assert(audio_slider_contact(&v,0,false,true,false,220,100,120,&dirty)&&level==100&&persist_count==0);
 assert(audio_slider_contact(&v,0,false,true,false,80,100,140,&dirty)&&level==0&&persist_count==0);
 assert(audio_slider_contact(&v,0,false,false,false,0,0,150,&dirty)&&persist_count==1&&v.audio_slider_active==0&&!preview_held);
 control_kind=4;v.resting=true;assert(audio_slider_contact(&v,1,true,true,false,150,40,200,&dirty)&&v.rest_seek_preview==50&&seek_count==0);
 assert(audio_slider_contact(&v,1,false,true,false,190,70,220,&dirty)&&v.rest_seek_preview==90&&seek_count==0);
 assert(audio_slider_contact(&v,1,false,false,false,0,0,240,&dirty)&&seek_count==1&&applied_seek==9000);
 assert(audio_slider_contact(&v,1,true,true,false,150,40,260,&dirty));valid=false;
 assert(audio_slider_contact(&v,1,false,false,true,0,0,280,&dirty)&&seek_count==1);
 /* Visual customization shares ownership, but never changes/persists audio
    levels nor seeks. Both pointer sources update the live staged value. */
 valid=true;v.resting=false;v.settings_page=UI_MUSIC_CUSTOM_PAGE;control_kind=UI_MUSIC_SLIDER_FIRST+3;
 unsigned saved_level=level,saved_persist=persist_count,saved_seek=seek_count;
 for(unsigned source=0;source<2;source++){
   assert(audio_slider_contact(&v,source,true,true,false,125,40,300+source*100,&dirty)&&v.settings_selected==3&&draft_value==25);
   assert(audio_slider_contact(&v,source,false,true,false,210,100,320+source*100,&dirty)&&draft_value==100);
   assert(audio_slider_contact(&v,source,false,false,false,0,0,340+source*100,&dirty)&&!v.audio_slider_active);
   assert(level==saved_level&&persist_count==saved_persist&&seek_count==saved_seek);
 }
 assert(draft_changes==4);
 return 0;}
'''
for i,src in enumerate((source,second)):
 with tempfile.TemporaryDirectory() as td:
  d=Path(td);(d/'check.c').write_text(src,encoding='utf8');exe='check.exe' if os.name=='nt' else 'check'
  cmd=['cl','/nologo','/std:c11','/experimental:c11atomics','/utf-8',f'/I{root}','check.c'] if shutil.which('cl') else ['cc','-std=c11','-I'+str(root),'check.c','-o',exe,'-lm']
  subprocess.run(cmd,cwd=d,check=True);subprocess.run([str(d/exe)],cwd=d,check=True)
print('Real PCM/MP3 metadata and seek, actual consumption timeline, repeat cycles; touch/IR ownership, clamp and final persistence/seek passed.')
