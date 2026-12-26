"""A complete Cloud workspace and all 16 real skeleton shapes share one entrance."""
from pathlib import Path
import shutil,subprocess,tempfile,os
root=Path(__file__).resolve().parents[1]
ui=(root/'ui.c').read_text('utf8')
main=(root/'main.c').read_text('utf8')
drive=(root/'drive.c').read_text('utf8')
def cut(s,a,b):
 i=s.index(a);return s[i:s.index(b,i+len(a))]
def fn(s,a):
 i=s.index(a);return s[i:s.index('\n}',i)+3]
workspace=fn(ui,'static bool cloud_current_workspace(')+fn(ui,'static bool cloud_waiting_workspace(')
paint=fn(ui,'static void cloud_skeleton_block(')
batch=fn(ui,'static unsigned draw_cloud_skeletons(')
blend=cut(ui,'    if(transition_local==3 || transition_local==4 || transition_local==15 || transition_local==CLOUD_ENTRANCE_TRANSITION){','    if(transition_local==10){')
library=cut(ui,'static void draw_cloud_library(','\nstatic ')
page=fn(ui,'static int page_id(')
assert 'if(cloud_current_workspace(view,drive))return CLOUD_WORKSPACE_SCENE;' in page
assert 'if(cloud_waiting_workspace(view,drive))' in ui
assert 'const bool loading=drive_cloud_loading()||cloud_waiting_workspace(view,d)' in library
assert 'cloud_skeleton_block(' in library and ' skeleton_block(' not in library
assert library.count('cloud_skeleton_block(')==7 # count 1, 3 per row ×4, detail 3.
assert 'if(!loading && view->cloud_inspect' in library
assert 'const char *folder=!loading&&d->page==DRIVE_CLOUD' in library
assert 'cloud_entry_pending' in ui and 'gpu_notch_pending_redraw|=cloud_entry_pending' in ui
assert 'if(cloud_entry_started||workspace_entry_started)transition_start=OSGetSystemTime()' in ui
assert 'music_scene_or_default(renderer,texture,previous_texture,view,scene_now,notch_present,start)' in ui
assert 'music_scene_or_default(pad_renderer,pad_texture,pad_previous,view,scene_now,notch_present,start)' in ui
assert 'gpu_dock_tab_started?composite_dock_tab(out,scene,prior,tab_now):copy_scene(out,scene,prior,now)' in ui
assert 'draw_cloud_skeletons(renderer,view,scene_now)' in ui and 'draw_cloud_skeletons(pad_renderer,view,scene_now)' in ui
assert 'section == UI_SAVED || section == UI_RECEIVED' in main
assert 'saves_poll_icons() && save_catalog_visible' in main and 'saves_open();' in drive
fixture=r"""
#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "cloud_entrance.h"
#include "gallery_slide.h"
static WsRect workspace_transition_zone;
typedef struct{int x,y,w,h;} Rect;
typedef Rect SDL_Rect;
typedef unsigned char Uint8;
typedef int SDL_BlendMode;
typedef int SDL_Renderer;
typedef struct {unsigned alpha;int blend;} SDL_Texture;
enum {SDL_BLENDMODE_BLEND=1,DRIVE_CLOUD=1,NOTCH_REDUCE_MOTION=64};
typedef struct {bool cloud,cloud_workspace,cloud_progress,drive_rename_open,queue_open,alerts_modal,delete_dialog,offer_open,workspace_nav;} UiView;
typedef struct {bool linked,pending,slot_source,slot_review,restoring,restore_finished,upload_prompt,detail;unsigned page;} DriveView;
static bool listing;
static bool drive_cloud_loading(void){return listing;}
static bool compact_drawer,capture,dark_mode;
static struct {int px;} rail_motion;
static unsigned notch_options,current_theme,solid_style;
static unsigned transition_start,transition_local=CLOUD_ENTRANCE_TRANSITION;
static SDL_Renderer output,*renderer=&output;
static Rect cloud_skeletons[CLOUD_SKELETON_LIMIT];static unsigned cloud_skeleton_count;
typedef unsigned OSTime;
#define OSTicksToMilliseconds(v) (v)
static void *appearance_material_palette(unsigned t,bool d,unsigned s){return NULL;}
static uint32_t appearance_skeleton(void*p,unsigned ms){return 0x444455ff+((ms%5)<<24);}
static unsigned painted,groups,rects,copies;
static SDL_Texture a={255,0},b={255,0};
static SDL_Texture *copied[3];static SDL_Rect copied_src[3],copied_dst[3];static int transition_direction=1;
static void pill(Rect r,int radius,uint32_t c){++painted;}
static void SDL_SetRenderDrawColor(SDL_Renderer *r,unsigned a,unsigned b,unsigned c,unsigned d){}
static void SDL_RenderFillRects(SDL_Renderer *r,const SDL_Rect *boxes,int n){
 ++groups;rects=(unsigned)n;for(int i=0;i<n;i++)assert(boxes[i].w>0&&boxes[i].h>0);
}
static void SDL_RenderCopy(SDL_Renderer *r,SDL_Texture *t,const SDL_Rect*src,const SDL_Rect*dst){
 assert(copies<3);
 if(copies==0)assert(!src&&!dst);
 else {assert(src&&dst);copied_src[copies]=*src;copied_dst[copies]=*dst;}
 copied[copies++]=t;
}
/* Same non-Music branch of the scoped actual compositor copy. */
#define music_scene_copy SDL_RenderCopy
static void SDL_GetTextureBlendMode(SDL_Texture*t,SDL_BlendMode*m){*m=t->blend;}
static void SDL_GetTextureAlphaMod(SDL_Texture*t,Uint8*a){*a=t->alpha;}
static void SDL_SetTextureBlendMode(SDL_Texture*t,SDL_BlendMode m){t->blend=m;}
static void SDL_SetTextureAlphaMod(SDL_Texture*t,Uint8 a){t->alpha=a;}
"""+workspace+"\n"+paint+"\n"+batch+r"""
static unsigned composite(unsigned elapsed){
 SDL_Texture *texture=&a,*previous_texture=&b;
"""+blend+r"""
 return 0;
}
int main(void){
 UiView v={.cloud=true,.cloud_workspace=true};DriveView d={.linked=true,.page=0};
 assert(cloud_current_workspace(&v,&d));assert(cloud_waiting_workspace(&v,&d));
 listing=true;d.detail=true;assert(cloud_current_workspace(&v,&d)&&cloud_waiting_workspace(&v,&d));
 d.page=DRIVE_CLOUD;d.detail=false;assert(cloud_current_workspace(&v,&d)&&cloud_waiting_workspace(&v,&d));
 listing=false;assert(cloud_current_workspace(&v,&d)&&!cloud_waiting_workspace(&v,&d));
 d.pending=true;assert(!cloud_current_workspace(&v,&d));d.pending=false;
 d.restoring=true;assert(!cloud_current_workspace(&v,&d));d.restoring=false;
 d.slot_source=true;assert(!cloud_current_workspace(&v,&d));d.slot_source=false;
 d.detail=true;assert(!cloud_current_workspace(&v,&d));d.detail=false;
 v.cloud_progress=true;assert(!cloud_current_workspace(&v,&d));v.cloud_progress=false;
 bool pending=false;
 assert(!cloud_entrance_repaint(true,true,30,true,&pending)&&pending);
 assert(!cloud_entrance_repaint(true,true,80,false,&pending)&&pending);
 assert(cloud_entrance_repaint(true,true,CLOUD_ENTRANCE_MS,false,&pending)&&!pending);
 assert(!cloud_entrance_repaint(true,true,20,true,&pending)&&pending);
 assert(cloud_entrance_repaint(false,false,40,false,&pending)&&!pending);
 unsigned old=255;
 for(unsigned i=0;i<=CLOUD_ENTRANCE_MS;++i){
  unsigned alpha=cloud_entrance_old_alpha(i);assert(alpha<=old);old=alpha;
 }
 assert(cloud_entrance_old_alpha(0)==255&&cloud_entrance_old_alpha(CLOUD_ENTRANCE_MS)==0);
 workspace_transition_zone=ws_zone(false,0,46,854,480);
 assert(CLOUD_ENTRANCE_TRANSITION!=12);
 copies=0;assert(composite(100)==3&&copies==3&&copied[0]==&b&&copied[1]==&b&&copied[2]==&a);
 WsSlideFrame frame=ws_slide_frame(workspace_transition_zone,transition_direction,100);
 assert(copied_dst[1].y==frame.old_dst.y&&copied_dst[2].y==frame.new_dst.y);
 assert(copied_src[1].h+copied_src[2].h==workspace_transition_zone.h);
 assert(copied_dst[1].y+copied_dst[1].h==copied_dst[2].y);
 for(unsigned i=0;i<16;++i)cloud_skeleton_block((Rect){100,100+i*5,40,8});
 assert(painted==16&&cloud_skeleton_count==16);
 transition_start=1;assert(!draw_cloud_skeletons(renderer,&v,100)&&!groups);
 transition_start=0;assert(draw_cloud_skeletons(renderer,&v,250)==1&&groups==1&&rects==16);
 compact_drawer=true;v.workspace_nav=true;assert(!draw_cloud_skeletons(renderer,&v,300)&&groups==1);
 v.workspace_nav=false;v.alerts_modal=true;assert(!draw_cloud_skeletons(renderer,&v,400)&&groups==1);
 v.alerts_modal=false;notch_options=NOTCH_REDUCE_MOTION;assert(!draw_cloud_skeletons(renderer,&v,500)&&groups==1);
 puts("Cloud: stable requested workspace, single two-texture vertical workspace entrance, one batch of all 16 skeleton shapes, deferred repaint and modal fences.");
}
"""
with tempfile.TemporaryDirectory() as td:
 p=Path(td);(p/'check.c').write_text(fixture,'utf8')
 cmd=['cl','/nologo','/std:c11','/utf-8','/I'+str(root),'check.c'] if shutil.which('cl') else ['cc','-std=c11','-I',str(root),'check.c','-o','check']
 subprocess.run(cmd,cwd=p,check=True)
 subprocess.run([str(p/('check.exe' if os.name=='nt' else 'check'))],cwd=p,check=True)
