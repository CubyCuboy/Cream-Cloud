"""Actual empty inbox renderer: one centered card, bell and close, no ghost rows."""
from pathlib import Path
import tempfile, subprocess, shutil, os
root=Path(__file__).resolve().parents[1]
ui=(root/'ui.c').read_text('utf8')
def cut(a,b):
    start=ui.index(a);return ui[start:ui.index(b,start)]
geo=cut('enum { ALERT_VIEWS=','static const Rect restore_leave=')
panel=cut('static void draw_notice_empty(', 'static void draw_issues(')
semantic=cut('static uint32_t icon_mix(uint32_t from, uint32_t to, unsigned amount)', 'typedef struct { uint16_t x,y,width; uint8_t shade; } VisualRun;')
modal=cut('static void draw_alerts_modal(', 'static void draw_drop(')
assert 'if(v->alerts_modal)return v->inbox.popup||!ui_alert_item_count(v)?SC_NONE:SC_ALERTS;' in ui
assert 'draw_notice_empty((Rect){36,157,782,188},!dock&&view->issue_filter&&view->issue_count);' in ui
code=r"""
#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <string.h>
#include <stdio.h>
#include "ui.h"
#include "localization.h"
typedef struct {int x,y,w,h;} Rect;
enum {ICON_BELL,ICON_CHECK,ICON_TRAY,NV_WARNING,NV_OPEN,NV_CLOSED,NV_BIN,NV_WAIT,SC_ALERTS};
static unsigned sc_extra;
static Rect sc_clip;
static uint32_t cream=0xffeeddff,border=0x978877ff,accent=0x553322ff,ink=0x112233ff,muted=0x556677ff,beige=0x998877ff;
static bool english,dark_mode;
const char *cc_text(CcTextId id){
 switch(id){
#define CC_ITEM(id,num,es,en) case id:return english?en:es;
#include "localization_catalog.inc"
#undef CC_ITEM
 default:return "";
 }
}
const char *cc_tr(const char *s){return s;}
static Rect cards[32],pills[32],bells[32],closes[32];
static unsigned card_n,pill_n,bell_n,close_n,center_n,scroll_n,probe_n;
static const char *centered[4];static int center_x[4],center_y[4],center_left[4],center_right[4];
static uint32_t card_fill[32],card_edge[32],bell_tone[32],center_color[4];
static bool eq(Rect a,Rect b){return a.x==b.x&&a.y==b.y&&a.w==b.w&&a.h==b.h;}
static bool inside(Rect a,Rect b){return b.x>=a.x&&b.y>=a.y&&b.x+b.w<=a.x+a.w&&b.y+b.h<=a.y+a.h;}
static void notice_frost(Rect b,unsigned a){(void)b;(void)a;}
static void card(Rect b,uint32_t edge,uint32_t fill){assert(card_n<32);cards[card_n]=b;card_fill[card_n]=fill;card_edge[card_n++]=edge;}
static void pill(Rect b,int rad,uint32_t fill){assert(pill_n<32);pills[pill_n++]=b;}

static void action_icon(int x,int y,int size,unsigned icon,uint32_t tone){
 if(icon==ICON_BELL){bell_tone[bell_n]=tone;bells[bell_n++]=(Rect){x,y,size*8,size*8};}
}
static void centered_notch_label(int c,int l,int r,int y,int size,uint32_t color,const char *s){
 assert(center_n<4);center_x[center_n]=c;center_y[center_n]=y;center_left[center_n]=l;center_right[center_n]=r;
 center_color[center_n]=color;centered[center_n++]=s;
}
static void fit_label(int x,int y,int w,int size,uint32_t c,const char *s){}
static void cloud_wrap(int x,int y,int w,int size,uint32_t c,const char*s,int n){}
static void cloud_top_label(int x,int y,int w,int size,uint32_t c,const char*s){}
static void notice_symbol(int x,int y,unsigned type,uint32_t tone){}
static unsigned notice_symbol_size(unsigned t){return 32;}
static unsigned notice_event_icon(const TransferIssue *issue,NoticeRow row){return ICON_TRAY;}
static void notice_button_label(Rect b,CcTextId id,bool enabled){
 assert(enabled);if(id==CC_TX_B_CLOSE_0204)closes[close_n++]=b;
}
static void dim_zone(Rect b,uint32_t t,int fade){}
static void shortcut_id(Rect b,CcTextId id){}
static void shortcut_state_id(Rect b,CcTextId id,bool state){}
static void draw_notice_probe(const UiView *v){++probe_n;}
static CcTextId inbox_action_label(unsigned a){return CC_TX_NC_OPTIONS;}
static unsigned inbox_row_capabilities(const UiView *v,NoticeRow r,unsigned k){return 0;}
NoticeRow ui_inbox_row(const UiView *v,unsigned i){return (NoticeRow){.id=i+1,.kind=NC_INFO};}
static size_t sc_open(int kind,Rect clip,int pitch,int cols,int rows,int offset,unsigned n,size_t first){
 assert(n>0&&kind==SC_ALERTS);++scroll_n;sc_clip=clip;return first;
}
static Rect sc_box(Rect b){return b;}
static void sc_close(void){}
"""+semantic+geo+panel+modal+r"""
static void reset(void){card_n=pill_n=bell_n=close_n=center_n=scroll_n=probe_n=0;}
static void empty_frame(UiView *v){
 reset();draw_alerts_modal(v);
 assert(card_n==3&&pill_n==1&&bell_n==2&&close_n==1&&center_n==2&&scroll_n==0);
 assert(eq(cards[0],alerts_panel));Rect empty=cards[1];
 assert(inside(alerts_clip,empty)&&inside(empty,pills[0])&&inside(pills[0],bells[1]));
 assert(pills[0].x*2+pills[0].w==empty.x*2+empty.w);
 assert(bells[1].x*2+bells[1].w==empty.x*2+empty.w);
 for(unsigned i=0;i<2;++i){
   assert(center_x[i]*2==empty.x*2+empty.w&&center_left[i]+center_right[i]==empty.x*2+empty.w);
   assert(center_y[i]>pills[0].y+pills[0].h&&center_y[i]<empty.y+empty.h);
 }
 assert(center_y[1]-center_y[0]>=22);
 assert(centered[0]==cc_text(CC_TX_NO_NOTIFICATIONS_0957)&&centered[1]==cc_text(CC_TX_NC_EMPTY_HINT));
 assert(center_color[0]==ink&&center_color[1]==muted&&bell_tone[1]==accent);
 assert(card_fill[1]==cream&&card_edge[1]==border);
 assert(eq(cards[2],closes[0])&&eq(closes[0],alert_foot_for(true,NC_BACK)));
 assert(closes[0].y>empty.y+empty.h&&painted_alerts_empty&&painted_foot_buttons==(1u<<NC_BACK));
 for(unsigned i=0;i<=ISSUE_LIMIT;++i)assert(!painted_row_buttons[i]&&!painted_notices[i]);
}
int main(void){
 UiView v={.alerts_modal=true};
 empty_frame(&v);english=true;empty_frame(&v);
 v.notch_demo=true;empty_frame(&v); /* simulated view uses precisely same renderer */
 // Different palette exercises the theme roles, not a hardcoded gray card.
 cream=0x191919ff;border=0x555555ff;accent=0xffaa88ff;ink=0xffffffFF;muted=0xaaaaaaff;dark_mode=true;
 empty_frame(&v);
 // A real in-flight probe is still shown even if its error notification has resolved.
 v.inbox.popup=NP_PROBE;reset();draw_alerts_modal(&v);
 assert(probe_n==1&&painted_alerts_empty&&painted_foot_buttons==(1u<<NC_BACK));
 v.inbox.popup=NP_ACTIONS;empty_frame(&v);v.inbox.popup=NP_DELETE;empty_frame(&v);
 v.inbox.popup=NP_NONE;v.issue_count=1;reset();draw_alerts_modal(&v);
 assert(!painted_alerts_empty&&scroll_n==1&&center_n==0&&painted_notices[0]&&painted_row_buttons[0]);
 assert(painted_foot_buttons&(1u<<NC_ALL));
 assert(card_fill[1]==cream&&card_edge[1]==accent);
 // Draw the same actual notification with a recorded error, both focused
 // and not focused. Its surface is mixed (never solid red), contour is
 // semantic, and the same check covers light and dark palettes.
 for(unsigned light=0;light<2;++light){
   if(light){dark_mode=false;cream=0xffeeddff;border=0x978877ff;accent=0x553322ff;}
   v.issues[0].notice_error=true;v.inbox.footer=false;reset();draw_alerts_modal(&v);
   uint32_t focus_fill=card_fill[1];
   assert(card_edge[1]==theme_error()&&focus_fill==error_surface(cream,true));
   assert(focus_fill!=cream&&focus_fill!=theme_error());
   v.inbox.footer=true;reset();draw_alerts_modal(&v);
   assert(card_edge[1]==icon_mix(border,theme_error(),105));
   assert(card_fill[1]==error_surface(cream,false)&&card_fill[1]!=focus_fill&&card_fill[1]!=theme_error());
 }
 v.inbox.footer=false;v.issues[0].notice_error=false;
 v.issue_count=0;empty_frame(&v); /* clears all stale rows on transition */
 reset();draw_notice_empty((Rect){36,157,782,188},true);
 assert(centered[0]==cc_text(CC_TX_NC_EMPTY_FILTER)&&centered[1]==cc_text(CC_TX_NC_EMPTY_FILTER_HINT));
 assert(card_n==1&&pill_n==1&&bell_n==1&&close_n==0);
 puts("Empty real/simulated inbox renderer, theme roles, centered icon/title, single dismissal, filtered empty copy and probe preserved.");
}
"""
with tempfile.TemporaryDirectory() as tmp:
    p=Path(tmp);(p/'check.c').write_text(code,'utf8');exe='check.exe' if os.name=='nt' else 'check'
    cmd=['cl','/nologo','/std:c11','/utf-8','/I'+str(root),'check.c'] if shutil.which('cl') else ['cc','-std=c11','-I'+str(root),'check.c','-o',exe]
    subprocess.run(cmd,cwd=p,check=True);subprocess.run([str(p/exe)],cwd=p,check=True)
