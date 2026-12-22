"""Actual dedicated Rest cup fill voice is continuous, fades on cancel, and never owns the effect slot."""
from pathlib import Path
import os, shutil, subprocess, tempfile
root=Path(__file__).resolve().parents[1]
audio=(root/'audio.c').read_text(encoding='utf8')
start=audio.index('static atomic_bool rest_fill_active;')
end=audio.index('static unsigned effect_length',start)
fixture=r'''
#include <stdbool.h>
#include <stdatomic.h>
#include <assert.h>
typedef unsigned char Uint8;
typedef unsigned short Uint16;
typedef short Sint16;
static const Uint8 ui_bloom[1000]={0x10,0,0x20,0,0x30,0,0x40,0,0x40,0,0x30,0,0x20,0,0x10,0};
'''+audio[start:end]+r'''
int main(void){
    assert(!rest_fill_sample(false));
    audio_rest_fill(true);
    int nonzero=0;
    for(int i=0;i<500;++i){
        audio_rest_fill(true); /* repeated UI calls must not restart cursor */
        bool active=atomic_load_explicit(&rest_fill_active,memory_order_relaxed);
        if(rest_fill_sample(active))++nonzero;
    }
    assert(rest_fill_cursor==500 && rest_fill_gain==128);
    for(int i=0;i<200;++i)assert(!rest_fill_sample(true));
    assert(rest_fill_cursor==500);
    audio_rest_fill(false);
    for(int i=0;i<130;++i){bool active=atomic_load_explicit(&rest_fill_active,memory_order_relaxed);rest_fill_sample(active);}
    assert(!rest_fill_gain && !rest_fill_cursor && !rest_fill_sample(false));
    return 0;
}
'''
assert 'audio_rest_fill(false);rest_fill_cursor=rest_fill_gain=0;' in audio
assert (root/'content/rest-pour-hold.pcm').stat().st_size>3*48000*2
assert '%frames' not in audio[start:end]
assert 'if(!solo)cue+=rest_fill_sample(filling);' in audio
with tempfile.TemporaryDirectory() as d:
    d=Path(d);(d/'test.c').write_text(fixture,encoding='utf8')
    exe='test.exe' if os.name=='nt' else 'test'
    cmd=['cl','/nologo','/std:c11','/experimental:c11atomics','test.c'] if shutil.which('cl') else ['cc','-std=c11','test.c','-o',exe]
    subprocess.run(cmd,cwd=d,check=True);subprocess.run([str(d/exe)],cwd=d,check=True)
print('Cup fill: idempotent hold, continuous separate voice, release fade and reset passed.')
