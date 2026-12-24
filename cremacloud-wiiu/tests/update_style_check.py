"""Actual updater stage state/rendering, real failures, bounded motion and notes keys."""
from pathlib import Path
import os,shutil,subprocess,tempfile
root=Path(__file__).resolve().parents[1]
ui=(root/'ui.c').read_text('utf8')
main=(root/'main.c').read_text('utf8')
worker=(root/'update.c').read_text('utf8')
start=ui.index('static void draw_update_stage_nodes(')
end=ui.index('static void draw_update_stage_rail(',start)
rail=ui[start:end]
display=ui[ui.index('static UpdatePhase update_display_phase('):ui.index('static unsigned update_motion_mode(')]
assert 'CC_TX_OFFLINE_CHECK_THE_WII_U_CONNECTION_AND_0965' in display and 'CC_TX_COULD_NOT_PREPARE_THE_DOWNLOAD_CHECK_T_0695' in display
draw=ui[ui.index('static void draw_update_settings('):ui.index('static void draw_music_library(')]
assert 'draw_update_stage_rail(view);' in draw
assert 'progress_bar((Rect){42,278,770,4},(int)percent,tone);' in draw
assert 'phase==UPDATE_ERROR&&*error_status?error_status' in draw
assert 'update_version_failure(' in draw and 'if(phase==UPDATE_ERROR)cloud_wrap(42,278,770,1,problem,status,2);' in draw
assert 'draw_update_notes_actions(view);' in draw and 'v->wiimote_control?PAD_X:PAD_L' in ui and 'v->wiimote_control?PAD_Y:PAD_R' in ui
# Dedicated account and IP shortcuts cannot claim updater keys.
assert 'if ((in & WPAD_BUTTON_1)||near_1) buttons |= (layout->lan_ip_open||account_keys)?VPAD_BUTTON_Y:(update_keys||gallery_keys)?VPAD_BUTTON_L:VPAD_BUTTON_X;' in main
accounts=main[main.index('const bool account_keys='):main.index('if ((in & WPAD_BUTTON_1)||near_1) buttons') ]
assert '!layout->settings_open' in accounts and 'layout->saved&&layout->save_accounts' in accounts
assert '(gallery_keys||(update_keys&&(layout->update_notes_full||update_has_selected_notes(update_view())))||' in main
assert 'draw_update_discovery_badge(now,false);' in ui and 'else update_motion_partial(view);' in ui
assert 'worker_view.failed_phase=(UpdatePhase)atomic_load(&worker_phase);' in worker
assert 'view.failed_phase=UPDATE_DOWNLOADING;view.phase=UPDATE_ERROR;' in worker
assert 'view.failed_phase=UPDATE_INSTALLING;view.phase=UPDATE_ERROR;' in worker
assert 'draw_update_stage_rail(view);' in ui[ui.index('if(update_view()->phase==UPDATE_READY){',ui.index('static void draw_screen')):]
code=r"""
#include <assert.h>
#include <stdint.h>
#include <stdbool.h>
#include <stdio.h>
#include "update_motion.h"
#include "localization.h"
typedef struct {int x,y,w,h;} Rect;
typedef unsigned Icon;
enum {ICON_SEARCH,ICON_TRAY,ICON_CHECK,ICON_SAVE};
static bool dark_mode;
static uint32_t accent=0x111111ff,cream=0xeeeeeeff,muted=0x777777ff,green=0x116622ff,ink=0x333333ff;
static unsigned pills,lines,labels,icons,checks,red_pixels;
static Rect dots[12];static uint32_t line_tones[4];static int label_x[4];
const char *cc_text(CcTextId id){
 switch(id){
#define CC_ITEM(id,num,es,en) case id:return #id;
#include "localization_catalog.inc"
#undef CC_ITEM
 default:return "";
 }
}
typedef struct {char settings_notice[192];} UiView;
static UpdateView u;
const UpdateView *update_view(void){return &u;}
static bool update_ui_busy(UpdatePhase p){return p==UPDATE_CHECKING||p==UPDATE_DOWNLOADING||p==UPDATE_VERIFYING||p==UPDATE_INSTALLING;}
static uint32_t icon_mix(uint32_t a,uint32_t b,unsigned t){return b;}
static void pill(Rect r,int radius,uint32_t color){
 assert(r.x>=30&&r.x+r.w<=824&&r.y>=198&&r.y+r.h<=274);
 if(r.h==3){assert(lines<4);line_tones[lines++]=color;}else dots[pills++]=r;
}
static void action_icon(int x,int y,int n,Icon i,uint32_t color){icons++;checks+=i==ICON_CHECK&&color==green;}
static void horizontal(int x,int y,int w,uint32_t color){
 assert(color==0x982F27FF||color==0xFFAB9EFF);++red_pixels;
}
static void centered_notch_label(int c,int l,int r,int y,int z,uint32_t color,const char *s){
 assert(l>=34&&r<=820&&r>l&&labels<4);label_x[labels++]=c;
}
"""+display+rail+r"""
static void reset(void){pills=lines=labels=icons=checks=red_pixels=0;}
static void settled(UpdateStageMotion *m,uint64_t now){
 // Start only after presenting the initial frame, then reach exact endpoint.
 update_stage_presented(m,now,false);update_stage_presented(m,now+UPDATE_STAGE_MS,false);assert(update_stage_due(m,false)==(m->phase==UPDATE_CHECKING));
}
int main(void){
 UpdateStageMotion m={0};
 UiView view={0};UpdatePhase failed=UPDATE_IDLE;
 u.phase=UPDATE_IDLE;snprintf(view.settings_notice,sizeof(view.settings_notice),"%s",cc_text(CC_TX_OFFLINE_CHECK_THE_WII_U_CONNECTION_AND_0965));
 assert(update_display_phase(&view,&failed)==UPDATE_ERROR&&failed==UPDATE_CHECKING&&u.phase==UPDATE_IDLE);
 u.phase=UPDATE_AVAILABLE;snprintf(view.settings_notice,sizeof(view.settings_notice),"%s",cc_text(CC_TX_COULD_NOT_PREPARE_THE_DOWNLOAD_CHECK_T_0695));
 assert(update_display_phase(&view,&failed)==UPDATE_ERROR&&failed==UPDATE_DOWNLOADING&&u.phase==UPDATE_AVAILABLE);
 u.phase=UPDATE_ERROR;u.failed_phase=UPDATE_VERIFYING;
 assert(update_display_phase(&view,&failed)==UPDATE_ERROR&&failed==UPDATE_VERIFYING);
 assert(update_stage_state(UPDATE_IDLE,UPDATE_IDLE).visible==1);
 assert(update_stage_sync(&m,UPDATE_CHECKING,UPDATE_IDLE,100,false));
 assert(m.stage.visible==1&&m.stage.active==0&&update_stage_node(&m,0,100,false).x==427);
 reset();draw_update_stage_nodes(&m,100,false);assert(icons==1&&labels==1&&lines==0&&pills>=7);
 Rect first_orbit=dots[pills-1];
 reset();draw_update_stage_nodes(&m,520,false);assert(icons==1&&labels==1&&lines==0);
 assert(dots[pills-1].x!=first_orbit.x||dots[pills-1].y!=first_orbit.y);
 reset();draw_update_stage_nodes(&m,520,true);assert(pills==2);
 settled(&m,130);
 assert(!update_stage_sync(&m,UPDATE_CHECKING,UPDATE_IDLE,1000,false)&&update_stage_due(&m,false));
 // No update remains a single checked stage, not a pretend complete install.
 update_stage_sync(&m,UPDATE_CURRENT,UPDATE_IDLE,1100,false);settled(&m,1130);
 reset();draw_update_stage_nodes(&m,1450,false);assert(icons==1&&checks==1&&lines==0);
 // New available release: checked metadata only, download not yet started.
 update_stage_sync(&m,UPDATE_CHECKING,UPDATE_IDLE,1500,false);
 update_stage_sync(&m,UPDATE_AVAILABLE,UPDATE_IDLE,1510,false);
 assert(m.stage.visible==1&&m.stage.completed==1&&m.stage.active==-1);
 settled(&m,1550);
 update_stage_sync(&m,UPDATE_DOWNLOADING,UPDATE_IDLE,1900,false);
 assert(m.stage.visible==2&&m.stage.active==1&&m.stage.completed==1);
 UpdateStageNode first=update_stage_node(&m,0,1900,false),second=update_stage_node(&m,1,1900,false);
 assert(first.x==427&&second.connector==0);
 reset();draw_update_stage_nodes(&m,1900,false);assert(lines==0&&labels==1);
 assert(update_stage_node(&m,0,2060,false).x<427&&update_stage_node(&m,1,2060,false).connector>0);
 settled(&m,1920);
 reset();draw_update_stage_nodes(&m,2240,false);assert(icons==2&&checks==1&&labels==2&&lines==1);
 assert(label_x[0]==update_stage_center(2,0)&&label_x[1]==update_stage_center(2,1));
 // Fast worker advances directly to saving without a fabricated verifying delay.
 update_stage_sync(&m,UPDATE_INSTALLING,UPDATE_IDLE,2300,false);
 assert(m.stage.visible==4&&m.stage.completed==3&&m.stage.active==3);
 int old_x=update_stage_node(&m,0,2370,false).x;
 update_stage_sync(&m,UPDATE_ERROR,UPDATE_VERIFYING,2370,false); // exact worker error, even if earlier phases were not presented
 assert(m.stage.failed==2&&m.stage.visible==3&&m.stage.completed==2);
 assert(update_stage_node(&m,0,2370,false).x==old_x);
 settled(&m,2380);
 reset();draw_update_stage_nodes(&m,2700,false);
 assert(icons==2&&checks==2&&red_pixels==26&&labels==3&&lines==2&&line_tones[1]==0x982F27FF);
 dark_mode=true;reset();draw_update_stage_nodes(&m,2700,true);assert(red_pixels==26);
 // Cancel/retry cannot retain failed stages, reduced motion immediately settles.
 update_stage_sync(&m,UPDATE_CHECKING,UPDATE_IDLE,2800,true);
 assert(m.stage.failed==-1&&m.stage.visible==1&&!update_stage_due(&m,true));
 update_stage_sync(&m,UPDATE_READY,UPDATE_IDLE,2900,true);
 reset();draw_update_stage_nodes(&m,2900,true);assert(checks==4&&lines==3&&labels==4);
 for(int p=UPDATE_CHECKING;p<=UPDATE_INSTALLING;p++){
   int stage=update_stage_index((UpdatePhase)p);
   if(stage>=0){UpdateStageState v=update_stage_state(UPDATE_ERROR,(UpdatePhase)p);assert(v.failed==stage&&v.completed==(unsigned)stage&&v.visible==(unsigned)stage+1);}
 }
 UpdateDiscoveryMotion d={0};update_discovery_sync(&d,true,3000,false);
 assert(d.fresh&&!d.settled);update_discovery_presented(&d,3020,false);
 update_discovery_sync(&d,true,3100,false);assert(d.started==3020&&!d.fresh);
 update_discovery_presented(&d,3320,false);assert(d.settled);
 update_discovery_sync(&d,true,4000,false);assert(d.settled);
 update_discovery_sync(&d,false,4000,false);assert(!d.active);
 update_discovery_sync(&d,true,4100,true);assert(d.settled);
 puts("Real staged updater motion: checking centered, actual availability, download/verify/save/failed/ready, rapid retarget and reduced motion; connector and discovery settle.");
}
"""
with tempfile.TemporaryDirectory() as d:
 p=Path(d);(p/'check.c').write_text(code,'utf8');exe='check.exe' if os.name=='nt' else 'check'
 subprocess.run(['cl','/nologo','/std:c11','/utf-8','/I'+str(root),'check.c'] if shutil.which('cl') else ['cc','-std=c11','-I',str(root),'check.c','-o',exe],cwd=p,check=True)
 subprocess.run([str(p/exe)],cwd=p,check=True)
