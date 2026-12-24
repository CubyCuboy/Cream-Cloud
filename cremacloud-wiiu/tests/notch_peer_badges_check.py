"""Native hit geometry, simulation-only disconnect identity and optical badge placement."""
from pathlib import Path
import os,shutil,subprocess,tempfile
root=Path(__file__).resolve().parents[1]
u=(root/"ui.c").read_text("utf8");m=(root/"main.c").read_text("utf8")
def cut(a,b):
    i=u.index(a);return u[i:u.index(b,i+len(a))]
assert "dock_peer_card_touch(demo,r,row,x,y)" in u and "dock_peer_card_touch(view,r,i,x,y)" in u
assert "if(ui_dock_link_action(view,DOCK_PEER_DROP)!=UI_NONE)shortcut_state_id" in u
assert "notch_badge_text(badge,0xFFFFFFFF,text)" in u and "notch_badge_text(r,ink,n)" in u
assert "notch_badge_text((Rect){x+22" in u and "notch_badge_text(pct,ink,text)" in u
sim=m[m.index('/* Dedicated preview consumes every interaction'):m.index('int rail=ui_workspace_section')]
assert "demo_drop_open(id);" in sim and "view.notch_preview_probe_peer=id;" in sim
confirm=m[m.index("if(p->sim){"):m.index('#include "notice_input.inc"')]
assert "view.notch_preview_disconnected|=mask;" in confirm
assert confirm.index("view.notch_preview_disconnected|=mask;")<confirm.index("connection_finish_drop(pool,")
assert "view.notch_preview_ips^=1u<<id" in sim and "if(!view.lan_private_ips)" in sim
assert "connection_request_drop" not in sim and "send_queue_" not in sim and "buttons=0;hit=UI_NONE;" in sim
assert m.count('view.notch_preview_ips=view.notch_preview_disconnected=0')==2
assert "if(id==view->notch_preview_probe_peer" in u
source=r"""
#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include "preview_peers.h"
typedef struct{int x,y,w,h;}Rect;
static bool hover_probe;static Rect hover_probe_box;static int hover_x,hover_y;
typedef struct{bool notch_demo,lan_private_ips,hosting;size_t connection_count;}UiView;
enum{DOCK_PEER_TEST,DOCK_PEER_IP,DOCK_PEER_DROP,DOCK_SESSION_IP,DOCK_SESSION_CLOSE,DOCK_SESSION_STOP,DOCK_LINK_ACTION_COUNT};
enum{UI_NONE=-1,UI_TEST_LINK=-20,UI_DOCK_PEER_IP=-30,UI_DROP_LINK=-40,UI_LAN_SHOW_IP=-50,UI_ALL=-60,UI_STOP=-70,UI_DOCK_CARD_TEST0=-360,UI_DOCK_PEER_IP_ROW0=-292,UI_DOCK_CARD_DROP0=-364,WIDTH=854};
typedef struct{unsigned char r,g,b,a;}SDL_Color;typedef int TTF_Font;
enum{SDL_PIXELFORMAT_RGBA8888,HEIGHT=80};
typedef struct{int w,h,pitch;uint32_t*pixels;}SDL_Surface;
static SDL_Surface glyph;static uint32_t bits[32*24],canvas[WIDTH*HEIGHT];
static int renders;static TTF_Font font,*body_font=&font;
static SDL_Surface *TTF_RenderUTF8_Blended(TTF_Font*f,const char*t,SDL_Color c){
    ++renders;memset(bits,0,sizeof(bits));int l=*t=='1'?13:4,top=*t=='1'?7:3,w=(int)strlen(t)*3+2,h=*t=='1'?9:11;
    for(int y=top;y<top+h;++y)for(int x=l;x<l+w;++x)bits[32*y+x]=0xffffffff;
    glyph=(SDL_Surface){32,24,32*4,bits};return &glyph;
}
static SDL_Surface *SDL_ConvertSurfaceFormat(SDL_Surface*s,int format,int flag){return s;}
static void SDL_FreeSurface(SDL_Surface*s){}
static Rect sc_clip={0,0,WIDTH,HEIGHT};
static uint32_t over_text(uint32_t dst,uint32_t val,unsigned a){return val;}
static void centered_notch_label(int c,int l,int r,int y,int s,uint32_t color,const char*t){assert(0);}
""" + cut('enum { BADGE_MASK_SLOTS','static TTF_Font *body_font;') + cut('static bool contains(Rect rect, int x, int y)\n{','static const Rect sound_viewport') + cut('static Rect dock_card_action(','enum { DOCK_SUMMARY_ROWS') + cut('int ui_dock_link_action(','static const Rect dismiss_notice') + cut('static int dock_peer_card_touch(','static int ui_touch_at(int x,int y,const UiView *view);') + cut('static Rect badge_content_box(','static void notch_count_pill(') +r"""
int main(void){
    UiView v={.connection_count=3};
    for(int mode=0;mode<2;++mode){
      v.notch_demo=mode;
      assert(ui_dock_link_action(&v,DOCK_SESSION_CLOSE)==UI_ALL);
      if(mode){v.hosting=true;assert(ui_dock_link_action(&v,DOCK_SESSION_STOP)==UI_NONE);v.hosting=false;}
      for(unsigned row=0;row<2;++row){
        Rect r={37,106+132*(int)row,775,125},drop=dock_card_action(r,DOCK_PEER_DROP),test=dock_card_action(r,DOCK_PEER_TEST),ip=dock_card_action(r,DOCK_PEER_IP);
        assert(test.x+test.w<drop.x);
        assert(dock_peer_card_touch(&v,r,row,drop.x+drop.w/2,drop.y+drop.h/2)==UI_DOCK_CARD_DROP0-(int)row);
        assert(dock_peer_card_touch(&v,r,row,test.x+2,test.y+2)==UI_DOCK_CARD_TEST0-(int)row);
        assert(dock_peer_card_touch(&v,r,row,ip.x+2,ip.y+2)==UI_DOCK_PEER_IP_ROW0-(int)row);
        v.lan_private_ips=true;
        assert(dock_peer_card_touch(&v,r,row,ip.x+2,ip.y+2)==UI_NONE);
        assert(ui_dock_link_move(&v,DOCK_PEER_TEST,1,0)==DOCK_PEER_DROP);
        v.lan_private_ips=false;
      }
    }
    unsigned removed=0;
    assert(preview_peer_id(1,removed,2)==PREVIEW_PEER_LIMIT);
    assert(preview_peer_disconnect(4,&removed,1) && removed==2);
    assert(preview_peer_id(4,removed,1)==2 && preview_peer_id(4,removed,0)==0);
    assert(preview_peer_disconnect(4,&removed,0)&&preview_peer_id(4,removed,0)==2);
    assert(preview_peer_disconnect(4,&removed,0)&&!preview_peer_disconnect(4,&removed,0));
    assert(preview_peer_id(1,0,1)==1); /* a fresh scenario restores fixtures */
    const Rect cases[]={{6,25,22,17},{14,9,27,20},{6,3,18,19},{5,3,22,19},{46,7,30,35},{5,6,15,10}};
    const char *names[]={"1","20","4","9+","105","100%"};
    for(unsigned i=0;i<6;++i){
        Rect b=cases[i];memset(canvas,0,sizeof(canvas));notch_badge_text(b,0xffffffff,names[i]);
        int l=WIDTH,r=-1,t=HEIGHT,d=-1;for(int y=0;y<HEIGHT;++y)for(int x=0;x<WIDTH;++x)if(canvas[y*WIDTH+x]){
          if(x<l)l=x;if(x>r)r=x;if(y<t)t=y;if(y>d)d=y;
        }
        assert(l>=b.x+1&&r<b.x+b.w-1&&t>=b.y+1&&d<b.y+b.h-1);
        assert(abs((l-b.x)-(b.x+b.w-1-r))<=1&&abs((t-b.y)-(b.y+b.h-1-d))<=1);
        int n=renders;notch_badge_text(b,0xffffffff,names[i]);assert(renders==n);
    }
    return 0;
}
"""
with tempfile.TemporaryDirectory() as d:
 p=Path(d);(p/'check.c').write_text(source,'utf8');exe='check.exe' if os.name=='nt' else 'check'
 subprocess.run(['cl','/nologo','/std:c11','/utf-8','/I'+str(root),'check.c'] if shutil.which('cl') else ['cc','-std=c11','-I'+str(root),'check.c','-o',exe],cwd=p,check=True)
 subprocess.run([str(p/exe)],cwd=p,check=True)
print("Mock/live peer actions and identity, isolated sample drop, measured badge pixels and cache passed.")
