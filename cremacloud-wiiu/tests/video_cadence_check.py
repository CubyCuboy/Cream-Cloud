"""Measure deadline policy under a simulated blocking 60Hz swap and slow decoding."""
from pathlib import Path
import os,shutil,subprocess,tempfile
root=Path(__file__).resolve().parents[1]
code=r"""
#include <assert.h>
#include <stdint.h>
#include "video_clock.h"
static unsigned run(unsigned fps,unsigned decode_every)
{
    /* Main polling every 1ms, simulated render+swap blocks to next 60Hz.
       Decoder availability is independent; counted only when a new
       complete image actually reaches the display. */
    ClipPacer p={0};
    uint64_t now=0,previous_swap=0;
    unsigned swaps=0,unique=0,last_decoded=0;
    while(now<6000000) {
        if(clip_pacer_due(&p,now,fps)) {
            const unsigned decoded=(unsigned)(now/decode_every);
            if(decoded!=last_decoded){++unique;last_decoded=decoded;}
            const uint64_t start=now;
            const uint64_t ready=now+1400u;
            // Small CPU+GPU submission cost, then display at next VBlank.
            now=((ready+16666u)/16667u)*16667u;
            if(now<=previous_swap)now=previous_swap+16667u;
            previous_swap=now;
            ++swaps;
            clip_pacer_presented(&p,start,fps);
        } else now+=1000u;
    }
    assert(swaps>=fps*6-4 && swaps<=fps*6+3);
    assert(unique<=swaps && unique<(unsigned)(6000000/decode_every)+2);
    return swaps;
}
int main(void) {
    assert(clip_ui_target(false,false,false,false,60)==0);
    assert(clip_ui_target(true,false,false,false,30)==30);
    assert(clip_ui_target(false,true,false,false,30)==30);
    assert(clip_ui_target(false,false,true,false,30)==30);
    assert(clip_ui_target(true,true,true,true,60)==60);
    assert(clip_ui_target(true,true,true,true,30)==30);
    assert(clip_upload_width(434)==448&&clip_upload_width(640)==640&&clip_upload_width(203)==256);
    assert(clip_present_rate(24000,1001)==30 && clip_present_rate(25,1)==30);
    assert(clip_present_rate(30000,1001)==30 && clip_present_rate(30,1)==30);
    assert(clip_present_rate(50,1)==60 && clip_present_rate(60000,1001)==60);
    assert(clip_present_rate(0,0)==30 && clip_present_rate(60,0)==30);
    assert(clip_nominal_step(60000,1001)==17 && clip_nominal_step(24,1)==42);
    assert(!clip_same_present_slot(16,0,60) && !clip_same_present_slot(33,16,60));
    assert(clip_same_present_slot(16,0,30));
    assert(clip_defer_static_scene(true,false,false,60000)); /* no labels in hidden viewer */
    assert(clip_defer_static_scene(true,true,false,500) && !clip_defer_static_scene(true,true,false,810));
    assert(!clip_defer_static_scene(false,true,true,251)); /* responsive transient status */
    assert(run(30,90000)<run(60,90000));
    assert(run(60,16667)>=356);
    /* AAC packets fed during a 32ms SDL callback period remain contiguous
     * despite quantized ring occupancy and modest decode scheduling jitter. */
    unsigned trims=0,fills=0;
    for(int ms=-40;ms<=40;++ms) {
        int64_t correction=clip_audio_correction((int64_t)ms*VIDEO_PCM_PER_MS);
        trims+=correction<0;fills+=correction>0;
    }
    assert(trims==0 && fills==0);
    assert(clip_audio_correction(-200*VIDEO_PCM_PER_MS)==-152*VIDEO_PCM_PER_MS);
    assert(clip_audio_correction(100*VIDEO_PCM_PER_MS)==52*VIDEO_PCM_PER_MS);
    /* Early touch/UI paints may neither consume nor postpone the following
       media slot. Late rendering keeps the first future slot, not +1 frame. */
    ClipPacer jitter={0};clip_pacer_presented(&jitter,1000,30);
    for(unsigned now=4000;now<=30000;now+=5000) {
        clip_pacer_presented(&jitter,now,30);assert(jitter.deadline==34333);
    }
    clip_pacer_presented(&jitter,55000,30);assert(jitter.deadline==67666);
    assert(clip_pacer_due(&jitter,67000,30));
    ClipPacer late={0};clip_pacer_presented(&late,1000,60);
    clip_pacer_presented(&late,200000,60);
    assert(!clip_pacer_due(&late,200000,60));
    assert(clip_pacer_due(&late,200000,30));
    assert(!clip_picture_due(10,20) && clip_picture_due(18,20));
    assert(clip_picture_due(0,UINT32_MAX-1) && !clip_picture_due(UINT32_MAX-100,20));
    return 0;
}
"""
with tempfile.TemporaryDirectory() as tmp:
    p=Path(tmp);shutil.copyfile(root/'video_clock.h',p/'video_clock.h')
    (p/'check.c').write_text(code,encoding='ascii')
    exe='check.exe' if os.name=='nt' else 'check'
    cmd=['cl','/nologo','/std:c11','check.c'] if shutil.which('cl') else ['cc','-std=c11','check.c','-o',exe]
    subprocess.run(cmd,cwd=p,check=True)
    subprocess.run([str(p/exe)],cwd=p,check=True)
print('30/60Hz cadence, independent decoder counts, missed-deadline recovery and PTS wrap passed (simulated).')
