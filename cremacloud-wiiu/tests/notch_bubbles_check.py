"""Host tests for real visual kernels, ID-based membership, and clean per-output restoration."""
from pathlib import Path
import os,subprocess,tempfile,shutil
r=Path(__file__).resolve().parents[1];s=(r/'ui.c').read_text('utf8')
def part(a,b):
 i=s.index(a);return s[i:s.index(b,i+len(a))]
assert 'clean_warning_rows=dock_pixels;swap_scene_buffers()' in s
assert 'if(!kept_warning)swap_scene_buffers()' in s and 'if(!warning_open){previous_scope=scope' in s
assert 'dock_exit_layer(renderer,texture,previous_texture' in s and 'dock_exit_layer(pad_renderer,pad_texture,pad_previous' in s
assert 'draw_link_strength(585,249,0,!d->auth_error)' in s and 'draw_link_strength(757,303,view->verification==1 && measured?' in s
assert 'MOTION_SIGNAL_SCAN' in s and 'if(!checking){draw_connection_bars(x,y,bars);return;}' in s
src=r"""
#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include <assert.h>
#include <string.h>
typedef struct{int x,y,w,h;}Rect;
typedef struct { uint64_t key;Rect visible;}DockVisibleTransfer;
typedef struct {unsigned count;DockVisibleTransfer row[8];}DockTransferPixels;
typedef struct {char host[16];unsigned port;} LanServer;
typedef struct {LanServer device;}Conn;
typedef struct {bool alerts_modal,offer_open,resting,queue_open,connections_open,settings_open,lan_ip_open,target,dock_details;unsigned dock_tab;
 size_t connection_count,count,nt;Conn connections[5];LanServer devices[5];uint64_t ids[8];}UiView;
enum{DOCK_LINKS,DOCK_TRANSFERS,DOCK_DOWNLOADS,EXIT_LINKS=1,EXIT_MAP,EXIT_UPLOADS,EXIT_DOWNLOADS};
typedef struct{uint64_t key;}NotchTransfer;
static size_t dock_count_for(const UiView*v,unsigned tab){return v->nt;}
static bool notch_transfer_at(const UiView*v,unsigned tab,size_t i,NotchTransfer*t){t->key=v->ids[i];return true;}
static unsigned dock_summary_height(const UiView*v){return 200;}
static Rect dock_detail_footer(const UiView*v){return (Rect){0,460};}
static Rect dock_summary_footer(unsigned h){return (Rect){0,246};}
static DockTransferPixels exit_ghosts,exit_survivors_from,exit_survivors_to;
static bool exit_map_animation;static int exit_clip_bottom;
static Rect gpu_dock_exit_source;
typedef Rect SDL_Rect;typedef int SDL_Renderer;typedef struct{int mode,a;}SDL_Texture;
typedef int SDL_BlendMode; typedef uint8_t Uint8;typedef long long OSTime;
typedef struct{float x,y;}SDL_FPoint;
typedef struct{Rect bounds;unsigned opacity;int radius;unsigned fraction;}LanSearchWave;
static bool lan_gpu_ring(SDL_Renderer*out,LanSearchWave*ring,uint32_t color,float weight){return false;}
enum{SDL_BLENDMODE_BLEND=1};static OSTime gpu_dock_exit_started,gpu_notch_started;
enum {NOTCH_MOTION_MS=232};
static int gpu_notch_from,gpu_notch_goal;
static int notch_height_at(int f,int t,unsigned ms){return t+(f-t)*(232-(int)ms)/232;}
#define OSTicksToMilliseconds(t) (t)
static int mode=17,clips=0,copies=0,arcs=0;static uint32_t accent,cream;
static void SDL_GetTextureBlendMode(SDL_Texture*t,int*out){*out=t->mode;}
static void SDL_GetTextureAlphaMod(SDL_Texture*t,Uint8*out){*out=t->a;}
static void SDL_GetRenderDrawBlendMode(SDL_Renderer*r,int*out){*out=mode;}
static void SDL_SetRenderDrawBlendMode(SDL_Renderer*r,int m){mode=m;}
static void SDL_SetTextureBlendMode(SDL_Texture*t,int m){t->mode=m;}
static void SDL_SetTextureAlphaMod(SDL_Texture*t,Uint8 a){t->a=a;}
static bool SDL_RenderIsClipEnabled(SDL_Renderer*r){return clips;}
static void SDL_RenderGetClipRect(SDL_Renderer*r,Rect*x){*x=(Rect){0,0,854,480};}
static void SDL_IntersectRect(Rect*a,Rect*b,Rect*c){}
static void SDL_RenderSetClipRect(SDL_Renderer*r,const Rect*b){clips=!!b;}
static void SDL_SetRenderDrawColor(SDL_Renderer*r,int a,int b,int c,int d){}
static void SDL_RenderFillRect(SDL_Renderer*r,const Rect*b){}
static void SDL_RenderFillRects(SDL_Renderer*r,Rect*b,unsigned n){assert(n==5);}
static void SDL_RenderDrawLinesF(SDL_Renderer*r,SDL_FPoint*p,unsigned n){assert(n==9);++arcs;}
static void SDL_RenderCopy(SDL_Renderer*r,SDL_Texture*t,Rect*src,Rect*dst){assert(src->w>0&&src->h>0&&dst->w>0&&dst->h>0);++copies;}
"""+part('static uint64_t device_motion_key(','static void dock_mark_pixels(')+part('static bool dock_missing_area(','static void draw_dock_summary(')+part('enum { DOCK_EXIT_MS=','static unsigned composite_dock_tab(')+part('static unsigned signal_scan_weight(','static unsigned lan_signal_draw(')+r"""
int main(void){
 UiView v={.queue_open=true,.dock_tab=DOCK_DOWNLOADS,.nt=2,.ids={333,888}};
 DockTransferPixels old={.count=3,.row={{111,{37,104,775,48}},{333,{37,158,775,48}},{888,{37,212,775,48}}}},
 now={.count=2,.row={{333,{37,104,775,48}},{888,{37,158,775,48}}}};
 assert(dock_prepare_exit(&v,EXIT_DOWNLOADS,&old,&now)&&exit_ghosts.count==1&&exit_survivors_to.count==2);
 assert(!dock_prepare_exit(&v,EXIT_DOWNLOADS,&now,&now)); /* no replay */
 v.ids[2]=111;v.nt=3;assert(!dock_prepare_exit(&v,EXIT_DOWNLOADS,&old,&now)); /* scrolled off, not deleted */
 v.nt=2;assert(dock_prepare_exit(&v,EXIT_DOWNLOADS,&old,&now));
 SDL_Renderer r=0;SDL_Texture front={2,191},back={4,239};gpu_dock_exit_started=100;
 assert(dock_exit_layer(&r,&front,&back,250)>0&&copies>=3&&arcs==1&&!clips&&back.mode==4&&back.a==239&&mode==17);
 assert(dock_exit_layer(&r,&front,&back,100+DOCK_EXIT_MS)==0);
 gpu_notch_from=249;gpu_notch_goal=197;gpu_notch_started=100;int before=copies;
 assert(dock_exit_layer(&r,&front,&back,160)>2&&copies>before&&clips==0);
 gpu_notch_started=0;
 LanServer a={"192.0.2.11",8765},b={"192.0.2.12",8765};
 v=(UiView){.connections_open=true,.count=1,.devices={b}};
 uint64_t ka=device_motion_key(&a),kb=device_motion_key(&b);
 old=(DockTransferPixels){.count=2,.row={{ka,{175,145,222,89}},{kb,{609,145,222,89}}}};
 now=(DockTransferPixels){.count=1,.row={{kb,{175,145,222,89}}}};
 assert(dock_prepare_exit(&v,EXIT_MAP,&old,&now)&&exit_map_animation&&exit_ghosts.row[0].key==ka);
 Rect gather=dock_gather_box(old.row[1].visible,now.row[0].visible,5,true);
 assert(gather.x>=175&&gather.x<197); /* does not fly across the Wii U card */
 v=(UiView){.queue_open=true,.dock_tab=DOCK_LINKS,.connection_count=1,.connections={{b}}};
 assert(dock_prepare_exit(&v,EXIT_LINKS,&old,&now)&&exit_ghosts.row[0].key==ka);
 assert(signal_scan_weight(175,0)==255&&signal_scan_weight(175+155,1)==255&&signal_scan_weight(900,0)==0);
 return 0;
}
"""
with tempfile.TemporaryDirectory() as d:
 p=Path(d);(p/'check.c').write_text(src,'utf8');exe='check.exe' if os.name=='nt' else 'check'
 subprocess.run(['cl','/nologo','/std:c11','/utf-8','check.c'] if shutil.which('cl') else ['cc','-std=c11','check.c','-o',exe],cwd=p,check=True)
 subprocess.run([str(p/exe)],cwd=p,check=True)
print("Stable removed-row capture, horizontal squeeze, burst, surviving-row reflow, GPU state restoration and neutral verification sweep passed.")
