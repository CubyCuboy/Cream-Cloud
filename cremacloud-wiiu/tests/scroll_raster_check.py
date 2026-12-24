"""Exercise the production scroll raster path against full paints (no model mocks)."""
from pathlib import Path
import os,shutil,subprocess,tempfile
r=Path(__file__).resolve().parents[1];ui=(r/'ui.c').read_text('utf8')
def section(a,b):return ui[ui.index(a):ui.index(b,ui.index(a))]
code=r"""
#include <stdint.h>
#include <stdbool.h>
#include <string.h>
#include <assert.h>
enum {WIDTH=180,HEIGHT=120};
typedef struct{int x,y,w,h;}Rect;
static uint32_t canvas[WIDTH*HEIGHT],reference[WIDTH*HEIGHT],accent=0xb3642aff,background=0xf4e9daff,beige=0xecd7c3ff,border=0x344658ff;
enum { MATERIAL_AERO, MATERIAL_SOLID, MATERIAL_ENAMEL, MATERIAL_COUNT };
static bool sc_frame_only,dark_mode;static unsigned solid_style;static uint8_t *capture;
static unsigned writes;static Rect sc_clip;
static void horizontal(int x,int y,int w,uint32_t c){
    if(y<sc_clip.y||y>=sc_clip.y+sc_clip.h||w<=0)return;
    int end=x+w;if(x<sc_clip.x)x=sc_clip.x;if(end>sc_clip.x+sc_clip.w)end=sc_clip.x+sc_clip.w;
    for(;x<end;x++){canvas[y*WIDTH+x]=c;++writes;}
}
"""+section("static uint32_t icon_mix(uint32_t from, uint32_t to, unsigned amount)\n{","static uint32_t theme_fill(")+section("static unsigned pill_coverage(","static const uint8_t glyphs[")+section("static void surface_shadow(Rect r, uint32_t fill)\n{","static void " + ui.split("static void card(Rect rect, uint32_t edge, uint32_t fill)\n{")[1].split("\nstatic void ")[1].split("(")[0]+"(")+r"""
int main(void){
 Rect cards[]={{5,4,150,90},{-6,-10,90,61},{31,48,80,26},{-7,33,20,57},{20,-4,26,27}};
 Rect clips[]={{0,0,WIDTH,HEIGHT},{12,8,44,33},{31,27,18,68},{0,0,7,40},{0,0,0,0}};
 for(int s=0;s<MATERIAL_COUNT*2;s++)for(int c=0;c<5;c++)for(int k=0;k<5;k++){
    solid_style=s/2;dark_mode=(s&1)!=0;
    unsigned old=0;
    for(int fast=0;fast<2;fast++){
        for(int i=0;i<WIDTH*HEIGHT;i++)canvas[i]=(i*1737u+17)*0x123ffu;
        sc_clip=clips[k];sc_frame_only=fast;writes=0;card(cards[c],0x344658ff,0xdbbe83ff);
        assert(!memcmp(&sc_clip,&clips[k],sizeof(Rect)));
        if(!fast){old=writes;memcpy(reference,canvas,sizeof(canvas));}
        else {assert(!memcmp(reference,canvas,sizeof(canvas)));assert(writes<=old);if(!c&&!k)assert(writes<old*70/100);}
    }
 }
}
"""
with tempfile.TemporaryDirectory() as d:
    p=Path(d);(p/'check.c').write_text(code,encoding='utf8');exe='check.exe' if os.name=='nt' else 'check'
    cc=['cl','/nologo','/std:c11','/O2','check.c'] if shutil.which('cl') else ['cc','-O2','-std=c11','check.c','-o',exe]
    subprocess.run(cc,cwd=p,check=True);subprocess.run([str(p/exe)],cwd=p,check=True)
print('150 scroll/normal raster pairs (all three materials) identical; large-card writes reduced by at least 30%.')
