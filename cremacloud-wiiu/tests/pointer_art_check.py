"""Private cursor PNG art: bounds/tip, unchanged neutral shading and theme tint."""
from pathlib import Path
from locale_fixture import tx, spanish_c, EN
import os,shutil,subprocess,tempfile
root=Path(__file__).resolve().parents[1]
ui=(root/'ui.c').read_text(encoding='utf-8')
cmake=(root/'CMakeLists.txt').read_text(encoding='utf-8')
assert 'wiimote-original.png' in ui and 'load_private_hand(sd_mount)' in ui
assert 'png_image_begin_read_from_stdio' in ui and 'finish_private_hand(&image,1)' in ui
assert 'pointer_art_tint(private_hand_rgba+' in ui and 'pointer_art_tint(cc_point_rgba+' in ui
assert 'pointer_palm_offset' in ui and 'a->x+ax,a->y+ay,b->x+bx,b->y+by,cc_music_input_alpha(opacity,trail_live)' in ui
assert 'dark_mode && control_prefs.pointer_light' in ui and 'hold_progress_segments(age' in ui
assert 'CREAM_LOCAL_WII_POINTER "" CACHE FILEPATH' in cmake
assert 'input_effect_card' in ui and 'draw_input_hand_preview' in ui
assert f"private_hand_kind==2?cc_text({tx('Referencia privada de prueba')})" in ui
assert not list((root/'content').glob('wiimote-original*.png'))
source=r"""
#include "pointer_art.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
int main(void)
{
    uint8_t png[16*16*4]={0};
    PointerArtBounds b;
    assert(!pointer_art_bounds(png,16,16,&b));
    for(unsigned y=3;y<14;++y)for(unsigned x=5;x<13;++x)png[(y*16+x)*4+3]=255;
    memset(png+(3*16+5)*4,0,4);
    memset(png+(3*16+12)*4,0,4);
    assert(pointer_art_bounds(png,16,16,&b));
    assert(b.left==5 && b.top==3 && b.width==8 && b.height==11);
    assert(b.tip_x>=1 && b.tip_x<=6 && b.tip_y==0);
    assert(!pointer_art_bounds(png,193,16,&b));
    memset(png,255,sizeof(png));assert(!pointer_art_bounds(png,16,16,&b));
    const uint8_t white[]={225,225,225,193};
    assert(pointer_art_tint(white,0xda8546ff)==0xe1e1e1c1);
    const uint8_t shaded[]={80,88,84,255};
    assert(pointer_art_tint(shaded,0xda8546ff)==0x505854ff);
    const uint8_t border[]={8,33,190,255};
    uint32_t mapped=pointer_art_tint(border,0xa26840ff);
    assert(mapped>>24>((mapped>>8)&255));assert((mapped&255)==255);
    const uint8_t invisible[]={8,33,190,0};
    assert(!pointer_art_tint(invisible,0xa26840ff));
    uint8_t original[12*12*4]={0},derived[36*36*4];
    for(unsigned y=2;y<10;y++)for(unsigned x=3;x<9;x++){
        uint8_t *p=original+4*(y*12+x);
        p[0]=(uint8_t)(x*20);p[1]=(uint8_t)(y*16);p[2]=210;p[3]=(x==3||x==8)?140:255;
    }
    PointerArtBounds crop={0,0,12,12,5,2};
    assert(pointer_art_upscale(original,12,crop,3,derived));
    for(unsigned y=0;y<12;y++)for(unsigned x=0;x<12;x++){
        const uint8_t *a=original+4*(y*12+x),*b=derived+4*((3*y+1)*36+3*x+1);
        assert(a[3]==b[3]&&(!a[3]||!memcmp(a,b,4)));
    }
    for(unsigned y=0;y<3;y++)for(unsigned x=0;x<36;x++)assert(!derived[4*(y*36+x)+3]);
    assert(!pointer_art_upscale(original,12,crop,0,derived));
    puts("Private cursor bounds, inferred tip, neutral tint and exact center-preserving premultiplied upscaling passed.");
}
"""
with tempfile.TemporaryDirectory() as d:
    folder=Path(d);(folder/'test.c').write_text(source,encoding='utf-8')
    exe='test.exe' if os.name=='nt' else 'test'
    cmd=['cl','/nologo','/std:c11','/utf-8','/I'+str(root),'test.c','/Fe:'+exe] if shutil.which('cl') else ['cc','-std=c11','-I',str(root),'test.c','-o',exe]
    subprocess.run(cmd,cwd=folder,check=True);subprocess.run([str(folder/exe)],cwd=folder,check=True)
