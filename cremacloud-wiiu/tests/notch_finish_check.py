"""Mirrored AA geometry, fitted control rectangles and actual GPU exit sampling."""
from pathlib import Path
import os, shutil, subprocess, tempfile
root=Path(__file__).resolve().parents[1]
s=(root/"ui.c").read_text("utf8")
def cut(a,b):
 i=s.index(a);return s[i:s.index(b,i+len(a))]
code=r"""
#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdlib.h>
#include <assert.h>
#include <math.h>
typedef struct {int x,y,w,h;} Rect;
typedef Rect SDL_Rect;typedef int SDL_Renderer;typedef int SDL_Texture;
typedef long long OSTime;typedef int SDL_BlendMode;typedef unsigned char Uint8;
static OSTime gpu_dock_exit_started;
static Rect gpu_dock_exit_source;
enum {WIDTH=854,HEIGHT=480,DOCK_TOP=49,DOCK_DOWNLOADS,DOCK_TRANSFERS,DOCK_LINKS,DOCK_PEER_TEST,DOCK_PEER_IP,DOCK_PEER_DROP};
typedef struct {unsigned dock_tab,count;}UiView;
static size_t dock_count_for(const UiView*v,unsigned tab){return v->count;}
#define SDL_BLENDMODE_BLEND 1
#define OSTicksToMilliseconds(t) (t)
static int acur=229,mcur=9,double_draw;
static Rect observed;
static Uint8 shown_alpha;
static void SDL_GetTextureBlendMode(SDL_Texture*t,SDL_BlendMode*p){*p=mcur;}
static void SDL_GetTextureAlphaMod(SDL_Texture*t,Uint8*p){*p=acur;}
static void SDL_SetTextureBlendMode(SDL_Texture*t,SDL_BlendMode m){mcur=m;}
static void SDL_SetTextureAlphaMod(SDL_Texture*t,Uint8 p){acur=p;}
static void SDL_RenderCopy(SDL_Renderer*r,SDL_Texture*t,Rect *src,Rect *dst){observed=*dst;shown_alpha=acur;double_draw++;}
""" +cut('enum { NOTCH_EDGE_HEIGHT=', 'static uint32_t notch_under_pixel') +cut('static Rect dock_summary_footer(', 'static Rect dock_link_button(')+cut('static Rect dock_card_action(', 'enum { DOCK_SUMMARY_ROWS=')+cut('typedef struct {uint64_t key;Rect visible;} DockVisibleTransfer;', 'static DockTransferPixels dock_pixels;')+cut('static bool dock_missing_area(', 'static void draw_dock_summary(const UiView *view)')+cut('enum { DOCK_EXIT_MS=','static bool dock_equal_rect(')+r"""
int main(void){
 static NotchCoverage mask[NOTCH_EDGE_HEIGHT][NOTCH_EDGE_WIDTH];
 notch_edge_coverage(mask);
 int fractional=0;
 for(int y=0;y<76;y++){
    int first=999;
    for(int x=0;x<NOTCH_EDGE_WIDTH;x++){
        NotchCoverage c=mask[y][x];assert(c.inner<=c.outer&&c.outer<=16);
        if(c.outer && first==999)first=x+NOTCH_EDGE_X;
        if(c.outer>0 && c.outer<16)fractional++;
    }
    assert(first!=999);
    if(y<=48){assert(first>=74);assert(WIDTH-first<=780);}
    if(y>=8&&y<50){assert(first==74);}
    if(y>=50 && y<75)assert(notch_left_edge(y)>=notch_left_edge(y+1));
 }
 assert(fractional>50);
 UiView v={DOCK_DOWNLOADS,1};assert(dock_detail_extent(&v)==249);
 Rect footer=dock_detail_footer(&v);assert(footer.x*2+footer.w==WIDTH&&footer.y>=251);
 v.count=3;assert(dock_detail_extent(&v)==416);
 footer=dock_detail_footer(&v);assert(footer.x*2+footer.w==WIDTH&&footer.y>404);
 Rect card={37,106,775,125};
 Rect test=dock_card_action(card,DOCK_PEER_TEST),drop=dock_card_action(card,DOCK_PEER_DROP);
 assert(test.w>=180&&drop.w>=180&&test.x+test.w+6<=drop.x && drop.x+drop.w<=card.x+card.w);
 DockTransferPixels prev={.count=2,.row={{513,{38,104,774,147}},{712,{38,257,774,147}}}};
 DockTransferPixels kept={.count=1,.row={{712,{38,104,774,147}}}};
 Rect out={0};assert(dock_missing_area(&prev,&kept,&out)&&out.y==104&&out.h==147);
 assert(!dock_missing_area(&prev,&prev,&out));
 DockTransferPixels empty={0};assert(dock_missing_area(&prev,&empty,&out)&&out.y==104&&out.h==300);
 int w=775,h=148;
 for(unsigned t=0;t<DOCK_EXIT_MS;t+=3){
   Rect result=dock_depart_box((Rect){38,104,774,147},t);
   assert(result.w<=w && result.h<=h && abs((result.x*2+result.w)-(38*2+774))<=1);
   w=result.w;h=result.h;
 }
 assert(w<45 && h<25);
 Rect from={38,257,774,147},to={38,104,774,147};
 assert(dock_gather_box(from,to,5,false).y==257);
 assert(dock_gather_box(from,to,310,false).y==104);
 return 0;
}
"""
with tempfile.TemporaryDirectory() as d:
 d=Path(d);(d/"check.c").write_text(code,"utf8");exe="check.exe" if os.name=="nt" else "check"
 subprocess.run(["cl","/nologo","/std:c11","/utf-8","check.c"] if shutil.which("cl") else ["cc","-std=c11","check.c","-lm","-o",exe],cwd=d,check=True)
 subprocess.run([str(d/exe)],cwd=d,check=True)
print("Mirrored 4x4 shoulder coverage/clock clearance, centered ZR, fitted actions, extent and GPU fade/restore passed.")
