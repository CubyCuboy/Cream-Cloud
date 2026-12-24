"""Verify the actual local sound API maps distinct events in every licensed bank."""
from pathlib import Path
import os, shutil, subprocess, tempfile

root=Path(__file__).resolve().parents[1]
a=(root/'audio.c').read_text(encoding='utf8')
runtime=(root/'sound_bank_runtime.inc').read_text(encoding='utf8')
def cut(src,start,end):
    i=src.index(start)
    return src[i:src.index(end,i)]
cues=cut(a,'static const struct { unsigned clip, pitch; } cues','static Sint16 sample(')
roles=cut(runtime,'static const uint8_t bank_role','\n#ifdef CREAM_EFFECT_BANKS_PCM')
api=cut(a,'void audio_play(SoundCue cue){','void audio_suspend(void)')
fixture=r'''
#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdatomic.h>
#include "audio.h"
#include "remote_notice_policy.h"
typedef uint8_t Uint8;
static unsigned bank,requests,locks;
static int device=1,levels[3]={100,100,100};
static bool alternate[SOUND_CUE_COUNT];
static atomic_bool video_focus,os_audio_suspended;
static atomic_uint clip_mode;
static unsigned rest_fill_cursor,rest_fill_gain;
static const Uint8 *effect;
static unsigned effect_length,effect_position,effect_step,effect_gain;
static Uint8 originals[10][8],bank_pcm[3][13][8];
static struct {const Uint8 *data;unsigned size;} clips[10];
static void SDL_LockAudioDevice(int d){assert(d==1);++locks;}
static void SDL_UnlockAudioDevice(int d){assert(d==1 && locks);--locks;}
static void audio_rest_fill(bool active){(void)active;}
static void audio_play_gain(SoundCue cue,unsigned gain);
static void audio_play_pitch(SoundCue cue,unsigned gain,unsigned pitch);
static AudioNotice last_notice;
static void remote_audio_request(AudioNotice n){++requests;last_notice=n;}
unsigned audio_effect_bank(void){return bank;}
unsigned audio_cue_bank(SoundCue cue){return bank;}
static short sample(const Uint8 *p){return (short)((unsigned)p[0]<<8|p[1]);}
'''+cues+roles+r'''
static bool bank_sample(unsigned b,SoundCue cue,const Uint8 **data,unsigned *frames){
    if(!b || b>3 || cue>=SOUND_REST_POUR)return false;
    *data=bank_pcm[b-1][bank_role[cue]];*frames=4;return true;
}
'''+api+r'''
typedef struct {const Uint8 *pcm;unsigned pitch,gain;} Signature;
static Signature signature(void){
    assert(effect && effect_length && effect_step && !locks);
    Signature result={effect,effect_step,effect_gain};
    effect_position=effect_length;
    return result;
}
static bool same(Signature a,Signature b){
    return a.pcm==b.pcm&&a.pitch==b.pitch&&a.gain==b.gain;
}
static void distinct(Signature *s,unsigned n){
    for(unsigned i=0;i<n;++i)for(unsigned j=0;j<i;++j)assert(!same(s[i],s[j]));
}
int main(void){
    for(unsigned i=0;i<10;++i){clips[i].data=originals[i];clips[i].size=8;}
    for(bank=0;bank<4;++bank){
        Signature directions[4],transitions[6],notices[AUDIO_NOTICE_COUNT+2];
        for(unsigned i=0;i<4;++i){audio_scroll_step(i>=2,(i&1)?1:-1);directions[i]=signature();}
        distinct(directions,4);
        unsigned n=0;for(unsigned from=0;from<3;++from)for(unsigned to=0;to<3;++to)
            if(from!=to){audio_notch_change(from,to);transitions[n++]=signature();}
        assert(n==6);distinct(transitions,n);
        for(unsigned i=0;i<AUDIO_NOTICE_COUNT;++i){
            audio_notice((AudioNotice)i);notices[i]=signature();assert(last_notice==(AudioNotice)i);
        }
        audio_play(SOUND_MARK);notices[AUDIO_NOTICE_COUNT]=signature();
        audio_play(SOUND_ERASE);notices[AUDIO_NOTICE_COUNT+1]=signature();
        distinct(notices,AUDIO_NOTICE_COUNT+2);
        audio_pointer_hover(false);Signature hover=signature();
        audio_play(SOUND_ACCEPT);assert(!same(hover,signature()));
        audio_play(SOUND_DISCONNECT);assert(!same(notices[AUDIO_NOTICE_COUNT+1],signature()));
        const unsigned before=effect_step,previous_requests=requests;
        levels[1]=0;audio_scroll_step(true,1);audio_notch_change(1,2);audio_notice(AUDIO_NOTICE_ERROR);
        assert(before==effect_step && previous_requests+1==requests);
        levels[1]=100;
        clip_mode=3;audio_scroll_step(false,1);assert(before==effect_step);clip_mode=0;
        video_focus=true;audio_play(SOUND_ACCEPT);assert(before==effect_step);video_focus=false;
        os_audio_suspended=true;audio_play(SOUND_ACCEPT);assert(before==effect_step);os_audio_suspended=false;
    }
    return 0;
}
'''
with tempfile.TemporaryDirectory() as tmp:
    p=Path(tmp);(p/'check.c').write_text(fixture,encoding='utf8')
    exe='check.exe' if os.name=='nt' else 'check'
    cmd=['cl','/nologo','/std:c11','/experimental:c11atomics','/utf-8','/I'+str(root),'check.c'] if shutil.which('cl') else ['cc','-std=c11','-I'+str(root),'check.c','-o',exe]
    subprocess.run(cmd,cwd=p,check=True);subprocess.run([str(p/exe)],cwd=p,check=True)
main=(root/'main.c').read_text(encoding='utf8')
assert 'preview?view.notch_preview_level:view.queue_open?' in main
assert 'audio_notch_change(last_notch_sound,level)' in main
assert 'const bool rockola_import=audio_picker_rockola_pending();' in main
assert 'audio_play(view.queue_open ? SOUND_OPEN : SOUND_BACK);' not in main
print("All four banks: distinct scroll directions, six notch transitions, notice actions, hover/select and mute/media gates passed.")
