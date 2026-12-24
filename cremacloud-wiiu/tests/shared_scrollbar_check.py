"""Render + hit-test the actual shared rail; no page-local duplicate paint."""
from pathlib import Path
import os, shutil, tempfile, subprocess
root=Path(__file__).resolve().parents[1]
ui=(root/'ui.c').read_text('utf8')
debug=(root/'debug_ui.inc').read_text('utf8')
main=(root/'main.c').read_text('utf8')
assert 'static void dock_rail(' not in ui and 'draw_gallery_scroll(' not in ui
assert 'gallery_scroll_rail(' not in ui
for old in ('Rect bar={810,alerts_clip.y','pill((Rect){842,APP_DOC_TOP','pill((Rect){809,223,7,height}', 'pill((Rect){829,212,9,CONNECTION_DOC_H}', 'pill((Rect){829,156,9,CACHE_DOC_H}', 'Rect track={742,149,8,','const Rect rail={740,158,6,167}', 'pill((Rect){843,144,4,275}'):
    assert old not in ui, old
assert 'pill(debug_rail' not in debug and 'contains(debug_rail,x,y)' not in debug
assert 'if(ui_scroll_handle_at(view,x,y))return UI_NONE;' in ui
assert 'if(ir.held || ir.grabbing)' in main
assert 'ir_hold_target=UI_NONE;ir_issue_serial=0;ir_gallery.path[0]=0;' in main
a=ui.index('static unsigned draw_shared_scroll(SDL_Renderer *out,const UiView *v)')
b=ui.index('static unsigned draw_rest_wave',a)
paint=ui[a:b]
code=r"""
#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include <string.h>
#include <assert.h>
#include <math.h>
typedef struct{int x,y,w,h;} Rect;
typedef struct{bool visible;int x,y;} Pointer;
typedef struct{bool accepted;int x,y;} TouchFx;
typedef struct{int k,ctx;Pointer controller_pointer;TouchFx touch_fx;} UiView;
typedef void SDL_Renderer;
enum{WIDTH=854,HEIGHT=480};
static const uint32_t border=1,accent=2,ink=3;
typedef struct{Rect r;uint32_t color;} Stroke;
static Stroke painted[3];static unsigned calls;
static void audio_scroll_step(bool h,int d){(void)h;(void)d;}
#include "scroll_viewport.inc"
static int sc_scope(const UiView *v){return v->k;}
static int sc_context(const UiView *v){return v->ctx;}
static unsigned OSGetSystemTime(void){return 0;}
static bool gallery_scroll_visible(const UiView *v){return false;}
static int gallery_scroll_interpolated(unsigned t){return 0;}
static void pill(Rect r,int rad,uint32_t c){assert(calls<3&&r.w>0&&r.h>0);painted[calls++]=(Stroke){r,c};}
static void lan_render_fill(SDL_Renderer *out,Rect r,uint32_t c){pill(r,0,c);}
""" + paint + r"""
static void draw_test(UiView *v,Rect r,int visible,int count,bool horizontal){
 int per=1,pitch=30;
 sc_open(v->k,r,pitch,per,visible,horizontal,count,0);sc_close();
 bool overflow=count>visible;
 calls=0;assert(draw_shared_scroll((SDL_Renderer*)1,v)==(overflow?2:0));
 assert(calls==(overflow?2:0)); /* exactly one track plus one thumb */
 if(!overflow)return;
 Rect rail=sc_track(v->k,&r),thumb=sc_rail_thumb(v->k,false);
 assert(!memcmp(&rail,&painted[0].r,sizeof(Rect)) && painted[0].color==border);
 assert(!memcmp(&thumb,&painted[1].r,sizeof(Rect)) && painted[1].color==accent);
 int x=horizontal?rail.x+4:rail.x+2,y=horizontal?rail.y+2:rail.y+4;
 v->controller_pointer=(Pointer){true,x,y};calls=0;
 assert(draw_shared_scroll((SDL_Renderer*)1,v)==3&&calls==3);
 assert(painted[1].r.w==(horizontal?thumb.w:thumb.w+8)&&painted[1].r.h==(horizontal?thumb.h+8:thumb.h));
 assert(ui_scroll_handle_at(v,x,y));
 assert(ui_scroll_begin(v,2,x,y,1));
 int oldx=x,oldy=y;
 x=horizontal?rail.x+rail.w+50:20;y=horizontal?200:rail.y+rail.h+90;
 assert(ui_scroll_lock_pointer(2,&x,&y));
 assert(horizontal?y==rail.y+rail.h/2:x==rail.x+rail.w/2);
 assert(ui_scroll_drag(2,x,y,30)&&sc_pan.p==sc_pan.limit);
 assert(ui_scroll_release(2,31,false)&&!sc_pan.down&&sc_pan.v==0);
 assert(!ui_scroll_lock_pointer(2,&x,&y));
 sc_reset();v->controller_pointer=(Pointer){0};
 calls=0;assert(draw_shared_scroll(NULL,v)==2&&calls==2);
 /* Software/capture follows the same single geometry. */
 v->touch_fx=(TouchFx){true,oldx,oldy};calls=0;
 assert(draw_shared_scroll(NULL,v)==3&&calls==3);v->touch_fx=(TouchFx){0};
}
int main(void){
 UiView v={SC_INPUT_SETTINGS,1};
 draw_test(&v,(Rect){168,145,654,280},4,8,false);
 v.k=SC_CONNECTION_SETTINGS;draw_test(&v,(Rect){48,212,770,214},4,9,false);
 v.k=SC_FILES;draw_test(&v,(Rect){36,223,765,164},4,9,false);
 v.k=SC_FILES;draw_test(&v,(Rect){36,223,765,164},4,4,false);
 v.k=SC_DOCK_PEER;draw_test(&v,(Rect){37,106,775,257},2,9,false);
 v.k=SC_ROCKOLA;draw_test(&v,(Rect){102,149,634,234},5,30,false);
 v.k=SC_NOTES_FULL;draw_test(&v,(Rect){92,116,597,256},5,12,false);
 assert(!ui_scroll_handle_at(&v,740,152)&&!ui_scroll_handle_at(&v,740,331)); /* both physical arrow buttons untouched */
 assert(sc_track(v.k,&sc_z[v.k].r).x==740);
 v.k=SC_ACCOUNTS;draw_test(&v,(Rect){169,140,669,251},4,12,true);
 v.k=SC_ALERTS;draw_test(&v,(Rect){50,90,757,240},4,14,false);
 v.k=SC_GALLERY;draw_test(&v,(Rect){48,164,797,234},6,60,false);
 /* Retain pixel-precise thumb position on press (no first-frame jump). */
 v.k=SC_FILES;sc_open(v.k,(Rect){36,223,765,164},42,1,4,0,5000,0);sc_close();
 assert(ui_scroll_begin(&v,2,200,300,100));
 assert(ui_scroll_drag(2,200,240,120));ui_scroll_release(2,121,true);
 Rect th=sc_rail_thumb(v.k,false);
 int x=th.x+2,y=th.y+4;float before=sc_pan.p;
 assert(ui_scroll_begin(&v,2,x,y,150));
 assert(sc_pan.p==before);
 assert(ui_scroll_lock_pointer(2,&x,&y));ui_scroll_drag(2,x,y,151);
 assert(fabsf(sc_pan.p-before)<0.1f);
 assert(ui_scroll_release(2,152,false));sc_reset();
 /* Continuous pixel document must not remap an option to its first row. */
 v.k=SC_SETTINGS_OTHER;sc_open(v.k,(Rect){168,145,654,280},1,1,280,0,850,0);sc_close();
 assert(ui_scroll_begin(&v,1,400,250,200));
 assert(ui_scroll_drag(1,400,180,220));ui_scroll_release(1,230,true);
 x=400;y=360;assert(!sc_map(&v,&x,&y)&&y==360);
 /* A live view can remove its list between frames without a new sc_open.
  * Holding the old handle cannot divide by zero or release-click a row. */
 sc_reset();v.k=SC_FILES;
 sc_open(v.k,(Rect){36,223,765,164},42,1,4,0,40,0);sc_close();
 assert(ui_scroll_begin(&v,2,811,230,270));
 memset(&sc_z[v.k],0,sizeof(ScZone));x=400;y=280;
 assert(!ui_scroll_lock_pointer(2,&x,&y));
 assert(ui_scroll_drag(2,x,y,280)&&ui_scroll_release(2,281,false));
 /* A modal invalidates this zone; release never clicks a hidden row. */
 sc_reset();assert(!ui_scroll_lock_pointer(1,&x,&y));v.k=SC_NONE;
 calls=0;assert(draw_shared_scroll((SDL_Renderer*)1,&v)==0&&!calls&&!ui_scroll_handle_at(&v,831,180));
 return 0;
}
"""
with tempfile.TemporaryDirectory() as tmp:
    p=Path(tmp);(p/'check.c').write_text(code,encoding='utf-8')
    exe='check.exe' if os.name=='nt' else 'check'
    cmd=['cl','/nologo','/utf-8','/std:c11','/I'+str(root),'check.c'] if shutil.which('cl') else ['cc','-std=c11','-I',str(root),'check.c','-lm','-o',exe]
    subprocess.run(cmd,cwd=p,check=True);subprocess.run([str(p/exe)],cwd=p,check=True)
print('Each shared rail: one track, one thumb, optional grip mark, same hit target on TV/DRC/software; clamped drag, no jump, inert overflow-free view.')