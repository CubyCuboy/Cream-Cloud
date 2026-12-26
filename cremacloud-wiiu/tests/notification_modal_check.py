"""Execute the notification router with real public models, stable row ids and mocked effects."""
from pathlib import Path
import tempfile,subprocess,shutil,os
root=Path(__file__).resolve().parents[1]
main=(root/'main.c').read_text('utf8');ui=(root/'ui.c').read_text('utf8')
row=ui[ui.index('NoticeRow ui_inbox_row('):ui.index('unsigned ui_alert_item_count(',ui.index('NoticeRow ui_inbox_row('))]
gate=main[main.index('        const bool sim_alerts='):main.index('        /* Dedicated preview consumes')]
return_start=main.index('static bool update_return_to_notice(void)')
return_impl=main[return_start:main.index('static bool update_staging',return_start)]
# Execute the actual scene/overlay routing against inexpensive draw spies.
overlay_start=ui.index('    const unsigned sheet=ui_update_sheet(view);')
overlay=ui[overlay_start:ui.index('    if (update_notification_popups()&&view->toast_started',overlay_start)]
code=r'''
#include <assert.h>
#include <string.h>
#include "ui.h"
#include "drive.h"
#include "localization.h"
const char *cc_text_in(CcTextId id,CcLanguageMode locale){(void)id;(void)locale;return "";}
bool cc_language_english(void){return false;}
enum {VPAD_BUTTON_A=1,VPAD_BUTTON_B=2,VPAD_BUTTON_UP=4,VPAD_BUTTON_DOWN=8,VPAD_BUTTON_X=16,VPAD_BUTTON_Y=32,
VPAD_BUTTON_LEFT=64,VPAD_BUTTON_RIGHT=128,VPAD_BUTTON_MINUS=256};
static bool external_nunchuk_notch;enum {SOUND_OPEN,SOUND_BACK,SOUND_ACCEPT,SOUND_ERROR,SOUND_MARK,SOUND_UNMARK,SOUND_ERASE};
typedef struct {LanServer device;bool disconnected,manual_test;uint64_t client_test_start,probe_reveal;} OutboundLink;
static OutboundLink test_pool[CONNECTION_LIMIT];
static UiView view,demo;static QueueView queue_view;
static unsigned mutations,offers,drops,execs,withdraws;static unsigned drive_ok,live_offer;
static uint64_t painted[65];static LanServer p={.host="10.0.0.2",.port=8765,.name="Phone",.type="android"};
static uint64_t now=12345;static bool reduced;
static uint64_t OSGetSystemTime(void){return now;}
#define OSMillisecondsToTicks(t) (t)
#define OSTicksToMilliseconds(t) (t)
bool ui_notice_reduced_motion(void){return reduced;}
static void audio_play(int cue){(void)cue;}
static bool same_device(const LanServer *a,const LanServer *b){return a->port==b->port&&!strcmp(a->host,b->host);}
static bool remove_transfer_issue(unsigned j){assert(j<view.issue_count);memmove(view.issues+j,view.issues+j+1,(--view.issue_count-j)*sizeof(*view.issues));return true;}
#include "update.h"
static unsigned update_reads,update_laters,updater_opens;
static bool ui_music_custom_is_dirty(const UiView *v){(void)v;return false;}
static bool ui_music_custom_request_exit(UiView *v,unsigned d){(void)v;(void)d;return false;}
bool update_notice_flag(const char *version,unsigned flag,bool value){assert(!strcmp(version,"0.11.0-fix1"));if(flag==CC_UPDATE_NOTICE_READ&&value)++update_reads;return true;}
bool update_notice_later(const char *version){assert(!strcmp(version,"0.11.0-fix1"));++update_laters;return true;}
static void open_section(int section){assert(section==UI_SETTINGS);view.home=false;view.saved=false;++updater_opens;}
const LanOffer *lan_pending_offer(void){static LanOffer o;o.serial=live_offer;return live_offer?&o:NULL;}
void lan_resolve_offer(LanPermission action){assert(action==LAN_ONCE||action==LAN_DENY);++offers;++mutations;live_offer=0;}
bool drive_can_retry_ticket(unsigned t){return t&&t==drive_ok;}
bool drive_retry_snapshot(unsigned t){assert(t==drive_ok);++mutations;return true;}
bool send_queue_retry_attempt(unsigned b,size_t t,unsigned attempt){assert(b==8&&t==0&&attempt==1);++mutations;return true;}
bool send_queue_withdraw(unsigned b,size_t t,unsigned attempt){assert(b==8&&!t&&attempt==1);++mutations;++withdraws;return true;}
static bool issue_execute(void){++execs;++mutations;return true;}
static bool connection_request_link(OutboundLink *l,const LanServer *s,bool h){assert(same_device(s,&p));++mutations;return true;}
static bool connection_queue_probe(OutboundLink *l,const LanServer *s,bool h){assert(same_device(s,&p)&&!h);l[0]=(OutboundLink){.device=*s,.manual_test=true};++mutations;return true;}
static unsigned sim_prompt;static void demo_drop_open(unsigned id){assert(!id);++sim_prompt;}
static void connection_request_drop(OutboundLink *l,const LanServer *s,LanServer *list,size_t *n){assert(same_device(s,&p));++mutations;++drops;}
uint64_t ui_inbox_painted(unsigned i){return i<65?painted[i]:0;}
const UiView *ui_inbox_model(const UiView *v){
 if(!(v->settings_open&&v->settings_page==UI_NOTCH_PREVIEW_PAGE))return v;
 demo.notch_demo=true;demo.issue_count=0;demo.offer_pending=false;
 demo.connection_count=1;demo.connections[0]=(UiConnection){.device=p,.probe_ms=17,.probe_ok=true,.probe_ended=now};
 const unsigned k[]={NC_IN,NC_OUT,NC_INFO,NC_INFO,NC_SEND_FAIL,NC_RECEIVE_FAIL,NC_DRIVE,NC_LINK};
 for(unsigned i=0;i<8;++i)if(preview_notice_visible(i,v->inbox_demo.deleted|v->inbox_demo.retried,v->demo_alert_outcome,(v->notch_preview_disconnected&1u)!=0)){
  demo.issues[demo.issue_count++]=(TransferIssue){.serial=i+1,.notice_kind=(i<2&&v->demo_alert_outcome[i])||(v->inbox_demo.retried&(1u<<i))?NC_INFO:k[i],
   .chosen=!!(v->inbox_demo.selected&(1u<<i)),.read=!!(v->inbox_demo.read&(1u<<i))};}
 return &demo;
}
'''+row+r'''
#include "notice_input.inc"
'''+return_impl+r'''
static void paint(void){
 const UiView *m=ui_inbox_model(&view);memset(painted,0,sizeof(painted));
 for(unsigned i=0;i<m->issue_count+m->offer_pending;i++)painted[i]=ui_inbox_row(m,i).id;
}
static int dispatch(int hit,unsigned buttons){
 int dirty=0;OutboundLink *outbound=test_pool;LanServer nearby[]={p},closing[8];size_t nearby_count=1,closing_count=0;
'''+gate+r'''
 return dirty;
}
static struct {int px;} rail_motion;
static bool compact_drawer,alerts_backdrop_ready,alerts_composing,notch_backdrop_ready;static bool capture;
enum {LAN_MOTION_NONE};static struct {int kind;} lan_motion;static int motion_count;static unsigned cloud_skeleton_count;
static char passes[32];static unsigned pass_count;
static void record(char c){assert(pass_count+1<sizeof(passes));passes[pass_count++]=c;passes[pass_count]=0;}
static unsigned appearance_rev, test_section, media_rev;
static size_t media_total, media_cursor, activity_count;
static bool media_busy;
static DriveView test_drive;
int ui_workspace_section(const UiView *v){(void)v;return test_section;}
const DriveView *drive_view(void){return &test_drive;}
unsigned media_revision(void){return media_rev;}
size_t media_count(void){return media_total;}
size_t media_selected(void){return media_cursor;}
bool media_loading(void){return media_busy;}
size_t ui_activity_count(const UiView *v){(void)v;return activity_count;}
#define draw_scene(v) record('S')
#define draw_clock_layer(...) do{assert(alerts_composing); record('C');}while(0)
#define draw_rest_controls_layer(...) do{assert(alerts_composing); record('R');}while(0)
#define alerts_blur() do{assert(!alerts_composing); record('B'); alerts_backdrop_ready=true;}while(0)
#define draw_workspace_rail(...) record('W')
#define draw_closed_tab(v) ((void)0)
#define ui_update_sheet(v) ((v)->update_notes_full?1u:(v)->update_confirm?2u:0u)
#define alerts_blur_level(shade) do{assert(shade<110);record('K');alerts_backdrop_ready=true;}while(0)
#define draw_update_sheet(v) record((v)->update_notes_full?'T':'I')
#define draw_detected_update(v) record('U')
#define draw_up_layer(v) record('Q')
#define sc_close() ((void)0)
#define draw_drop(...) record('D')
#define draw_alerts_modal(...) record('N')
#define draw_rest_controllers(...) record('P')
#define notice_sheet_fade(...) ((void)0)
static void render_overlay(const UiView *view){pass_count=0;passes[0]=0;
'''+overlay+r'''
}
static void expect_frame(const char *s){render_overlay(&view);assert(!strcmp(passes,s));}
static void tap(unsigned at,unsigned col){dispatch(NB_ROW-(4*at+col),0);}
static void option(unsigned j){dispatch(NB_ACTION-j,0);}
int main(void){
 /* Cold scene; drawer; convert drawer to notification without reusing its
    backdrop; reuse the notification snapshot on a second frame; then close. */
 expect_frame("S");compact_drawer=true;view.workspace_nav=true;expect_frame("SRBW");expect_frame("BW");
 /* The clock is composed after the drawer, never baked into its blur.
    Gallery and Activity cached snapshots must refresh on real changes. */
 test_section=5;media_busy=true;expect_frame("SRBW");expect_frame("BW");
 media_busy=false;media_total=8;media_rev=1;expect_frame("SRBW");expect_frame("BW");
 media_rev++;expect_frame("SRBW");media_cursor=2;expect_frame("SRBW");
 test_section=6;expect_frame("SRBW");activity_count=4;expect_frame("SRBW");
 test_drive.busy=true;expect_frame("SRBW");test_drive.busy=false;expect_frame("SRBW");
 appearance_rev++;expect_frame("SRBW");expect_frame("BW");
 cloud_skeleton_count=16;view.alerts_modal=true;expect_frame("SCRBN");assert(!cloud_skeleton_count);expect_frame("BN");
 /* Power management is a higher-priority focal overlay. Its distinct
    snapshot is captured once, never reusing the inbox or drawer blur. */
 view.rest_controller_menu=true;cloud_skeleton_count=16;expect_frame("SCRBP");assert(!cloud_skeleton_count);expect_frame("BP");
 capture=true;cloud_skeleton_count=16;expect_frame("BP");assert(cloud_skeleton_count==16);capture=false;
 view.rest_controller_menu=false;expect_frame("SCRBN");assert(!cloud_skeleton_count);expect_frame("BN");
 view.alerts_modal=false;expect_frame("SRBW");view.workspace_nav=false;expect_frame("S");
 view.drop_plan=(void *)&view;expect_frame("SCRBD");view.drop_plan=NULL;expect_frame("S");compact_drawer=false;
 view.update_notes_full=true;expect_frame("SCRKT");expect_frame("KT");
 view.update_notes_full=false;view.update_confirm=true;expect_frame("SCRKI");expect_frame("KI");
 view.update_confirm=false;expect_frame("S");
 view.update_layer=UPDATE_LAYER_OFFER;expect_frame("SCRKU");expect_frame("KU");
 view.update_layer=0;expect_frame("S");
 view.queue=&queue_view;view.queue_open=view.dock_details=true;view.dock_tab=2;
 view.issue_count=3;
 view.issues[0]=(TransferIssue){.serial=20,.notice_kind=NC_SEND_FAIL,.retry_batch=8,.queue_attempt=1};
 view.issues[1]=(TransferIssue){.serial=21,.notice_kind=NC_LINK,.notice_peer=p};
 view.issues[2]=(TransferIssue){.serial=22,.notice_kind=NC_DRIVE,.drive_ticket=14};
 queue_view.count=1;queue_view.rows[0]=(SendRow){.batch=8,.target=0,.state=SEND_FAILED,.attempts=1};
 view.offer_pending=true;view.offer.serial=live_offer=9;
 dispatch(UI_DOCK_ALERTS,0);assert(view.alerts_modal&&view.queue_open&&view.dock_details);paint();
 /* Exact minus closes sibling notch, not inbox or selected issue. */
 external_nunchuk_notch=true;dispatch(UI_NONE,VPAD_BUTTON_MINUS);external_nunchuk_notch=false;
 assert(view.alerts_modal&&!view.queue_open&&!view.dock_details&&mutations==0);
 view.queue_open=view.dock_details=true;
 tap(1,NC_MENU);option(0);assert(mutations==1);
 queue_view.rows[0].attempts=2;
 tap(1,NC_MENU);assert(view.alerts_modal&&view.inbox.popup==NP_NONE);option(0);assert(mutations==1); /* no fake popup to dismiss */
 tap(0,NC_DELETE);assert(!view.inbox.popup&&offers==0);
 tap(0,NC_MENU);live_offer=10;option(1);assert(offers==0);dispatch(UI_BACK,0);
 live_offer=9;tap(0,NC_MENU);assert(view.inbox.popup==NP_ACTIONS && (view.inbox.available&(1u<<NA_ACCEPT)));option(0);assert(offers==1);
 tap(2,NC_MENU);option(0);assert(mutations==3);view.links=&p;view.link_count=1;
 tap(2,NC_MENU);option(1);assert(mutations==4 && view.inbox.popup==NP_PROBE && view.inbox.probe.state==NPR_WAIT);
 LanServer other=p;other.port++;
 inbox_probe_job(&other,true,true,1);assert(view.inbox.probe.state==NPR_WAIT&&view.inbox.probe.rtt==-1);
 inbox_probe_job(&p,false,false,-1);assert(view.inbox.probe.state==NPR_RUN);
 option(1);assert(mutations==4); /* repeat tap does not start another job */
 inbox_probe_job(&p,true,false,37);assert(view.inbox.probe.state==NPR_ERR&&view.inbox.probe.rtt==-1);
 dispatch(UI_BACK,0);assert(view.inbox.popup==NP_ACTIONS);
 dispatch(UI_BACK,0);
 tap(2,NC_MENU);option(2);assert(drops==1&&view.inbox.popup==NP_NONE); /* routed to shared, default-cancel confirmation */
 /* Backend confirmation/cancellation verified in peer_drop_check. */
 drive_ok=17;tap(3,NC_MENU);assert(view.alerts_modal&&view.inbox.popup==NP_NONE);option(0);assert(mutations==5);
 drive_ok=14;tap(3,NC_MENU);option(0);assert(mutations==6);
 view.issues[0].read=false;
 /* Drawn row index 1 is still id20 even after a new row came in. */
 memmove(view.issues+1,view.issues,3*sizeof(*view.issues));view.issues[0]=(TransferIssue){.serial=31};++view.issue_count;
 tap(1,NC_READ);assert(view.issues[1].read&&!view.issues[0].read);
 tap(1,NC_READ);assert(!view.issues[1].read);
 int trash=NB_ROW-4-NC_DELETE;uint64_t touch_id=inbox_hit_id(trash);
 paint();assert(inbox_safe_release(trash,touch_id,trash)==UI_NONE);
 assert(inbox_safe_release(trash,inbox_hit_id(trash),trash)==trash);
 paint();dispatch(NB_FOOT-NC_ALL,0);dispatch(NB_FOOT-NC_BULK_READ,0);assert(view.offer_read&&view.issues[3].read);
 dispatch(NB_FOOT-NC_BULK_DELETE,0);assert(view.inbox.popup==NP_DELETE&&view.issue_count==4);
 dispatch(NB_NO,0);assert(view.issue_count==4);
 dispatch(NB_FOOT-NC_BULK_DELETE,0);dispatch(NB_YES,VPAD_BUTTON_A);
 assert(view.inbox.exit_ms&&view.issue_count==4);
 now+=96;dispatch(UI_NONE,0);assert(view.inbox.exit_frame>30&&view.issue_count==4);
 now+=100;dispatch(UI_NONE,0);assert(!view.inbox.exit_ms&&!view.issue_count&&view.offer_pending&&offers==1&&mutations==6);
 view.issues[0]=(TransferIssue){.notice_kind=NC_OUT,.serial=33,.retry_batch=8,.queue_attempt=1};
 view.issue_count=1;queue_view.rows[0].state=OFFERED;queue_view.rows[0].attempts=1;
 paint();tap(1,NC_MENU);assert(!view.inbox.popup&&withdraws==0);
 tap(1,NC_DELETE);assert(view.inbox.popup==NP_DELETE);dispatch(UI_NONE,VPAD_BUTTON_DOWN);dispatch(UI_NONE,VPAD_BUTTON_DOWN);assert(view.inbox.yes);
 dispatch(NB_NO,VPAD_BUTTON_A);assert(!view.inbox.popup&&view.issue_count==1);
 reduced=true;tap(1,NC_DELETE);dispatch(NB_YES,VPAD_BUTTON_A);assert(!view.issue_count&&view.offer_pending&&withdraws==0);
 reduced=false;
 dispatch(UI_DOCK_ALERTS,0);assert(!view.alerts_modal&&view.dock_tab==2&&view.queue_open&&view.dock_details);
 unsigned before=mutations;
 view.settings_open=true;view.settings_page=UI_NOTCH_PREVIEW_PAGE;view.notch_preview_level=2;
 dispatch(UI_NOTCH_DEMO_ALERT,0);paint();
 assert(ui_inbox_model(&view)->issue_count==6); /* offers + errors only */
 tap(0,NC_MENU);option(1);assert(view.demo_alert_outcome[0]==SAMPLE_DENIED&&mutations==before);
 paint();assert(painted[0]==2);tap(0,NC_MENU);assert(!view.inbox.popup&&withdraws==0);
 tap(1,NC_MENU);option(0);assert(view.inbox_demo.retried&(1u<<4));paint();assert(painted[1]==6);
 tap(3,NC_MENU);option(2);assert(sim_prompt==1 && mutations==before && !(view.notch_preview_disconnected&1u));
 tap(3,NC_MENU);option(1);assert(view.notch_preview_probe&&mutations==before&&view.inbox.popup==NP_PROBE&&view.inbox.probe.sim);
 now+=20;dispatch(UI_NONE,0);assert(view.inbox.probe.state==NPR_RUN&&view.inbox.probe.rtt==-1);
 now+=3000;dispatch(UI_NONE,0);paint();assert(ui_inbox_model(&view)->issue_count==3 && view.inbox.popup==NP_PROBE);
 assert(view.inbox.probe.state==NPR_OK&&view.inbox.probe.rtt==17&&mutations==before);
 now+=1650;dispatch(UI_NONE,0);assert(view.inbox.popup==NP_NONE);
 reduced=true;dispatch(NB_FOOT-NC_ALL,0);dispatch(NB_FOOT-NC_BULK_DELETE,0);dispatch(NB_YES,0);
 assert(!view.inbox.exit_ms&&ui_inbox_model(&view)->issue_count==0&&view.offer_pending&&view.issue_count==0);
 paint();dispatch(NB_FOOT-NC_ALL,0);assert(view.alerts_modal&&view.inbox.footer&&view.inbox.foot_col==NC_BACK);
 dispatch(UI_NONE,VPAD_BUTTON_RIGHT);assert(view.inbox.foot_col==NC_BACK);
 dispatch(NB_ROW-NC_MENU,0);assert(view.alerts_modal&&view.inbox.popup==NP_NONE&&mutations==before);
 dispatch(UI_NONE,VPAD_BUTTON_A);assert(!view.alerts_modal&&view.notch_preview_level==2&&mutations==before);
 dispatch(UI_DOCK_ALERTS,0);assert(view.alerts_modal);
 dispatch(NB_FOOT-NC_BACK,0);assert(!view.alerts_modal&&view.notch_preview_level==2);
 /* Real completion is reported by the global probe, not disappearance of the error row. */
 view=(UiView){.links=&p,.link_count=1,.issue_count=1};
 view.issues[0]=(TransferIssue){.serial=552,.notice_kind=NC_LINK,.notice_peer=p};
 dispatch(UI_DOCK_ALERTS,0);paint();tap(0,NC_MENU);option(1);
 assert(view.inbox.popup==NP_PROBE);inbox_probe_job(&p,false,false,-1);
 remove_transfer_issue(0);now+=90;dispatch(UI_NONE,0);
 assert(view.inbox.popup==NP_PROBE&&view.inbox.probe.state==NPR_RUN&&view.inbox.probe.rtt==-1);
 inbox_probe_job(&p,true,true,73);now+=500;dispatch(UI_NONE,0);
 assert(view.inbox.probe.state==NPR_OK&&view.inbox.probe.rtt==73&&view.inbox.popup==NP_PROBE);
 now+=1200;dispatch(UI_NONE,0);assert(!view.inbox.popup&&!view.issue_count);
 assert(view.alerts_modal);paint();view.inbox.popup=NP_ACTIONS;
 dispatch(NB_ACTION,0);assert(view.alerts_modal&&view.inbox.popup==NP_NONE);
 dispatch(NB_ROW-NC_READ,0);
 assert(view.alerts_modal&&view.inbox.popup==NP_NONE);
 dispatch(UI_NONE,VPAD_BUTTON_B);assert(!view.alerts_modal);
 dispatch(UI_DOCK_ALERTS,0);assert(view.alerts_modal);dispatch(UI_NONE,VPAD_BUTTON_A);assert(!view.alerts_modal);
 /* A durable update record gets three scoped actions, never invokes queue/Drive transfer or install. */
 view=(UiView){.saved=true,.issue_count=1,.settings_selected=7};view.issues[0]=(TransferIssue){.serial=812,.notice_kind=NC_UPDATE};
 strcpy(view.settings_notice,"prior workspace");
 strcpy(view.issues[0].update_version,"0.11.0-fix1");before=mutations;dispatch(UI_DOCK_ALERTS,0);paint();tap(0,NC_MENU);
 assert(view.inbox.available==((1u<<NA_UPDATE_DETAILS)|(1u<<NA_UPDATE_OPEN)|(1u<<NA_UPDATE_LATER)));
 option(2);assert(update_laters==1&&view.alerts_modal&&mutations==before);paint();tap(0,NC_MENU);option(0);
 /* Details opens the reader over the existing workspace; only explicit
    Update/Open enters Settings. An exact durable notice may move while
    metadata/notes are being read; return by version, not stale row index. */
 assert(!view.alerts_modal&&view.saved&&!view.settings_open&&view.settings_selected==7&&view.update_notice_notes&&
     !strcmp(view.update_notice_request,"0.11.0-fix1")&&!strcmp(view.update_notice_return,"0.11.0-fix1")&&
     update_reads&&!updater_opens&&mutations==before);
 view.issues[1]=view.issues[0];view.issues[0]=(TransferIssue){.serial=813,.notice_kind=NC_INFO};view.issue_count=2;
 view.offer_pending=true;view.offer.serial=live_offer=14;view.update_notes_full=true;
 assert(update_return_to_notice()&&view.alerts_modal&&view.saved&&!view.settings_open&&!view.update_notes_full&&
     !view.update_notice_return[0]&&view.alerts_cursor==2&&view.inbox.popup==NP_NONE&&
     !strcmp(view.settings_notice,"prior workspace")&&view.settings_selected==7&&mutations==before);
 paint();assert(painted[view.alerts_cursor]==812);tap(view.alerts_cursor,NC_MENU);option(1);
 assert(!view.alerts_modal&&view.settings_open&&view.settings_page==UI_UPDATE_PAGE&&!view.saved&&updater_opens==1&&
     !view.update_notice_notes&&!view.update_notice_return[0]&&!strcmp(view.update_notice_request,"0.11.0-fix1")&&mutations==before);
 return 0;
}
'''
with tempfile.TemporaryDirectory() as d:
 p=Path(d);(p/'check.c').write_text(code,'utf8');exe='check.exe' if os.name=='nt' else 'check'
 subprocess.run(['cl','/nologo','/utf-8','/std:c11','/I'+str(root),'check.c'] if shutil.which('cl') else ['cc','-std=c11','-D_POSIX_C_SOURCE=200809L','-I'+str(root),'check.c','-o',exe],cwd=p,check=True)
 subprocess.run([str(p/exe)],cwd=p,check=True)
assert 'sc_open(SC_ALERTS,alerts_clip' in ui and 'row.read?NV_OPEN:NV_CLOSED' in ui
print('Notification actions: stable IDs, per-row/bulk read and select, confirmation, pending consent, stale retry and isolated simulation passed.')
