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
#include "concentration.h"
enum{UI_NONE=-1,UI_BACK=-8,UI_UPDATE_CANCEL=-205,UI_UP_ACTION0=-3101,UI_UP_DIAG=-3100,UI_UPDATE_PAGE=16,UPDATE_LAYER_OFFER=1,UPDATE_LAYER_DIAGNOSTICS=2,UPDATE_LAYER_RECOVERY=3,UPDATE_LAYER_READY=4,
 VPAD_CHAN_0,VPAD_TP_854X480,TRANSFER_NONE=0,TRANSFER_LAN_REVIEW=7,VIDEO_PLAYING=2,VIDEO_LOADING=1,
 SOUND_RESULTS,SOUND_OPEN,SOUND_MOVE,SOUND_ERROR,SOUND_BACK,SOUND_ACCEPT,CC_TX_OFFLINE_CHECK_THE_WII_U_CONNECTION_AND_0965,CC_TX_NOTICE_VERSION_MISSING,CC_TX_COULD_NOT_START_SEARCH_0683,CC_TX_WAIT_FOR_TASKS_TO_FINISH_BEFORE_EXITIN_0439,CC_TX_NOTICE_VERSION_CHECK,UI_IDLE=0,SPEED_LATENCY=1,SPEED_UPLOAD=3};
enum{VPAD_BUTTON_A=1,VPAD_BUTTON_B=2,VPAD_BUTTON_Y=4,VPAD_BUTTON_LEFT=8,VPAD_BUTTON_RIGHT=16,VPAD_BUTTON_UP=32,VPAD_BUTTON_DOWN=64,VPAD_BUTTON_X=128,VPAD_BUTTON_R=256};
typedef struct{int x,y,touched;} VPADTouchData;
static struct{VPADTouchData tpNormal;uint32_t trigger,hold;} pad;
static struct{bool visible,held,clicked,grab_block;int x,y;} ir;
static struct{
 bool home,settings_open,queue_open,workspace_nav,alerts_modal,offer_open,offer_pending,drop_plan,delete_dialog,resting,target,
 toast_started,gallery,media_detail,files_open,file_preview,online_exporting,lan_incoming,update_save_error,update_confirm,update_notes_full,update_notes_current,update_notes_from_offer,wiimote_control;
 bool rest_controller_menu,rest_sleep_prompt,now_playing,alerts_motion_closing,alerts_motion_drain,update_previous_request,update_notice_started,update_notice_notes;char update_notice_request[32],update_notice_return[32];
 unsigned online_plan_stage,activity;CcFocusModal concentration;
 struct{bool active;}setup;struct{unsigned page;}transfer;
 unsigned update_layer,update_choice,settings_page,update_scroll,settings_selected;char settings_notice[192];
 typeof(ir) controller_pointer;
}view;
static struct{bool busy,restoring,slot_chooser;}drive;
static struct{bool loading,scanning;}files;
static struct{bool started;}discovery;
static struct{bool active;}link_job,online_job;
static struct{int stage;}speed;
static bool saved_busy,audio_busy,audio_scanning,media_loading_now;
static unsigned pauses,resume_cues;
static UpdateView doc;
bool update_ready_probe_active(void){return false;}
bool update_ready_available(void){return false;}
bool update_ready_fence(void){return doc.phase==UPDATE_READY;}
void update_open_ready(void){}
bool update_take_ready_prompt(bool quiet){(void)quiet;return false;}
bool update_park_ready(void){return false;}
static CcUpdatePolicy pol;
static bool network=true,graphics=true,update_first_draw=true,update_mark_attempted,update_layer_drain,update_layer_touch,
 pad_sample=true,touched,a_pending,dirty,ac,installed,available,lan,send,work;
static uint64_t scroll_now=4000,update_poll_at=0;
enum {CC_PAD_REMOTE=1};static int external_action_channel=-1;static struct{unsigned kind;} external_battery[4];
static uint32_t external_buttons;static int video,pointer_hit=UI_NONE,checks,offers,actions[4],toggles,manual,globals,marked,deferred;
static void update_mark_foreground_ready(void){marked++;}
static const typeof(drive)*drive_view(void){return &drive;}
static int video_status(void){return video;}
static bool media_work_active(void){return work;}
static bool lan_transfer_active(void){return lan;}
static bool send_queue_busy(void){return send;}
static void update_startup_poll(bool n,bool quiet,uint64_t time){if(n&&quiet)checks++;}
static bool update_take_prompt(bool quiet,bool *resumed){*resumed=false;if(!available||!quiet)return false;offers++;available=false;return true;}
void update_startup_abandon(void){}
static bool update_return_to_notice(void){if(!view.update_notice_return[0])return false;view.update_notice_return[0]=0;view.alerts_modal=true;return true;}
static void update_background_pause(bool blocked){if(blocked)pauses++;}
static bool update_promote_background(void){return false;}
#define file_browser_view() (&files)
#define speed_view() (&speed)
#define media_loading() media_loading_now
#define saves_background_busy() saved_busy
#define audio_picker_busy() audio_busy
#define audio_picker_scanning() audio_scanning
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
static bool recovery_available,recovery_prepared;
bool update_recovery_available(void){return recovery_available;}
bool update_recovery_prepare(void){recovery_prepared=true;return true;}
static bool update_offer_action(UpdateOfferAction a){assert(a<=3);actions[a]++;return true;}
static const CcUpdatePolicy *update_policy(void){return &pol;}
static bool update_set_automatic(bool enabled){pol.automatic=enabled;toggles++;return true;}
static bool start_network(bool *p){*p=true;return true;}
static bool lookup_active,lookup_available,previous_available;
static bool update_check(void){manual++;lookup_active=true;return true;}
bool update_cancel(void){lookup_active=false;return true;}
bool update_metadata_active(void){return lookup_active;}
bool update_notice_select(const char *v){return lookup_available&&!lookup_active&&!strcmp(v,"9.8.7");}
bool update_select_previous(void){return previous_available&&!lookup_active;}
static const char *cc_text(int i){return "offline";}
static void step(void){
#include "update_startup_input.inc"
globals++;
update_input_finished:scroll_now+=1001;pad.trigger=0;ir.clicked=false;
}
"""
# Replace GNU typeof to keep this harness portable to MSVC C11.
decl=decl.replace('static struct{bool visible,held,clicked,grab_block;int x,y;} ir;', 'typedef struct{bool visible,held,clicked,grab_block;int x,y;} Pointer;static Pointer ir;').replace('typeof(ir)','Pointer').replace('static struct{bool busy,restoring,slot_chooser;}drive;','typedef struct{bool busy,restoring,slot_chooser;} Drive;static Drive drive;').replace('typeof(drive)','Drive')
# Shipping prototypes are extern; replace the fixture implementations' storage classes accordingly.
for fn in ['update_mark_foreground_ready','update_startup_poll','update_take_prompt','update_defer_prompt','update_view','update_legacy_backup_name','update_find_legacy_backup','update_enable_legacy_backup','update_offer_action','update_policy','update_set_automatic','update_check','update_background_pause','update_promote_background']:
 import re
 decl=re.sub(r'(?m)^static ([^\n{};]*?\b'+fn+r'\()',r'\1',decl)
tests=r"""
int main(void){
 view.home=true;available=true;view.setup.active=true;step();assert(!offers);
 view.setup.active=false;send=true;step();assert(!offers);
 send=false;drive.busy=true;step();assert(!offers);drive.busy=false;video=VIDEO_PLAYING;step();assert(!offers);video=0;
 view.offer_pending=true;step();assert(!offers);view.offer_pending=false;view.gallery=true;step();assert(!offers);view.gallery=false;
 view.resting=true;step();assert(!offers);view.resting=false;
 files.scanning=true;step();assert(!offers);files.scanning=false;
 files.loading=true;step();assert(!offers);files.loading=false;
 saved_busy=true;step();assert(!offers);saved_busy=false;
 audio_busy=true;step();assert(!offers);audio_busy=false;
 audio_scanning=true;step();assert(!offers);audio_scanning=false;
 discovery.started=true;step();assert(!offers);discovery.started=false;
 link_job.active=true;step();assert(!offers);link_job.active=false;
 online_job.active=true;step();assert(!offers);online_job.active=false;
 speed.stage=SPEED_LATENCY;step();assert(!offers);speed.stage=0;
 drive.restoring=true;step();assert(!offers);drive.restoring=false;
 media_loading_now=true;step();assert(!offers);media_loading_now=false;
 view.media_detail=true;step();assert(!offers);view.media_detail=false;
 view.online_plan_stage=1;step();assert(!offers);view.online_plan_stage=0;
 view.rest_controller_menu=true;step();assert(!offers);view.rest_controller_menu=false;
 view.now_playing=true;step();assert(!offers);view.now_playing=false;
 view.rest_sleep_prompt=true;step();assert(!offers);view.rest_sleep_prompt=false;
 view.transfer.page=TRANSFER_LAN_REVIEW;step();assert(!offers);view.transfer.page=TRANSFER_NONE;
 drive.slot_chooser=true;step();assert(!offers);drive.slot_chooser=false;
 view.concentration.target.kind=CC_FOCUS_GAME;step();assert(!offers);view.concentration.target.kind=0;
 assert(pauses>=20);
 view.toast_started=true; /* Initial dedicated offer wins over an unrelated toast. */
 int g=globals;step();view.toast_started=false;assert(offers==1&&view.update_layer==UPDATE_LAYER_OFFER&&view.update_choice==1&&globals==g);
 doc.phase=UPDATE_AVAILABLE;strcpy(doc.version,"9.8.7");
 /* If a receive offer arrives while reading notes, release the modal. */
 view.offer_pending=true;step();assert(deferred==1&&!view.update_layer);view.offer_pending=false;step();assert(offers==2&&view.update_layer);
 pad.trigger=VPAD_BUTTON_A;step();assert(actions[UPDATE_OFFER_LATER]==1&&!view.update_layer&&!view.settings_open);
 available=true;step();pad.trigger=VPAD_BUTTON_LEFT;step();assert(view.update_choice==0);pad.trigger=VPAD_BUTTON_A;step();
 assert(actions[UPDATE_OFFER_OPEN]==1&&view.settings_open&&view.settings_page==UI_UPDATE_PAGE&&!view.update_layer&&!installed);
 pad.trigger=VPAD_BUTTON_Y;step();assert(view.update_layer==UPDATE_LAYER_DIAGNOSTICS);
 pad.trigger=VPAD_BUTTON_A;step();assert(toggles==1);
 recovery_available=true;pointer_hit=UI_UP_ACTION0-3;
 ir.visible=true;ir.clicked=true;step();assert(view.update_layer==UPDATE_LAYER_RECOVERY&&view.update_choice==2&&!recovery_prepared);
 ir.visible=false;pad.trigger=VPAD_BUTTON_A;step();assert(view.update_layer==UPDATE_LAYER_DIAGNOSTICS&&!recovery_prepared);
 view.update_choice=0;recovery_available=false;
 pad.trigger=VPAD_BUTTON_RIGHT;step();pad.trigger=VPAD_BUTTON_A;step();assert(manual==1&&!view.update_layer);
 view.home=true;view.settings_open=false;available=true;step();assert(view.update_layer);
 /* A Wiimote click with raw A outside a row must not apply focused action. */
 ir.visible=true;ir.clicked=true;external_buttons=VPAD_BUTTON_A;pointer_hit=UI_NONE;step();assert(view.update_layer);
 ir.clicked=true;pointer_hit=UI_UP_ACTION0-2;step();assert(actions[UPDATE_OFFER_SKIP]==1&&!view.update_layer);
 ir.visible=false;external_buttons=0;available=true;step();assert(view.update_layer);
 pointer_hit=UI_UP_ACTION0-3;pad.tpNormal.touched=1;step();assert(actions[UPDATE_OFFER_DISABLE]==1&&update_layer_drain);
 g=globals;step();assert(globals==g);pad.tpNormal.touched=0;step();assert(globals==g+1&&!update_layer_drain);
 ir.visible=false;external_buttons=0;pad.tpNormal.touched=0;step();
 view.home=true;view.settings_open=false;available=true;strcpy(doc.notes,"new notes");step();assert(view.update_layer==UPDATE_LAYER_OFFER);
 ir.visible=true;ir.clicked=true;pointer_hit=UI_UP_ACTION0-4;step();
 assert(view.update_notes_full&&view.update_notes_from_offer&&!view.update_notes_current&&view.settings_page==UI_UPDATE_PAGE&&!view.update_layer);
 assert(actions[UPDATE_OFFER_OPEN]==1); /* Reading notes never consents to download. */
 /* Same real action via mapped R / Wiimote 2, independent of current focus. */
 view.home=true;view.settings_open=false;view.update_notes_full=false;view.update_notes_from_offer=false;
 ir.visible=false;ir.clicked=false;pointer_hit=UI_NONE;external_buttons=0;external_action_channel=-1;available=true;step();
 assert(view.update_layer==UPDATE_LAYER_OFFER);
 doc.notes[0]=0; /* Details still opens the exact selected release's empty reader. */
 external_action_channel=0;external_battery[0].kind=CC_PAD_REMOTE;external_buttons=VPAD_BUTTON_R;step();
 assert(view.wiimote_control&&view.update_notes_full&&view.update_notes_from_offer&&!view.update_layer);
 assert(actions[UPDATE_OFFER_OPEN]==1);
 /* No local backup: diagnostics requests previous metadata/selection, never install. */
 external_buttons=0;external_action_channel=-1;view.update_notes_full=view.update_notes_from_offer=false;
 view.settings_open=true;view.settings_page=UI_UPDATE_PAGE;view.update_layer=UPDATE_LAYER_DIAGNOSTICS;view.update_choice=3;
 recovery_available=false;lookup_active=false;previous_available=false;pad.trigger=VPAD_BUTTON_A;step();
 assert(!view.update_layer&&view.update_previous_request&&!recovery_prepared&&!installed);
 int old_manual=manual;step();assert(view.update_notice_started&&lookup_active&&manual==old_manual+1);
 lookup_active=false;previous_available=true;step();assert(!view.update_previous_request&&!view.update_notice_started&&!installed&&!view.update_confirm);
 /* Exact notification version unavailable in memory: metadata then its own notes. */
 previous_available=false;lookup_available=false;strcpy(view.update_notice_request,"9.8.7");view.update_notice_notes=true;
 strcpy(view.update_notice_return,"9.8.7");view.settings_open=false;view.settings_page=0;view.home=true;step();
 assert(view.update_notice_started&&lookup_active&&!view.update_notes_full&&!installed&&!view.settings_open);
 lookup_active=false;lookup_available=true;step();assert(!view.update_notice_request[0]&&view.update_notes_full&&!view.update_notes_current&&!installed);
 assert(!view.settings_open&&view.home&&view.update_notice_return[0]);
 view.update_notes_full=false;view.update_notice_return[0]=0;view.settings_open=true;view.settings_page=UI_UPDATE_PAGE;
 strcpy(view.update_notice_request,"9.8.6");view.update_notice_notes=false;lookup_available=false;step();
 assert(lookup_active&&view.update_notice_started);lookup_active=false;step();
 assert(!view.update_notice_request[0]&&!view.update_confirm&&!installed&&view.settings_notice[0]);
 strcpy(view.update_notice_request,"9.8.6");strcpy(view.update_notice_return,"9.8.6");view.settings_open=false;view.settings_page=0;
 step();assert(lookup_active);pad.trigger=VPAD_BUTTON_B;step();assert(!lookup_active&&!view.update_notice_request[0]&&view.alerts_modal&&!view.settings_open&&!view.update_notice_return[0]);
 assert(marked==1);return 0;
}
"""
with tempfile.TemporaryDirectory() as d:
 p=Path(d);(p/'check.c').write_text(decl+tests,'utf-8');out='check.exe' if os.name=='nt' else 'check'
 cmd=['cl','/nologo','/std:c11','/utf-8','/I'+str(r),'check.c'] if shutil.which('cl') else ['cc','-std=c11','-I',str(r),'check.c','-o',out]
 subprocess.run(cmd,cwd=p,check=True);subprocess.run([str(p/out)],cwd=p,check=True)
print('Actual foreground router: quiet gating, four outcomes, incoming interruption, touch drain, pointer and manual override passed.')

# Execute the production offer renderer and its production touch geometry in both languages.
ui=(r/'ui.c').read_text('utf8')
def block(start,end):
    a=ui.index(start);return ui[a:ui.index(end,a+1)]
layout=r"""
#include <assert.h>
#include <stdint.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>
#include "update.h"
#include "localization.h"
typedef struct {int x,y,w,h;} Rect;
typedef struct {bool update_save_error,wiimote_control;unsigned update_choice;} UiView;
typedef unsigned Icon;
enum {ICON_UPDATE,ICON_BACK,ICON_STOP,ICON_GEAR,ICON_TRAY,ICON_INFO,UPDATE_LAYER_OFFER=1,UPDATE_LAYER_DIAGNOSTICS=2,UPDATE_LAYER_RECOVERY=3,UPDATE_LAYER_READY=4,UI_UP_ACTION0=-3101,UI_NONE=-1};
static uint32_t ink,accent=1,muted=2,cream=3,border=4;
static int lang,height,labels,focused,body_rows;
static Rect boxes[30];
static const char *texts[30];
static UpdateView u;
static const char *catalog[CC_TX_COUNT][2]={
#define CC_ITEM(id,n,es,en) [id]={es,en},
#include "localization_catalog.inc"
#undef CC_ITEM
};
const char *cc_text(CcTextId id){assert(id<CC_TX_COUNT&&catalog[id][lang]);return catalog[id][lang];}
const UpdateView *update_view(void){return &u;}
const char *update_legacy_backup_name(void){return "";}
bool update_recovery_available(void){return false;}
static int cloud_font_height(int s){return height;}
static bool contains(Rect r,int x,int y){return x>=r.x&&x<r.x+r.w&&y>=r.y&&y<r.y+r.h;}
static bool overlaps(Rect a,Rect b){return a.x<b.x+b.w&&b.x<a.x+a.w&&a.y<b.y+b.h&&b.y<a.y+a.h;}
static uint32_t icon_mix(uint32_t a,uint32_t b,int t){return a+b+t;}
static void card(Rect r,uint32_t a,uint32_t b){assert(r.x>=0&&r.y>=0&&r.x+r.w<=854&&r.y+r.h<=480);}
static void pill(Rect r,int round,uint32_t a){card(r,a,a);}
static void action_icon(int x,int y,int size,Icon i,uint32_t c){}
static void draw_touch_chevron(int x,int y,bool f,uint32_t c){}
typedef enum {PAD_R,PAD_Y} PadButton;static unsigned notes_glyphs,notes_glyph_key;
static int pad_width(PadButton p){return p==PAD_R?28:22;}
static uint32_t pad_colors(bool focus){return accent;}
static void draw_pad_button(int x,int y,unsigned p,uint32_t c){assert(p==PAD_R||p==PAD_Y);notes_glyph_key=p;++notes_glyphs;}
static void draw_update_offer_animated_icon(void){}

static void file_browser_size(char *out,size_t n,unsigned bytes){assert(bytes==3145728);snprintf(out,n,"3 MiB");}
static char copies[30][100];static Rect selection;
static void focus_line(Rect r){focused++;selection=r;}
static void record(Rect r,const char *s){assert(labels<30);for(int i=0;i<labels;i++)assert(!overlaps(r,boxes[i]));boxes[labels]=r;snprintf(copies[labels],sizeof(copies[0]),"%s",s);texts[labels]=copies[labels];++labels;}
static void fit_label(int x,int y,int w,int size,uint32_t tone,const char *s){
    int h=size==3?24:height;record((Rect){x,y+(7*size-h)/2,w,h},s);
}
static int cloud_wrap(int x,int y,int w,int size,uint32_t c,const char *s,int max){
    assert(max>0);body_rows=max;record((Rect){x,y,w,max*(height+2)},s);return max*(height+2);
}
static int saw(const char *s){for(int i=0;i<labels;i++)if(!strcmp(texts[i],s))return 1;return 0;}
""" +block('static Rect up_action_rect(', 'static const Rect drop_no_box=')+block('static void update_version_pair(', '/* The only targets')+block('static void draw_detected_update(', 'static void draw_up_layer(')+r"""
int main(void){
 u.phase=UPDATE_AVAILABLE;snprintf(u.version,sizeof(u.version),"9.12.100");snprintf(u.notes,sizeof(u.notes),"Wii U release notes");
 for(lang=0;lang<2;lang++)for(height=16;height<=22;height+=2)for(int error=0;error<2;error++)for(int known=0;known<2;known++)
 for(int choice=0;choice<5;choice++)for(int remote=0;remote<2;remote++)for(int notes=0;notes<2;notes++){
    snprintf(u.notes,sizeof(u.notes),"%s",notes?"Wii U release notes":"");
    UiView v={.update_save_error=error,.update_choice=choice,.wiimote_control=remote};
    u.expected_bytes=known?3145728:0;snprintf(u.filename,sizeof(u.filename),"%s",known?"Cream_Cloud.wuhb":"");
    labels=focused=body_rows=notes_glyphs=0;draw_detected_update(&v);assert(focused==1&&body_rows==0&&notes_glyphs==1&&notes_glyph_key==(remote?PAD_Y:PAD_R));
    assert(saw(CREAM_UPDATE_VERSION)&&saw(u.version)&&saw(cc_text(CC_TX_UP_OPEN_NOTES))&&saw(cc_text(CC_TX_UP_NEW_TITLE)));
    assert(saw(cc_text(CC_TX_SIZE_1011))==known && saw("3 MiB")==known);
    assert(saw(known?u.filename:cc_text(CC_TX_UP_NO_DATA))&&saw(cc_text(CC_TX_UP_SAVE_ERROR))==error);
    assert(saw(cc_text(CC_TX_UP_OPEN))&&saw(cc_text(CC_TX_UP_LATER))&&saw(cc_text(CC_TX_UP_SKIP))&&saw(cc_text(CC_TX_UP_DISABLE)));
    for(int i=0;i<5;i++){
      Rect b=up_action_rect(UPDATE_LAYER_OFFER,i);assert(b.w>300&&b.h>=40);
      assert((selection.x==b.x&&selection.y==b.y)==(choice==i));
      assert(up_layer_hit(UPDATE_LAYER_OFFER,b.x,b.y)==UI_UP_ACTION0-i);
      assert(up_layer_hit(UPDATE_LAYER_OFFER,b.x+b.w-1,b.y+b.h-1)==UI_UP_ACTION0-i);
      assert(up_layer_hit(UPDATE_LAYER_OFFER,b.x+b.w,b.y)==UI_NONE);
    }
    assert(up_layer_hit(UPDATE_LAYER_OFFER,700,255)==UI_UP_ACTION0-4);
 }
 return 0;
}
"""
with tempfile.TemporaryDirectory() as d:
 p=Path(d);(p/'layout.c').write_text(layout,'utf-8');out='layout.exe' if os.name=='nt' else 'layout'
 cmd=['cl','/nologo','/std:c11','/utf-8','/I'+str(r),'layout.c'] if shutil.which('cl') else ['cc','-std=c11','-I',str(r),'layout.c','-o',out]
 subprocess.run(cmd,cwd=p,check=True);subprocess.run([str(p/out)],cwd=p,check=True)
print('Release offer: real version, notes and file data, optional verified size; no overlapping captions or pointer targets across languages, errors and font heights.')
