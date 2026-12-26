"""Exercise shipped Morning Pour on actual dr_mp3 samples, not generated audio."""
from pathlib import Path
import os, shutil, subprocess, tempfile
root=Path(__file__).resolve().parents[1]
fixture=r"""
#define DR_MP3_IMPLEMENTATION
#define DR_MP3_NO_SIMD
#include "dr_mp3.h"
#include "music_cycle.h"
#include <assert.h>
#include <stdlib.h>
int main(int argc,char **argv) {
    assert(argc==2);
    drmp3 d;assert(drmp3_init_file(&d,argv[1],NULL));
    assert(d.sampleRate==24000 && d.channels==2);
    MusicCycle cycle={.system=true};
    int16_t samples[2048],tail_l=0,tail_r=0;
    unsigned starts=0,gain=256,total=0,fade_frames=0;bool continuous=false;
    while(1){
        size_t n=drmp3_read_pcm_frames_s16(&d,1024,samples);
        if(!n){
            if(!music_cycle_repeat(&cycle,continuous))break;
            assert(drmp3_seek_to_pcm_frame(&d,0));++starts;continue;
        }
        for(size_t i=0;i<n;++i){
            int16_t l=samples[i*2],r=samples[i*2+1];
            bool at_seam=cycle.wrapping;
            music_cycle_smooth(&cycle,d.sampleRate,&l,&r);
            if(at_seam){assert(l==tail_l && r==tail_r && cycle.seam_left>0);}
            unsigned now=music_cycle_sample(&cycle,continuous,d.sampleRate);
            if(cycle.completed==2){assert(now<=gain);if(now<256)++fade_frames;}
            else assert(now==256);
            gain=now;tail_l=l;tail_r=r;++total;
        }
    }
    assert(starts==2 && cycle.completed==3 && cycle.duration==500870);
    assert(total==500870u*3u && gain==0);
    assert(fade_frames==d.sampleRate*SYSTEM_MUSIC_FADE_MS/1000);
    assert(drmp3_seek_to_pcm_frame(&d,0));cycle=(MusicCycle){.system=true};continuous=true;
    for(int turn=0;turn<5;++turn){
        for(unsigned i=0;i<500870;++i)assert(music_cycle_sample(&cycle,continuous,24000)==256);
        assert(music_cycle_repeat(&cycle,continuous)&&!cycle.completed);
    }
    MusicCycle coffee={0};assert(music_cycle_sample(&coffee,false,24000)==256);
    assert(!music_cycle_repeat(&coffee,false) && music_cycle_repeat(&coffee,true));
    drmp3_uninit(&d);return 0;
}
"""
with tempfile.TemporaryDirectory() as tmp:
    d=Path(tmp);(d/'check.c').write_text(fixture,encoding='utf8')
    exe='check.exe' if os.name=='nt' else 'check'
    cmd=['cl','/nologo','/O2','/std:c11','/utf-8','/I'+str(root),'check.c'] if shutil.which('cl') else ['cc','-O2','-std=c11','-I'+str(root),'check.c','-lm','-o',exe]
    subprocess.run(cmd,cwd=d,check=True)
    subprocess.run([str(d/exe),str(root/'content/system-music/saucer-lane-01.mp3')],cwd=d,check=True)
print('Morning Pour: exact decoded samples across 3 cycles, 2 click-free boundaries, 6.5-second fade to zero; continuous and original track policies passed.')
