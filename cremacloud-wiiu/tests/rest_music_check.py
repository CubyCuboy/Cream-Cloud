"""Host test for replay/mute and independently centered rest controls."""
from pathlib import Path
import os, re, shutil, subprocess, tempfile

base = Path(__file__).resolve().parents[1]
src, ui = ((base / p).read_text(encoding="utf-8") for p in ("audio.c", "ui.c"))
# Music-only fixture: the effect-bank module is separately compiled and tested.
src = src.replace('#include "sound_bank_runtime.inc"', '')
def get(begin, end):
    lo = src.index(begin)
    return src[lo:src.index(end, lo)]

fixture = r"""
#include "music_wav.h"
#include "music_cycle.h"
static MusicCycle music_cycle;
#include <stdatomic.h>
#include <assert.h>
#include <string.h>
typedef unsigned char Uint8;
typedef unsigned short Uint16;
typedef short Sint16;
typedef struct { unsigned channels,pos; } drmp3;
static size_t drmp3_read_pcm_frames_s16(drmp3 *d,size_t n,Sint16 *pcm){
    size_t read=0;
    while(read<n && d->pos<2)pcm[read++]=(Sint16)(0x1000u*++d->pos);
    return read;
}
static int drmp3_seek_to_pcm_frame(drmp3 *d,int pos){if(pos)return 0;d->pos=0;return 1;}
static drmp3 *decoder;
static FILE *music;
static MusicWav music_wav;
static bool muted,music_silenced,music_ready,repeat_track=true;
static atomic_bool music_finished,video_focus,os_audio_suspended,clear_transients;
static atomic_bool rest_fill_active,effect_audition;
static atomic_uint music_rendered_frames;static unsigned effect_audition_gain=65536;
static unsigned rest_fill_cursor,rest_fill_gain;
static int rest_fill_sample(bool active){(void)active;return 0;}
static atomic_uint clip_mode,clip_read,clip_written;
static unsigned phase,music_rate=48000;
static size_t music_bytes,music_cursor,decoded_index,decoded_count;
static Uint8 music_buffer[32],effect_bytes[]={0x10,0x00,0x10,0x00,0x10,0x00,0x10,0x00};
static const Uint8 *effect=effect_bytes;
static unsigned effect_position,effect_length,effect_step=256,effect_gain=256;
static Sint16 music_left,music_right,decoded[2048],clip_ring[64];
static int levels[3]={100,100,100};
enum { CLIP_RING_FRAMES=32,AUDIO_SPECTRUM_BARS=8 };
static void spectrum_feed(unsigned *bands,int value){(void)bands;(void)value;}
static void spectrum_update(unsigned *bands,unsigned count){(void)bands;(void)count;}
#define SDL_memset memset
""" + get("static Sint16 sample(", "static int levels[3]") + get("static Sint16 mixed_sample(", "static bool music_extension(") + get("static bool music_restart(void)\n{", "bool audio_toggle_music(void)") + r"""
static void sample_frame(Sint16 out[2]){mix(NULL,(Uint8 *)out,4);}
int main(void) {
    music=tmpfile();assert(music);
    const unsigned char raw[]={0x10,0,0x20,0, 0x20,0,0x30,0, 0x30,0,0x40,0, 0x40,0,0x50,0};
    assert(fwrite(raw,1,sizeof(raw),music)==sizeof(raw));fflush(music);
    assert(music_restart());
    Sint16 out[2];
    repeat_track=false;
    atomic_store(&os_audio_suspended,true);atomic_store(&clear_transients,true);
    sample_frame(out);assert(out[0]==0 && out[1]==0);
    atomic_store(&os_audio_suspended,false);
    sample_frame(out);assert(out[0]==1024 && out[1]==2048);
    music_silenced=true;effect_length=256;
    sample_frame(out);assert(out[0]==4096 && out[1]==4096); /* Effect remains; second sample still passed. */
    music_silenced=false;
    sample_frame(out);assert(out[0]==3072 && out[1]==4096);
    sample_frame(out);assert(out[0]==4096 && out[1]==5120);
    sample_frame(out);assert(!out[0] && !out[1] && atomic_load(&music_finished));
    assert(music_restart());
    repeat_track=true;
    for(int i=0;i<4;++i)sample_frame(out);
    sample_frame(out);assert(out[0]==1024 && out[1]==2048 && !atomic_load(&music_finished));
    fclose(music);music=NULL;
    drmp3 sample_decoder={.channels=1};
    decoder=&sample_decoder;repeat_track=false;
    assert(music_restart());
    sample_frame(out);assert(out[0]==1024 && out[1]==1024);
    sample_frame(out);assert(out[0]==2048 && out[1]==2048);
    sample_frame(out);assert(out[0]==0 && atomic_load(&music_finished));
    repeat_track=true;assert(music_restart());
    sample_frame(out);sample_frame(out);sample_frame(out);
    assert(out[0]==1024 && !atomic_load(&music_finished));
    return 0;
}
"""
with tempfile.TemporaryDirectory() as tmp:
    temp=Path(tmp)
    (temp/"test.c").write_text(fixture,encoding="utf-8")
    shutil.copyfile(base/"music_wav.h",temp/"music_wav.h")
    shutil.copyfile(base/"music_cycle.h",temp/"music_cycle.h")
    exe="test.exe" if os.name=="nt" else "test"
    argv=["cl","/nologo","/std:c11","/experimental:c11atomics","test.c"] if shutil.which("cl") else ["cc","-std=c11","test.c","-o",exe]
    subprocess.run(argv,cwd=temp,check=True)
    subprocess.run([str(temp/exe)],cwd=temp,check=True)

boxes = {name: tuple(map(int,data.split(','))) for name,data in
         re.findall(r'(rest_(?:player|music_(?:prev|play|next|mute|loop|rockola|art)))=\{([\d,]+)\}',ui)}
px,py,pw,ph=boxes.pop('rest_player')
for name,(x,y,w,h) in boxes.items():
    assert px<=x<x+w<=px+pw and py<=y<y+h<=py+ph, (name,boxes)
for name,(x,y,w,h) in boxes.items():
    for other,(a,b,c,d) in boxes.items():
        if other!=name:
            assert x+w<=a or a+c<=x or y+h<=b or b+d<=y, (name,other)
# Hint layout is now an actual centered, measured UTF-8 flow. Keep its
# translated input, key/text spacing and separation from playback controls;
# rest_hints_check exercises each production line in both languages.
hint_start=ui.index('typedef struct {char line[2][192];unsigned count;')
hint_flow=ui[hint_start:ui.index('static void player_repeat_glyph',hint_start)]
assert 'cloud_line(f.line[0],text,max,2)' in hint_flow
assert 'const Rect body={121,y,612,38};' in hint_flow
assert 'body.w-badge-gap' in hint_flow and 'body.w-badge-gap-flow.longest)/2' in hint_flow
assert 'draw_font_mode(body_font,lx,ly,w,row,light,flow.line[i],false,true)' in hint_flow
assert 'rest_hint_copy(y,(int)key,cc_text(id),light);' in hint_flow
assert 'rest_hint_button(300' in ui and 'rest_hint_copy(300,-1' in ui and py>=355
assert all(f'rest_player_button(rest_music_{name},{pad},NULL,false)' in ui
    for name,pad in [('prev','PAD_L'),('play','PAD_X'),('next','PAD_R')])
print("Rest music pauses at end without repeat, rewinds correctly, and mute keeps effects and progression.")

