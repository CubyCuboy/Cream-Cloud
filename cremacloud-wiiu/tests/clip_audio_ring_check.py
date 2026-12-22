"""Deterministic host tests of the Wii U clip audio buffer, with a mock device."""
from pathlib import Path
import os
import shutil
import subprocess
import tempfile

audio = (Path(__file__).resolve().parents[1] / "audio.c").read_text(encoding="utf-8")
start = audio.index("enum { CLIP_RING_FRAMES")
end = audio.index("static FILE *music;", start)
source = r"""
#include <assert.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
typedef int16_t Sint16;
typedef unsigned atomic_uint;
typedef bool atomic_bool;
static unsigned device=1, locks;
#define atomic_store(p,v) (*(p)=(v))
#define atomic_load_explicit(p,m) (*(p))
#define atomic_store_explicit(p,v,m) (*(p)=(v))
static void SDL_LockAudioDevice(unsigned id){assert(id==1);++locks;}
static void SDL_UnlockAudioDevice(unsigned id){assert(id==1 && locks>0);--locks;}
""" + audio[start:end] + r"""
static int16_t data[CLIP_RING_FRAMES*2];
int main(void) {
    audio_video_focus(true);assert(video_focus);
    audio_video_focus(false);assert(!video_focus);
    audio_clip_reset();
    assert(locks==0 && clip_written==0 && clip_read==0);
    audio_clip_mode(true,false);assert(clip_mode==1);
    audio_clip_mode(true,true);assert(clip_mode==3);
    audio_clip_mode(false,true);assert(clip_mode==0);
    for(unsigned i=0;i<CLIP_RING_FRAMES*2;++i)data[i]=(int16_t)i;
    assert(audio_clip_write(NULL,42)==0);
    assert(audio_clip_write(data,CLIP_RING_FRAMES)==CLIP_RING_FRAMES);
    assert(clip_ring[0]==0 && clip_ring[1]==1 && audio_clip_write(data,1)==0);
    assert(clip_ring[CLIP_RING_FRAMES*2-2]==CLIP_RING_FRAMES*2-2);
    clip_read=2;
    const int16_t four[]={7,-8,10,-18,15,16};
    assert(audio_clip_write(four,3)==2);
    assert(clip_ring[0]==7 && clip_ring[1]==-8 && clip_ring[2]==10 && clip_ring[3]==-18);
    audio_clip_reset();
    assert(clip_written==0 && clip_read==0 && locks==0);
    return 0;
}
"""
with tempfile.TemporaryDirectory() as d:
    path=Path(d); (path/"check.c").write_text(source,encoding="utf-8")
    name="check.exe" if os.name=="nt" else "check"
    args=["cl","/nologo","/std:c11","check.c"] if shutil.which("cl") else ["cc","-std=c11","check.c","-o",name]
    subprocess.run(args,cwd=path,check=True)
    subprocess.run([str(path/name)],cwd=path,check=True)
print("Bounded clip audio buffer: capacity, Stereo, wrap, pause flags and reset passed.")
