"""Trace real rail activation and native compositor, including rapid retargets."""
from pathlib import Path
import os,shutil,tempfile,subprocess
root=Path(__file__).resolve().parents[1]
u=(root/'ui.c').read_text('utf8');m=(root/'main.c').read_text('utf8')
def cut(s,a,b):
    i=s.index(a);return s[i:s.index(b,i+len(a))]
route=cut(u,'static int workspace_scene_route(', '#include "experimental_display_ui.inc"')
handler=cut(m,'        int rail=ui_workspace_section(&view);','        if (!view.resting && !view.music_remove')
composite=cut(u,'    if(transition_local==3 || transition_local==4 || transition_local==15 || transition_local==CLOUD_ENTRANCE_TRANSITION){','    if(transition_local==10){')
assert 'if(view->workspace_nav)return 10000u+' not in u
assert 'saves_filter_busy()) return 13' not in u
assert 'workspace_painted_drawer==drawer_now&&workspace_painted_rail==rail_motion.px' in u
assert 'const bool retain=workspace_safe&&workspace_same&&same_route;' in u
assert 'workspace_entry_pending=cloud_entry_pending=false' in u
assert 'const bool interrupt=(workspace_inflight||cloud_inflight)&&redraw&&!same_route&&workspace_safe&&workspace_same;' in u
assert 'ws_freeze_slide(workspace_previous,canvas,WIDTH,zone,transition_direction,workspace_presented_elapsed)' in u
assert 'if(transition_local==3 || transition_local==4 || transition_local==15 || transition_local==CLOUD_ENTRANCE_TRANSITION)' in u
assert '&& !workspace_settled;' in u
assert 'if(cloud_entry_started||workspace_entry_started)transition_start=OSGetSystemTime();' in u
# Retained scene overlay guard now also excludes both notch transitions.
assert 'if(!gpu_notch_started&&!gpu_dock_tab_started&&!body_moving)draws+=draw_motions(renderer,start);' in u
assert 'if(!gpu_notch_started&&!gpu_dock_tab_started&&!body_moving)draws+=draw_motions(pad_renderer,start);' in u
assert 'music_scene_or_default(renderer,texture,previous_texture,view,scene_now,notch_present,start)' in u
assert 'music_scene_or_default(pad_renderer,pad_texture,pad_previous,view,scene_now,notch_present,start)' in u
assert 'if(!s||!(s->model.background_pixels||s->model.panel_pixels))return SDL_RenderCopy(out,tex,from,to);' in (root/'music_visualizer_ui.inc').read_text('utf8')
assert 'if(workspace_body_hit_blocked(x,y))return UI_NONE;' in u
source=r"""
#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include "gallery_slide.h"
#include "cloud_entrance.h"
typedef struct {
 bool settings_open,home,connections_open,history,sent_open,issues_open,files_open,gallery,saved,cloud_workspace,cloud;
 bool queue_open,update_notes_full,alerts_modal,update_confirm,music_remove,workspace_nav,dock_details;
 unsigned workspace_cursor,settings_page,cache_page,settings_selected,music_count;
 char settings_notice[4];
} UiView;
static UiView view;
static bool compact,sim_alerts,dirty;
enum{UI_NONE=-1,UI_NAV0=-20,UI_DRAWER_TOGGLE=-40,UI_QUEUE=-41,UI_DOCK_ALERTS=-42,
 UI_HOME=-50,UI_LOCAL=-51,UI_CLOUD=-52,UI_SAVED=-53,UI_FILES=-54,UI_GALLERY=-55,UI_HISTORY=-56,UI_SETTINGS=-57,
 UI_MUSIC_CUSTOM_PAGE=22,VPAD_BUTTON_MINUS=1,VPAD_BUTTON_ZL=2,VPAD_BUTTON_B=4,VPAD_BUTTON_A=8,VPAD_BUTTON_UP=16,VPAD_BUTTON_DOWN=32,SOUND_TAB=1};
"""+route+r"""
static int ui_workspace_section(const UiView*v){return workspace_scene_route(v);}
static bool ui_drawer_enabled(void){return compact;}
static unsigned audio_list_tracks(void){return 0;}
static void audio_play(int id){(void)id;}
static unsigned music_requested_exit;
static bool ui_music_custom_request_exit(UiView *v,unsigned destination){music_requested_exit=destination;v->workspace_nav=false;return true;}
static void open_section(int section){
 view.home=section==UI_HOME;view.connections_open=section==UI_LOCAL;
 view.cloud=view.cloud_workspace=section==UI_CLOUD;view.saved=section==UI_SAVED;
 view.files_open=section==UI_FILES;view.gallery=section==UI_GALLERY;view.history=section==UI_HISTORY;
}
static void event(int hit,unsigned buttons){
"""+handler+r"""
}
typedef WsRect SDL_Rect;typedef int SDL_Renderer;typedef int SDL_Texture;
static SDL_Texture old_tex=1,new_tex=2;
static int copied;
static SDL_Rect src[3],dst[3];
static int layer[3];
static void SDL_RenderCopy(SDL_Renderer*out,SDL_Texture*t,const SDL_Rect*s,const SDL_Rect*d){
 (void)out;assert(copied<3);layer[copied]=*t;if(s)src[copied]=*s;if(d)dst[copied]=*d;copied++;
}
static int music_scene_copy(SDL_Renderer*out,SDL_Texture*t,const SDL_Rect*s,const SDL_Rect*d){SDL_RenderCopy(out,t,s,d);return 0;}
static WsRect workspace_transition_zone;
static int transition_local=3,transition_direction;
static unsigned compose(unsigned elapsed){
 SDL_Renderer *renderer=NULL;SDL_Texture *texture=&new_tex,*previous_texture=&old_tex;
 copied=0;
"""+composite+r"""
 return 0;
}
enum{W=854,H=480};
static uint32_t old[W*H],fresh[W*H],expected[W*H],base[W*H],third[W*H];
static void init(unsigned a,unsigned b){
 for(int y=0;y<H;y++)for(int x=0;x<W;x++){
   old[y*W+x]=base[y*W+x]=(a<<24)|((unsigned)y<<10)|x;
   fresh[y*W+x]=(b<<24)|((unsigned)y<<10)|x;
   third[y*W+x]=0x7f000000u|((unsigned)y<<10)|x;
 }
}
static void expect_copy(const uint32_t*o,const uint32_t*n,WsSlideFrame f,WsRect z){
 memcpy(expected,o,sizeof(expected));
 const WsRect os=f.old_src,od=f.old_dst,ns=f.new_src,nd=f.new_dst;
 for(int y=0;y<od.h;y++)memcpy(expected+(od.y+y)*W+z.x,o+(os.y+y)*W+z.x,(size_t)z.w*4);
 for(int y=0;y<nd.h;y++)memcpy(expected+(nd.y+y)*W+z.x,n+(ns.y+y)*W+z.x,(size_t)z.w*4);
}
int main(void){
 for(int layout=0;layout<2;layout++){
   compact=layout;view=(UiView){.home=true};
   event(UI_NONE,VPAD_BUTTON_ZL);assert(view.workspace_nav&&view.workspace_cursor==0);
   event(UI_NONE,VPAD_BUTTON_DOWN);event(UI_NONE,VPAD_BUTTON_DOWN);
   assert(workspace_scene_route(&view)==0&&view.workspace_cursor==2);
   event(UI_NONE,VPAD_BUTTON_A);assert(workspace_scene_route(&view)==2);
   assert(ws_direction(0,2,50,CLOUD_WORKSPACE_SCENE)==1);
   /* A direct tap/IR chooses a page, not a hover. Classic releases focus
      after activation; compact can keep the overlay for the next choice. */
   event(UI_NAV0-1,0);assert(workspace_scene_route(&view)==1);
   assert(ws_direction(2,1,CLOUD_WORKSPACE_SCENE,14)==-1);
   event(UI_NAV0-7,0);assert(workspace_scene_route(&view)==7);
   view.settings_page=UI_MUSIC_CUSTOM_PAGE;event(UI_NAV0-3,0);
   assert(music_requested_exit==4&&workspace_scene_route(&view)==7&&view.settings_page==UI_MUSIC_CUSTOM_PAGE&&!view.workspace_nav);
   view.settings_page=0;
   event(UI_NAV0,0);assert(workspace_scene_route(&view)==0);
   assert(ws_direction(7,0,67,50)==-1);
   for(int open=0;open<=layout;open++){
     WsRect z=ws_zone(layout,open?162:0,46,W,H);
     workspace_transition_zone=z;
     assert(z.x==(layout?(open?208:48):162)&&z.y==49&&z.x+z.w==W&&z.y+z.h==H);
     for(int direction=-1;direction<=1;direction+=2){
       transition_direction=direction;int prev=-1;
       for(unsigned elapsed=0;elapsed<=WS_SLIDE_MS;elapsed++){
         WsSlideFrame f=ws_slide_frame(z,direction,elapsed);
         assert(f.old_dst.h+f.new_dst.h==z.h);
         assert(f.new_dst.h>=prev);prev=f.new_dst.h;
         assert(f.old_src.h==f.old_dst.h&&f.new_src.h==f.new_dst.h);
         assert(f.old_src.y>=z.y&&f.old_src.y+f.old_src.h<=H);
         assert(f.new_src.y>=z.y&&f.new_src.y+f.new_src.h<=H);
         assert((direction>0?f.old_dst.y+f.old_dst.h==f.new_dst.y:f.new_dst.y+f.new_dst.h==f.old_dst.y));
         assert(compose(elapsed)==(unsigned)(1+(f.old_dst.h>0)+(f.new_dst.h>0)));
         assert(layer[0]==old_tex);
         if(f.old_dst.h){assert(layer[1]==old_tex&&memcmp(&src[1],&f.old_src,sizeof(WsRect))==0&&memcmp(&dst[1],&f.old_dst,sizeof(WsRect))==0);}
         if(f.new_dst.h){int i=1+(f.old_dst.h>0);assert(layer[i]==new_tex&&memcmp(&src[i],&f.new_src,sizeof(WsRect))==0&&memcmp(&dst[i],&f.new_dst,sizeof(WsRect))==0);}
       }
       init(1,2);
       /* Every pixel matches the actual displayed disjoint source rows.
          Opposite retarget starts at frame zero with the SAME pixels. */
       WsSlideFrame f=ws_slide_frame(z,direction,61);
       expect_copy(base,fresh,f,z);ws_freeze_slide(old,fresh,W,z,direction,61);
       assert(!memcmp(old,expected,sizeof(old)));
       memcpy(base,old,sizeof(base));ws_freeze_slide(old,third,W,z,-direction,0);
       assert(!memcmp(old,base,sizeof(old)));
       /* A third destination while going in the opposite direction. */
       f=ws_slide_frame(z,-direction,89);
       expect_copy(base,third,f,z);ws_freeze_slide(old,third,W,z,-direction,89);
       assert(!memcmp(old,expected,sizeof(old)));
     }
     /* Horizontal full-workspace routing uses the same frozen chrome and
        exact contiguous native-scale partitions on both screens. */
     transition_local=15;
     for(int dir=-1;dir<=1;dir+=2){
       transition_direction=dir;
       for(unsigned m=0;m<=GS_SLIDE_MS;m++){
         WsSlideFrame f=gs_slide_frame(z,dir,m);
         assert(compose(m)==(unsigned)(1+(f.old_src.w>0)+(f.new_src.w>0)));
         assert(layer[0]==old_tex);
         assert(f.old_src.w+f.new_src.w==z.w);
         if(f.old_src.w)assert(layer[1]==old_tex&&!memcmp(&dst[1],&f.old_dst,sizeof(WsRect)));
         if(f.new_src.w){unsigned i=1+(f.old_src.w>0);assert(layer[i]==new_tex&&!memcmp(&dst[i],&f.new_dst,sizeof(WsRect)));}
       }
       transition_local=15;
     }
     /* Cloud entry uses the very same slices and the distinct transition
        ID. Cover every endpoint without a second dissolve/placeholder. */
     transition_local=CLOUD_ENTRANCE_TRANSITION;transition_direction=1;
     assert(CLOUD_ENTRANCE_TRANSITION!=12);
     assert(compose(100)==3&&src[1].x==z.x&&dst[2].x==z.x);
     transition_local=3;
     /* Dissolve utility remains valid for Gallery's genuine content fade. */
     for(int i=0;i<W*H;i++){old[i]=0x000000ff;fresh[i]=0xffffffff;}
     ws_freeze_dissolve(old,fresh,W,z,128);
     for(int y=0;y<H;y++)for(int x=0;x<W;x++)
       assert(old[y*W+x]==(y>=z.y&&x>=z.x?0x7f7f7fff:0x000000ff));
   }
 }
 bool pending=false;
 assert(!ws_repaint(true,true,true,42,WS_SLIDE_MS,true,&pending)&&pending);
 assert(!ws_repaint(true,true,true,88,WS_SLIDE_MS,false,&pending)&&pending);
 assert(ws_repaint(true,true,true,WS_SLIDE_MS,WS_SLIDE_MS,false,&pending)&&!pending);
 assert(!ws_repaint(true,true,true,60,WS_SLIDE_MS,true,&pending)&&pending);
 assert(ws_repaint(true,false,true,80,WS_SLIDE_MS,true,&pending)&&!pending);
 assert(!ws_repaint(true,true,true,70,WS_SLIDE_MS,true,&pending)&&pending);
 assert(ws_repaint(true,true,false,80,WS_SLIDE_MS,false,&pending)&&!pending);
 assert(ws_elapsed(100,120,WS_SLIDE_MS)==0);
 puts("Real rail activation and both native compositor layouts: directions, exact source/destination coverage, A->B->A/C interruption, Cloud route retarget, deferred refresh and clock bounds passed.");
}
"""
with tempfile.TemporaryDirectory() as d:
 p=Path(d);(p/'check.c').write_text(source,'utf8')
 exe='check.exe' if os.name=='nt' else 'check'
 cmd=['cl','/nologo','/std:c11','/utf-8','/I'+str(root),'check.c'] if shutil.which('cl') else ['cc','-std=c11','-I'+str(root),'check.c','-o',exe]
 subprocess.run(cmd,cwd=p,check=True);subprocess.run([str(p/exe)],cwd=p,check=True)
