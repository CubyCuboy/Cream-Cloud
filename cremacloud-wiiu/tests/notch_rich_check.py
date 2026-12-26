"""Notch tabs, card geometry/IP isolation and mock-only controls."""
from pathlib import Path
import os,shutil,subprocess,tempfile
root=Path(__file__).resolve().parents[1]
ui=(root/'ui.c').read_text('utf8')
main=(root/'main.c').read_text('utf8')
def cut(a,b):
    i=ui.index(a);return ui[i:ui.index(b,i)]
handler=main[main.index('/* Dedicated preview consumes every interaction'):main.index('int rail=ui_workspace_section')]
assert 'ui_notch_preview_step' in handler and '%4' not in handler
assert 'ui_dock_transfer_control' not in handler and 'send_queue_control' not in handler
assert 'connection_queue_probe' not in handler
assert 'notch_preview_probe=now' in handler
assert 'view.notch_preview_paused^=bit' in handler and 'preview_front(&view.preview_queue' in handler
assert 'notch_preview_pinned_key' in handler
# The shared composition wrapper preserves the tab controller on TV and DRC.
route=cut('static unsigned music_scene_or_default(', 'static void gpu_frame(')
assert 'gpu_dock_tab_started?composite_dock_tab(out,scene,prior,tab_now)' in route
assert 'music_scene_or_default(renderer,texture,previous_texture,view,scene_now,notch_present,start)' in ui
assert 'music_scene_or_default(pad_renderer,pad_texture,pad_previous,view,scene_now,notch_present,start)' in ui
assert 'view->notch_demo && !gpu_notch_started && !gpu_dock_tab_started' in ui
assert 'dock_tab!=DOCK_ALERTS && !view->queue_detail)dock_footer' in ui
assert 'dock_footer(view,0,dock_summary_footer(dock_summary_height(view)),false)' in ui
assert 'item.key!=view->dock_transfer_key' in ui
# Adapted real functions, tiny independent C harness.
code=r"""
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <assert.h>
typedef struct{int x,y,w,h;}Rect;
typedef struct{unsigned short port;char host[16];}LanServer;
typedef struct{LanServer device;}UiConnection;
typedef struct{bool downloading,transfer;}DriveView;
typedef struct{size_t pending,active;}QueueView;
enum{CONNECTION_LIMIT=12,DOCK_LINKS,DOCK_TRANSFERS,DOCK_DOWNLOADS,DOCK_ALERTS};
typedef struct{bool notch_demo,lan_incoming,lan_private_ips;size_t connection_count;
 QueueView* queue;unsigned dock_tab;
 UiConnection connections[CONNECTION_LIMIT];
 struct{char host[16];unsigned short port;}dock_peer_ips[CONNECTION_LIMIT];
 uint64_t notch_preview_started,notch_preview_pause_tick[6],notch_preview_pause_total[6];
}UiView;
static unsigned notch_options;enum{NOTCH_NO_DEVICES=8};
static DriveView drive;
static bool background,ready,fenced;
static bool update_background_active(void){return background;}
static bool update_ready_available(void){return ready;}
static bool update_ready_fence(void){return fenced;}
static const DriveView *notch_drive(const UiView *v){return &drive;}
#define OSTicksToMilliseconds(t) (t)
""" + cut('static bool notch_app_update(','static const char *notch_update_status(') + cut('unsigned ui_dock_tabs(', 'static const Rect delete_cancel') + cut('enum { DOCK_TRANSFER_ROWS=2 }','static Rect dock_peer_ip_button') + cut('bool ui_dock_peer_ip(', 'static int dock_scroll_touch') + r"""
int main(void){
 QueueView q={.pending=1};UiView v={.queue=&q,.lan_incoming=true,.connection_count=2};
 unsigned tabs[3];assert(ui_dock_tabs(&v,tabs)==3);
 assert(tabs[0]==DOCK_DOWNLOADS&&tabs[1]==DOCK_TRANSFERS&&tabs[2]==DOCK_LINKS);
 assert(ui_dock_step(&v,DOCK_DOWNLOADS,1)==DOCK_TRANSFERS);
 assert(ui_dock_step(&v,DOCK_TRANSFERS,1)==DOCK_LINKS);
 assert(ui_dock_step(&v,DOCK_LINKS,1)==DOCK_DOWNLOADS);
 assert(ui_dock_step(&v,DOCK_DOWNLOADS,-1)==DOCK_LINKS);
 assert(ui_dock_step(&v,DOCK_ALERTS,1)==DOCK_DOWNLOADS);
 v.lan_incoming=false;background=true;assert(notch_app_update(&v)&&ui_dock_tabs(&v,tabs)==3);
 v.notch_demo=true;assert(!notch_app_update(&v));v.notch_demo=false;background=false;ready=true;fenced=true;assert(!notch_app_update(&v));fenced=false;assert(notch_app_update(&v));ready=false;v.lan_incoming=true;
 for(unsigned i=0;i<DOCK_TRANSFER_ROWS;++i){
  Rect r=dock_transfer_row(i);
  assert(r.y>=100&&r.y+r.h<=449);
  for(unsigned j=0;j<4;++j){Rect b=dock_transfer_button(r,j);assert(b.x>=r.x&&b.x+b.w<=r.x+r.w&&b.y+b.h<=r.y+r.h);}
  if(i)assert(r.y-(dock_transfer_row(i-1).y+dock_transfer_row(i-1).h)>=10);
 }
 v.connections[0].device=(LanServer){1,"192.0.2.1"};
 v.connections[1].device=(LanServer){1,"192.0.2.2"};
 assert(ui_dock_peer_ip(&v,0,true)&&ui_dock_peer_ip(&v,1,true));
 assert(ui_dock_peer_ip(&v,0,false)&&ui_dock_peer_ip(&v,1,false));
 assert(!ui_dock_peer_ip(&v,0,true)&&ui_dock_peer_ip(&v,1,false));
 UiConnection x=v.connections[0];v.connections[0]=v.connections[1];v.connections[1]=x;
 assert(ui_dock_peer_ip(&v,0,false)&&!ui_dock_peer_ip(&v,1,false));
 v.lan_private_ips=true;assert(!ui_dock_peer_ip(&v,0,false)&&!ui_dock_peer_ip(&v,1,true));
 /* Preview lane timing, pausing and ordering live in transfer_controls_check. */
 return 0;
}
"""
with tempfile.TemporaryDirectory() as d:
 p=Path(d);(p/'check.c').write_text(code,'utf8');exe='check.exe' if os.name=='nt' else 'check'
 subprocess.run(['cl','/nologo','/std:c11','/utf-8','check.c'] if shutil.which('cl') else ['cc','-std=c11','check.c','-o',exe],cwd=p,check=True)
 subprocess.run([str(p/exe)],cwd=p,check=True)
print("Notch order, geometry, isolated mock controls, pause clock, privacy and device-IP identity passed.")
