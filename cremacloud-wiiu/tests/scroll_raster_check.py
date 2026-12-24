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
#include <stdlib.h>
#include "appearance_theme.h"
enum {WIDTH=180,HEIGHT=120};
typedef struct{int x,y,w,h;}Rect;
static uint32_t canvas[WIDTH*HEIGHT],reference[WIDTH*HEIGHT],accent=0xb3642aff,background=0xf4e9daff,beige=0xecd7c3ff,border=0x344658ff;

static bool sc_frame_only,dark_mode;static unsigned solid_style;static uint8_t *capture;
static unsigned writes;static Rect sc_clip;
static unsigned sc_paint=1;
static const unsigned SC_CARD_MAX=42000;
#define SC_CARD_SLOTS 14
static unsigned sc_card_epoch=1;
static struct {uint32_t *pixels;size_t capacity,idx;unsigned epoch;int kind,w,h;} sc_cards[SC_CARD_SLOTS];
static void horizontal(int x,int y,int w,uint32_t c){
    if(y<sc_clip.y||y>=sc_clip.y+sc_clip.h||w<=0)return;
    int end=x+w;if(x<sc_clip.x)x=sc_clip.x;if(end>sc_clip.x+sc_clip.w)end=sc_clip.x+sc_clip.w;
    for(;x<end;x++){canvas[y*WIDTH+x]=c;++writes;}
}
"""+section("static uint32_t icon_mix(uint32_t from, uint32_t to, unsigned amount)\n{","static uint32_t theme_fill(")+section("static unsigned pill_coverage(","static const uint8_t glyphs[")+section("static void surface_shadow_material(Rect r,unsigned material,uint32_t backdrop,bool dark)\n{","static void " + ui.split("static void card(Rect rect, uint32_t edge, uint32_t fill)\n{")[1].split("\nstatic void ")[1].split("(")[0]+"(")+section("static int sc_card_slot(","static bool dock_panel_valid;")+r"""
int main(void){
 for(int mode=0;mode<2;mode++)for(int theme=0;theme<THEME_COUNT;theme++)for(unsigned style=0;style<MATERIAL_COUNT;style++){
    const Palette *p=appearance_material_palette(theme,mode!=0,style);
    solid_style=style;dark_mode=mode!=0;background=p->base;beige=p->panel;border=p->outline;accent=p->primary;
    const Rect q={30,20,120,50};const int depth=style==MATERIAL_ENAMEL?6:4;
    for(int i=0;i<WIDTH*HEIGHT;i++)canvas[i]=background;
    sc_clip=(Rect){0,0,WIDTH,HEIGHT};sc_frame_only=false;
    card(q,border,p->surface);
    const uint32_t contact=canvas[(q.y+q.h)*WIDTH+q.x+q.w/2];
    assert(contact!=background && canvas[(q.y+q.h+depth-1)*WIDTH+q.x+q.w/2]!=background);
    assert(canvas[(q.y+q.h+depth)*WIDTH+q.x+q.w/2]==background);
    /* Solid/Aero cannot silently lose their shadow. Contact is an actual
       dark foot, not a single barely tinted row. */
    assert((contact>>24)+10<(background>>24) || ((contact>>16)&255)+12<((background>>16)&255));
    /* The optimized opaque interior cache must restore the visible foot
       when a card scrolls to a new location (regression in 0.9.8). */
    const size_t index=style;
    sc_frame_only=true;sc_card_store(q,index);
    for(int i=0;i<WIDTH*HEIGHT;i++)canvas[i]=background;
    Rect moved=q;moved.y+=10;
    assert(sc_card_copy(moved,index,border,p->surface));
    assert(canvas[(moved.y+moved.h)*WIDTH+moved.x+moved.w/2]==contact);
    assert(canvas[(moved.y+moved.h+depth-1)*WIDTH+moved.x+moved.w/2]!=background);
    assert(canvas[(moved.y+moved.h+depth)*WIDTH+moved.x+moved.w/2]==background);
    memcpy(reference,canvas,sizeof(canvas));
    for(int i=0;i<WIDTH*HEIGHT;i++)canvas[i]=background;
    card(moved,border,p->surface);
    assert(!memcmp(reference,canvas,sizeof(canvas)));
 }
 for(unsigned i=0;i<SC_CARD_SLOTS;++i)free(sc_cards[i].pixels);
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
    cc=['cl','/nologo','/std:c11','/O2','/I'+str(r),'check.c'] if shutil.which('cl') else ['cc','-O2','-std=c11','-I',str(r),'check.c','-o',exe]
    subprocess.run(cc,cwd=p,check=True);subprocess.run([str(p/exe)],cwd=p,check=True)
print('150 normal/scroll raster pairs identical, visible cast shadow and exact moved cached cards across 42 material/palette/mode combinations; large-card writes reduced by at least 30%.')
