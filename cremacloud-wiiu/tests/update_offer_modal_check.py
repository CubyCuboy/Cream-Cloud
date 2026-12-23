"""Run the actual foreground modal input dispatcher; no network, device or SD."""
from pathlib import Path
import subprocess,tempfile,shutil,os
r=Path(__file__).resolve().parents[1]
decl=r"""
#include <assert.h>
#include <stdint.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>
#include "update.h"
enum{UI_NONE=-1,UI_UP_ACTION0=-3101,UI_UP_DIAG=-3100,UI_UPDATE_PAGE=16,UPDATE_LAYER_OFFER=1,UPDATE_LAYER_DIAGNOSTICS=2,
 VPAD_CHAN_0,VPAD_TP_854X480,TRANSFER_NONE=0,VIDEO_PLAYING=2,VIDEO_LOADING=1,
 SOUND_RESULTS,SOUND_OPEN,SOUND_MOVE,SOUND_ERROR,SOUND_BACK,SOUND_ACCEPT,CC_TX_OFFLINE_CHECK_THE_WII_U_CONNECTION_AND_0965};
enum{VPAD_BUTTON_A=1,VPAD_BUTTON_B=2,VPAD_BUTTON_Y=4,VPAD_BUTTON_LEFT=8,VPAD_BUTTON_RIGHT=16,VPAD_BUTTON_UP=32,VPAD_BUTTON_DOWN=64};
typedef struct{int x,y,touched;} VPADTouchData;
static struct{VPADTouchData tpNormal;uint32_t trigger,hold;} pad;
static struct{bool visible,held,clicked,grab_block;int x,y;} ir;
static struct{
 bool home,settings_open,queue_open,workspace_nav,alerts_modal,offer_open,offer_pending,drop_plan,delete_dialog,resting,target,
 toast_started,gallery,media_detail,lan_incoming,update_save_error,update_confirm,update_notes_full;
 struct{bool active;}setup;struct{unsigned page;}transfer;
 unsigned update_layer,update_choice,settings_page,update_scroll,settings_selected;char settings_notice[192];
 typeof(ir) controller_pointer;
}view;
static struct{bool busy;}drive;
static UpdateView doc;
static CcUpdatePolicy pol;
static bool network=true,graphics=true,update_first_draw=true,update_mark_attempted,update_layer_drain,update_layer_touch,
 pad_sample=true,touched,a_pending,dirty,ac,installed,available,lan,send,work;
static uint64_t scroll_now=4000,update_poll_at=0;
static uint32_t external_buttons;static int video,pointer_hit=UI_NONE,checks,offers,actions[4],toggles,manual,globals,marked,deferred;
static void update_mark_foreground_ready(void){marked++;}
static const typeof(drive)*drive_view(void){return &drive;}
static int video_status(void){return video;}
static bool media_work_active(void){return work;}
static bool lan_transfer_active(void){return lan;}
static bool send_queue_busy(void){return send;}
static void update_startup_poll(bool n,bool quiet){if(n&&quiet)checks++;}
static bool update_take_prompt(bool quiet){if(!available||!quiet)return false;offers++;available=false;return true;}
static void update_defer_prompt(void){deferred++;available=true;}
static void ui_scroll_abort(int i){(void)i;}
static void audio_play(int s){(void)s;}
static const UpdateView *update_view(void){return &doc;}
static int ui_touch(int x,int y,const void *v){(void)x;(void)y;(void)v;return pointer_hit;}
static bool ui_touch_enabled(void){return true;}
static void VPADGetTPCalibratedPointEx(int a,int b,VPADTouchData*z,const VPADTouchData*p){(void)a;(void)b;*z=*p;}
static bool update_staging(int phase){return phase==UPDATE_DOWNLOADING||phase==UPDATE_VERIFYING||phase==UPDATE_INSTALLING;}
static const char*update_legacy_backup_name(void){return "";}
static void update_find_legacy_backup(void){}
static bool update_enable_legacy_backup(void){return true;}
static bool update_offer_action(UpdateOfferAction a){assert(a<=3);actions[a]++;return true;}
static const CcUpdatePolicy *update_policy(void){return &pol;}
static bool update_set_automatic(bool enabled){pol.automatic=enabled;toggles++;return true;}
static bool start_network(bool *p){*p=true;return true;}
static bool update_check(void){manual++;return true;}
static const char *cc_text(int i){return "offline";}
static void step(void){
#include "update_startup_input.inc"
globals++;
update_input_finished:scroll_now+=1001;pad.trigger=0;ir.clicked=false;
}
"""
# Replace GNU typeof to keep this harness portable to MSVC C11.
decl=decl.replace('static struct{bool visible,held,clicked,grab_block;int x,y;} ir;', 'typedef struct{bool visible,held,clicked,grab_block;int x,y;} Pointer;static Pointer ir;').replace('typeof(ir)','Pointer').replace('static struct{bool busy;}drive;','typedef struct{bool busy;} Drive;static Drive drive;').replace('typeof(drive)','Drive')
# Shipping prototypes are extern; replace the fixture implementations' storage classes accordingly.
for fn in ['update_mark_foreground_ready','update_startup_poll','update_take_prompt','update_defer_prompt','update_view','update_legacy_backup_name','update_find_legacy_backup','update_enable_legacy_backup','update_offer_action','update_policy','update_set_automatic','update_check']:
 import re
 decl=re.sub(r'(?m)^static ([^\n{};]*?\b'+fn+r'\()',r'\1',decl)
tests=r"""
int main(void){
 view.home=true;available=true;view.setup.active=true;step();assert(!offers);
 view.setup.active=false;send=true;step();assert(!offers);
 send=false;drive.busy=true;step();assert(!offers);drive.busy=false;video=VIDEO_PLAYING;step();assert(!offers);video=0;
 view.offer_pending=true;step();assert(!offers);view.offer_pending=false;view.gallery=true;step();assert(!offers);view.gallery=false;
 view.resting=true;step();assert(!offers);view.resting=false;
 int g=globals;step();assert(offers==1&&view.update_layer==UPDATE_LAYER_OFFER&&view.update_choice==1&&globals==g);
 doc.phase=UPDATE_AVAILABLE;
 /* If a receive offer arrives while reading notes, release the modal. */
 view.offer_pending=true;step();assert(deferred==1&&!view.update_layer);view.offer_pending=false;step();assert(offers==2&&view.update_layer);
 pad.trigger=VPAD_BUTTON_A;step();assert(actions[UPDATE_OFFER_LATER]==1&&!view.update_layer&&!view.settings_open);
 available=true;step();pad.trigger=VPAD_BUTTON_LEFT;step();assert(view.update_choice==0);pad.trigger=VPAD_BUTTON_A;step();
 assert(actions[UPDATE_OFFER_OPEN]==1&&view.settings_open&&view.settings_page==UI_UPDATE_PAGE&&!view.update_layer&&!installed);
 pad.trigger=VPAD_BUTTON_Y;step();assert(view.update_layer==UPDATE_LAYER_DIAGNOSTICS);
 pad.trigger=VPAD_BUTTON_A;step();assert(toggles==1);
 pad.trigger=VPAD_BUTTON_RIGHT;step();pad.trigger=VPAD_BUTTON_A;step();assert(manual==1&&!view.update_layer);
 view.home=true;view.settings_open=false;available=true;step();assert(view.update_layer);
 /* A Wiimote click with raw A outside a row must not apply focused action. */
 ir.visible=true;ir.clicked=true;external_buttons=VPAD_BUTTON_A;pointer_hit=UI_NONE;step();assert(view.update_layer);
 ir.clicked=true;pointer_hit=UI_UP_ACTION0-2;step();assert(actions[UPDATE_OFFER_SKIP]==1&&!view.update_layer);
 ir.visible=false;external_buttons=0;available=true;step();assert(view.update_layer);
 pointer_hit=UI_UP_ACTION0-3;pad.tpNormal.touched=1;step();assert(actions[UPDATE_OFFER_DISABLE]==1&&update_layer_drain);
 g=globals;step();assert(globals==g);pad.tpNormal.touched=0;step();assert(globals==g+1&&!update_layer_drain);
 assert(marked==1);return 0;
}
"""
with tempfile.TemporaryDirectory() as d:
 p=Path(d);(p/'check.c').write_text(decl+tests,'utf-8');out='check.exe' if os.name=='nt' else 'check'
 cmd=['cl','/nologo','/std:c11','/utf-8','/I'+str(r),'check.c'] if shutil.which('cl') else ['cc','-std=c11','-I',str(r),'check.c','-o',out]
 subprocess.run(cmd,cwd=p,check=True);subprocess.run([str(p/out)],cwd=p,check=True)
print('Actual foreground router: quiet gating, four outcomes, incoming interruption, touch drain, pointer and manual override passed.')
