"""Exercise the actual Wii U PCM prefetch producer and callback on synthetic PCM."""
from pathlib import Path
import os, shutil, subprocess, tempfile
root=Path(__file__).resolve().parents[1]
a=(root/'audio.c').read_text(encoding='utf8')
# Music-only fixture: the effect-bank module is separately compiled and tested.
a = a.replace('#include "sound_bank_runtime.inc"', '')
def cut(start,end):
    i=a.index(start);return a[i:a.index(end,i)]
source=r'''
#include "music_prefetch.h"
#include "music_wav.h"
#include "music_cycle.h"
static MusicCycle music_cycle;
#include <assert.h>
#include <limits.h>
#include <stdio.h>
#define CREAM_MUSIC_PREFETCH 1
typedef unsigned char Uint8;
typedef unsigned short Uint16;
typedef short Sint16;
typedef struct {unsigned channels,pos;uint64_t currentPCMFrame;unsigned delayInPCMFrames;} drmp3;
static unsigned reads,seek_failures,clock_ms;
static unsigned SDL_GetTicks(void){return clock_ms;}
static size_t drmp3_read_pcm_frames_s16(drmp3 *d,size_t n,Sint16 *pcm){
    ++reads;size_t got=0;
    while(got<n && d->pos<3)pcm[got++]=(Sint16)(1000u*++d->pos);
    return got;
}
static int drmp3_seek_to_pcm_frame(drmp3 *d,int pos){if(pos)return 0;if(seek_failures){--seek_failures;return 0;}d->pos=0;return 1;}
static drmp3 *decoder;
static FILE *music;
static MusicWav music_wav;
static atomic_bool muted,repeat_track=true,music_finished,music_restart_requested,video_focus,os_audio_suspended,clear_transients;
static bool music_silenced,music_ready,music_played,music_starved,music_read_missing;
static atomic_bool music_buffering=true,music_io_wait,rest_fill_active;
static atomic_uint music_underruns,music_recoveries,music_exact_duration_ms,music_seek_request,music_rendered_frames;
static atomic_bool music_callback_reset,effect_audition;static unsigned effect_audition_gain=65536;
static MusicReadRetry music_retry;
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
static MusicPrefetch music_prefetch;
static MusicPrefetchSnapshot snapshot;
static int device;
static void SDL_LockAudioDevice(int d){(void)d;}static void SDL_UnlockAudioDevice(int d){(void)d;}
static void music_reset_recovery(void){music_retry=(MusicReadRetry){0};music_played=music_starved=music_read_missing=false;atomic_store(&music_buffering,true);atomic_store(&music_io_wait,false);}
static void spectrum_feed(unsigned *bands,int value){(void)bands;(void)value;}
static void spectrum_update(const unsigned *bands,unsigned count){(void)bands;(void)count;}
#define SDL_memset memset
static bool music_restart(void);
'''+cut('static Sint16 sample(','#ifdef CREAM_MUSIC_PREFETCH\n/* Fill complete')+cut('static bool music_fetch_sample(void)','static void *music_prefetch_worker')+cut('static Sint16 mixed_sample(','static bool music_extension(')+cut('static bool music_restart(void)\n{','bool audio_toggle_music(void)')+r'''
static void frame(Sint16 out[2]){mix(NULL,(Uint8 *)out,4);}
int main(void){
    assert(MUSIC_PREFETCH_TARGET==480000 && MUSIC_PREFETCH_TARGET<MUSIC_PREFETCH_FRAMES);
    assert(!music_callback_late(150,100,1024) && music_callback_late(200,100,1024));
    assert(!music_callback_late(10,UINT_MAX-10,1024));
    assert(music_prefetch_can_resume(MUSIC_PREFETCH_RESUME,false,false));
    assert(!music_prefetch_can_resume(MUSIC_PREFETCH_RESUME,true,false));
    assert(music_prefetch_can_resume(MUSIC_PREFETCH_RECOVER,true,false));
    assert(music_prefetch_can_resume(12,true,true));
    drmp3 track={.channels=1};
    decoder=&track;repeat_track=false;
    Sint16 out[2];
    frame(out);assert(!reads && !out[0] && !out[1]); /* empty ring does not decode */
    assert(music_fill_locked()==3 && atomic_load(&music_finished));
    assert(music_prefetch_pending(&music_prefetch)==3);
    unsigned before=reads;
    effect_length=128;atomic_store(&clear_transients,true);atomic_store(&os_audio_suspended,true);
    frame(out);assert(!out[0] && !out[1] && music_prefetch_pending(&music_prefetch)==3 && reads==before && effect_length==128);
    atomic_store(&os_audio_suspended,false);
    frame(out);assert(out[0]==250&&out[1]==250 && reads==before);
    assert(!effect_length && !atomic_load(&clear_transients));
    muted=true;frame(out);assert(!out[0] && music_prefetch_pending(&music_prefetch)==2);
    muted=false;music_silenced=true;
    frame(out);assert(!out[0] && music_prefetch_pending(&music_prefetch)==1);
    music_silenced=false;atomic_store(&video_focus,true);
    frame(out);assert(!out[0] && music_prefetch_pending(&music_prefetch)==1);
    atomic_store(&video_focus,false);
    music_prefetch_snapshot(&music_prefetch,&snapshot);
    frame(out);assert(out[0]==750 && !music_prefetch_pending(&music_prefetch) && reads==before);
    frame(out);assert(!out[0]&&!out[1]&&reads==before);
    music_prefetch_restore(&music_prefetch,&snapshot);
    frame(out);assert(out[0]==750);
    atomic_store(&music_restart_requested,true);
    assert(music_fill_locked()==3 && atomic_load(&music_finished));
    frame(out);assert(out[0]==250); /* queued rewind done only on producer */
    music_prefetch_reset(&music_prefetch);
    atomic_store(&music_prefetch.reader,UINT_MAX-1);atomic_store(&music_prefetch.writer,UINT_MAX-1);
    Sint16 pcm[]={1,2,3,4,5,6};
    assert(music_prefetch_push(&music_prefetch,pcm,3)==3 && music_prefetch_pending(&music_prefetch)==3);
    for(int i=0;i<3;++i){Sint16 l,r;assert(music_prefetch_pop(&music_prefetch,&l,&r));assert(l==pcm[i*2]&&r==pcm[i*2+1]);}
    assert(!music_prefetch_pending(&music_prefetch));
    /* One real underrun triggers exactly one episode, and no isolated
     * frames are consumed until the reservoir is ready again. */
    atomic_store(&music_finished,false);atomic_store(&music_buffering,false);
    music_played=true;music_starved=false;
    assert(music_prefetch_push(&music_prefetch,pcm,1)==1);frame(out);frame(out);
    assert(atomic_load(&music_underruns)==1 && atomic_load(&music_buffering));
    frame(out);frame(out);assert(atomic_load(&music_underruns)==1);
    assert(music_prefetch_push(&music_prefetch,pcm,1)==1);frame(out);
    assert(!out[0] && music_prefetch_pending(&music_prefetch)==1);
    static Sint16 refill[MUSIC_PREFETCH_RECOVER*2];
    for(unsigned i=0;i<MUSIC_PREFETCH_RECOVER*2;++i)refill[i]=4000;
    assert(music_prefetch_push(&music_prefetch,refill,MUSIC_PREFETCH_RESUME)==MUSIC_PREFETCH_RESUME);
    frame(out);assert(!out[0] && atomic_load(&music_buffering));
    assert(music_prefetch_push(&music_prefetch,refill,MUSIC_PREFETCH_RECOVER-MUSIC_PREFETCH_RESUME)==MUSIC_PREFETCH_RECOVER-MUSIC_PREFETCH_RESUME);
    frame(out);assert(!atomic_load(&music_buffering) && atomic_load(&music_recoveries)==1);
    frame(out);assert(out[0]==1000); /* resumes with buffered samples */
    /* A failed repeat rewind remains recoverable with bounded backoff. */
    music_prefetch_reset(&music_prefetch);repeat_track=true;
    music_ready=false;music_retry=(MusicReadRetry){0};atomic_store(&music_finished,false);
    track.pos=3;decoded_index=decoded_count=0;seek_failures=2;clock_ms=100;
    assert(!music_fill_locked() && !atomic_load(&music_finished) && atomic_load(&music_io_wait));
    before=reads;clock_ms=149;assert(!music_fill_locked() && reads==before);
    clock_ms=150;assert(!music_fill_locked() && !atomic_load(&music_finished));
    clock_ms=250;assert(music_fill_locked()>0 && !atomic_load(&music_finished) && !atomic_load(&music_io_wait));
    /* A WAV returning a premature EOF can recover the missing bytes instead
     * of being marked finished; a true declared EOF still ends playback. */
    decoder=NULL;music=tmpfile();assert(music);
    const unsigned char wav[]={0xe8,3,0xe8,3,0xd0,7,0xd0,7};
    assert(fwrite(wav,1,4,music)==4 && !fseek(music,0,SEEK_SET));
    music_wav=(MusicWav){.channels=2,.rate=48000,.start=0,.end=8};
    repeat_track=false;music_ready=false;music_retry=(MusicReadRetry){0};music_cursor=music_bytes=phase=0;
    atomic_store(&music_finished,false);music_prefetch_reset(&music_prefetch);
    clock_ms=1000;assert(music_fill_locked()==1 && atomic_load(&music_io_wait) && !atomic_load(&music_finished));
    assert(!fseek(music,4,SEEK_SET) && fwrite(wav+4,1,4,music)==4 && !fflush(music));
    clock_ms=1050;assert(music_fill_locked()==1 && atomic_load(&music_finished) && !atomic_load(&music_io_wait));
    fclose(music);music=NULL;music_wav=(MusicWav){0};
    /* Real decode+prefetch path: first two passes untouched, exactly three
     * complete bundled passes, third fades and only then the ring drains. */
    drmp3 system={.channels=1};decoder=&system;repeat_track=false;
    music_cycle=(MusicCycle){.system=true};
    phase=decoded_index=decoded_count=0;music_ready=false;
    music_retry=(MusicReadRetry){0};music_prefetch_reset(&music_prefetch);
    atomic_store(&music_finished,false);
    assert(music_fill_locked()==9 && atomic_load(&music_finished));
    assert(music_cycle.completed==3 && music_cycle.duration==3);
    for(unsigned i=0;i<9;++i){
        Sint16 l,r;assert(music_prefetch_pop(&music_prefetch,&l,&r)&&l==r);
        if(i<6)assert(l==(Sint16)(1000*(i%3+1)));
        else if(i==8)assert(!l);
        else assert(l>0 && l<(Sint16)(1000*(i%3+1)));
    }
    assert(!music_prefetch_pending(&music_prefetch));
    assert(music_restart() && !music_cycle.completed && music_cycle.duration==3);
    repeat_track=true;assert(music_fill_locked()>9 && !atomic_load(&music_finished));
    assert(music_cycle.completed==0);
    /* Empty system source cannot count a pass or cause an endless retry. */
    MusicCycle empty={.system=true};
    assert(!music_cycle_repeat(&empty,true) && !empty.completed);
    /* Audition gain reaches zero without editing the user's pause or
       volume. At zero the callback does not consume queued music; exiting
       resumes from the exact retained PCM position with a soft fade. */
    music_prefetch_reset(&music_prefetch);atomic_store(&music_finished,false);music_ready=true;
    atomic_store(&muted,false);atomic_store(&music_buffering,false);music_played=false;
    Sint16 audition_pcm[4]={2000,2000,1000,1000};assert(music_prefetch_push(&music_prefetch,audition_pcm,2)==2);
    atomic_store(&effect_audition,true);effect_audition_gain=0;unsigned before_audition=atomic_load(&music_prefetch.reader);
    frame(out);assert(atomic_load(&music_prefetch.reader)==before_audition&&!muted&&levels[0]==100);
    atomic_store(&effect_audition,false);frame(out);assert(atomic_load(&music_prefetch.reader)==before_audition+1&&effect_audition_gain==8&&!muted);
    return 0;
}
'''
with tempfile.TemporaryDirectory() as d:
    d=Path(d);(d/'check.c').write_text(source,encoding='utf8')
    exe='check.exe' if os.name=='nt' else 'check'
    cmd=['cl','/nologo','/std:c11','/experimental:c11atomics','/utf-8',f'/I{root}','check.c'] if shutil.which('cl') else ['cc','-std=c11','-I',str(root),'check.c','-o',exe]
    subprocess.run(cmd,cwd=d,check=True)
    subprocess.run([str(d/exe)],cwd=d,check=True)
print('Music prefetch: actual native callback never decodes, EOF drains, pause/video preserve ring, mute consumes, restart producer-only, snapshot, counter wrap, one-episode rebuffer, failed rewind backoff, premature WAV EOF recovery, three real system loops and final fade passed.')
