"""Production control raster clip, smooth masks, and sampled legend coverage."""
from pathlib import Path
import os,shutil,subprocess,tempfile
root=Path(__file__).resolve().parents[1]
ui=(root/"ui.c").read_text(encoding="utf8")
def fn(a,b):return ui[ui.index(a):ui.index(b,ui.index(a))]
assert 'if(contains((Rect){173,150,644,CONTROL_DOC_H-10},x,y))' in ui
assert 'const int hover_scope=sc_scope(view)' in ui
assert 'const Rect viewport={173,150,644,CONTROL_DOC_H-10};' in ui
assert 'draw_pad_legend(c.x,c.y,maxw,maxh,colors.legend,legend)' in ui and 'key_centered_legend(c,w-6,13,colors,input_legend(style,button))' in ui
assert 'key_centered_legend(c,14,13,colors,physical==PAD_X?' in ui
assert 'TTF_RenderUTF8_Blended(legend_font,text' in ui
source=r'''
#include <assert.h>
#include <stdint.h>
#include <stdbool.h>
#include <string.h>
#include "control_symbols.h"
#include "control_dpad.h"
#include "appearance_theme.h"
#include "graphite_material.h"
typedef struct{int x,y,w,h;}Rect;
typedef struct{uint32_t surface,outline,legend;}PadColors;
enum{WIDTH=85,HEIGHT=80,CAPTURE_STRIDE=WIDTH*3};
static uint32_t canvas[WIDTH*HEIGHT],cream=0x112233ff,accent=0x556677ff,border=0x8899aaff,ink=0x222222ff;
static unsigned solid_style,current_theme;static bool dark_mode,render_pad_preview;
/* Reactive rims are recorded separately; this fixture measures actual base raster clipping. */
static void music_input_rim_pixel(int x,int y,uint32_t expected){(void)x;(void)y;(void)expected;}
static uint8_t *capture;
static Rect sc_clip;
static bool sc_point(int x,int y){return x>=sc_clip.x&&x<sc_clip.x+sc_clip.w&&y>=sc_clip.y&&y<sc_clip.y+sc_clip.h;}
static uint32_t over_text(uint32_t bg,uint32_t tone,unsigned alpha){return alpha?(((tone>>8)*alpha+(bg>>8)*(255-alpha))/255<<8)|255:bg;}
static uint32_t icon_mix(uint32_t bg,uint32_t tone,unsigned alpha){return over_text(bg,tone,alpha);}
static void horizontal(int x,int y,int w,uint32_t c){for(int i=x;i<x+w;i++)if(sc_point(i,y))canvas[y*WIDTH+i]=c;}
'''
source+=fn("static void hud_pixel(int x,int y,uint32_t color,unsigned alpha)\n{","static void hud_line(")
source+=fn("static void paint_glyph_pixel(", "static void draw_controller_art(")
source+=fn("static void draw_pad_symbol(int cx,int cy,ControlSymbol symbol,PadColors colors)\n{","/* Use the existing high-DPI font")
source+="static unsigned press_value;static unsigned pad_pressure(PadButton key){return press_value;}\n"
source+=fn("static void draw_dpad_rows(int x,int y,PadButton direction,PadColors colors,ControllerStyle style,unsigned first,unsigned last)\n{","static void draw_control_dpad(")
source+=r'''
static void pointer_metrics(int *w,int *h,int *tx,int *ty,int *px,int *py){*w=36;*h=40;*tx=*ty=*px=*py=0;}
static unsigned pointer_texture_width(void){return 32;}
static unsigned pointer_texture_height(void){return 32;}
static uint32_t pointer_tex_pixel(unsigned x,unsigned y){return 0xfff080ff;}
static void hud_ring(void *out,int x,int y,int r,unsigned segments,uint32_t c,unsigned a){
    for(int yy=-r;yy<=r;yy++)for(int xx=-r;xx<=r;xx++)if(xx*xx+yy*yy<=r*r)hud_pixel(x+xx,y+yy,c,a);
}
static unsigned hud_spotlight(void *out,int x,int y,uint32_t c,unsigned a,int r){hud_ring(out,x,y,r,24,c,a);return 0;}
static unsigned hud_round_stroke(void *out,int ax,int ay,int bx,int by,uint32_t c,unsigned a,int r){
    for(int x=ax-r;x<=bx+r;x++)for(int y=by-r;y<=ay+r;y++)hud_pixel(x,y,c,a);
    return 0;
}
static void pill(Rect r,int radius,uint32_t c){for(int y=r.y;y<r.y+r.h;y++)horizontal(r.x,y,r.w,c);}
'''
source+=r'''
#include "value_material.h"
typedef void SDL_Renderer;
static unsigned draw_value_layers(SDL_Renderer *out,const CcScrollPlan *plan,unsigned opacity){
    assert(!out&&opacity==255);for(unsigned i=0;i<plan->count;i++)pill(plan->layers[i].box,plan->layers[i].radius,plan->layers[i].color);return plan->count;
}
'''
source+=fn("static void draw_value_steps(Rect bounds,", '/* A switch is normally only')
source+=fn("static void draw_input_hand_preview(int cx,int cy,unsigned size)\n{",'#include "debug_ui.inc"')
source+=r'''
static void clear(void){for(int i=0;i<WIDTH*HEIGHT;i++)canvas[i]=0xa0a0a0ff;}
static void check_outside(Rect r){
    unsigned in=0;
    for(int y=0;y<HEIGHT;y++)for(int x=0;x<WIDTH;x++)
        if(x>=r.x&&x<r.x+r.w&&y>=r.y&&y<r.y+r.h)in+=canvas[y*WIDTH+x]!=0xa0a0a0ff;
        else assert(canvas[y*WIDTH+x]==0xa0a0a0ff);
    assert(in>0);
}
int main(void){
    for(ControlSymbol s=CONTROL_CROSS;s<=CONTROL_GUIDE;s++){
        unsigned edge=0,solid=0,clear=0;
        for(unsigned y=0;y<CC_PAD_SYMBOL_SIDE;y++)for(unsigned x=0;x<CC_PAD_SYMBOL_SIDE;x++){
            unsigned a=cc_pad_symbol_alpha(s,x,y);
            edge+=a>0&&a<255;solid+=a==255;clear+=a==0;
        }
        assert(edge>10&&solid>5&&clear>10);
        Rect clips[]={{18,25,31,36},{18,0,31,21},{27,0,10,80}};
        const PadColors colors={cream,accent,0xff4433ff};
        for(unsigned k=0;k<3;k++){
            clear();sc_clip=clips[k];
            draw_pad_symbol(31,23,s,colors);
            check_outside(clips[k]);
        }
    }
    for(int style=0;style<CONTROL_STYLE_COUNT;style++){
        const PadColors colors={cream,accent,0xf0ccccff};
        Rect r={20,21,30,11};clear();sc_clip=r;
        draw_dpad_rows(27,14,PAD_DOWN,colors,(ControllerStyle)style,0,DPAD_SIDE);
        check_outside(r);
        uint32_t before[WIDTH*HEIGHT];memcpy(before,canvas,sizeof(before));clear();press_value=255;
        draw_dpad_rows(27,14,PAD_DOWN,colors,(ControllerStyle)style,0,DPAD_SIDE);
        check_outside(r);assert(memcmp(before,canvas,sizeof(before)));press_value=0;
    }
    /* The real preview renderer intersects the card and viewport, even when
       the preview's hand or effect primitives would extend beyond either. */
    for(unsigned op=CONTROL_POINTER_SIZE;op<CONTROL_OPTION_COUNT;op++){
        if(op==CONTROL_REDUCE_MOTION||op==CONTROL_HOVER)continue;
        Rect viewport={20,21,30,31},tile={8,5,47,46},intersection={20,21,30,30};
        clear();sc_clip=viewport;draw_input_sample(tile,op,2);
        check_outside(intersection);assert(!memcmp(&sc_clip,&viewport,sizeof(Rect)));
        viewport=(Rect){20,8,30,24};intersection=(Rect){20,8,30,24};
        clear();sc_clip=viewport;draw_input_sample(tile,op,2);
        check_outside(intersection);assert(!memcmp(&sc_clip,&viewport,sizeof(Rect)));
    }
    uint8_t alpha[16]={255,0,255,0,0,255,0,255,255,0,255,0,0,255,0,255};
    assert(cc_pad_alpha_area(alpha,4,4,4,1,1,0,0)==128);
    for(unsigned y=0;y<2;y++)for(unsigned x=0;x<2;x++)assert(cc_pad_alpha_area(alpha,4,4,4,2,2,x,y)==128);
    uint8_t edge[5]={0,0,128,255,255};
    assert(cc_pad_alpha_area(edge,5,1,5,2,1,0,0)>0&&cc_pad_alpha_area(edge,5,1,5,2,1,0,0)<128);
    assert(cc_pad_alpha_area(edge,5,1,5,2,1,1,0)>128&&cc_pad_alpha_area(edge,5,1,5,2,1,1,0)<255);
    return 0;
}
'''.replace('solid=0,clear=0','solid=0,empty=0').replace('clear+=a==0','empty+=a==0').replace('solid>5&&clear>10','solid>5&&empty>10')
with tempfile.TemporaryDirectory() as d:
 p=Path(d);(p/"check.c").write_text(source,encoding="utf8");exe="check.exe" if os.name=="nt" else "check"
 cc=["cl","/nologo","/std:c11","/I"+str(root),"check.c"] if shutil.which("cl") else ["cc","-std=c11","-I"+str(root),"check.c","-o",exe]
 subprocess.run(cc,cwd=p,check=True);subprocess.run([str(p/exe)],cwd=p,check=True)
print("All control symbols and three D-pad schemes retain antialiased coverage; preview pixels remain inside both tile and scrolling viewport.")
