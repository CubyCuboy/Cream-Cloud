"""Exercise real battery/disconnect policy, lane identity and inbox insertion with fake hardware."""
from pathlib import Path
import shutil,subprocess,tempfile,os
r=Path(__file__).resolve().parents[1]
m=(r/'main.c').read_text('utf8');u=(r/'ui.c').read_text('utf8')
def cut(a,b):i=m.index(a);return m[i:m.index(b,i+len(a))]
assert 'if(probed==WPAD_ERROR_NO_CONTROLLER)controller_notice_absent' in m
assert 'else if(error==VPAD_READ_INVALID_CONTROLLER)controller_notice_absent' in m
assert 'cc_pad_notice_intent(&pad_notices[channel]' in m
assert 'if(rest_lcd_owned)cc_pad_notice_suspend(&pad_notices[4])' in m
assert 'cc_pad_notice_battery(&pad_notices[channel],external_battery[channel],now)' in m
assert 'if(link->retries==4&&lost_device_report' in m
assert 'connected_count<view.link_count&&!lan_loss_announced' in m
assert 'if(lan_enabled&&(!resumed_presence||(seen&&seen>=resumed_presence))&&lost_device_report' in m
assert 'row.kind==NC_CONTROLLER)return ICON_CONTROLLER' in u
assert 'row.kind==NC_LINK||row.kind==NC_DEVICE' in u
src=r'''
#include <assert.h>
#include <stdio.h>
#include <stdbool.h>
#include <string.h>
#include <stdint.h>
#include "controller_notice.h"
#include "notice_center.h"
#include "localization.h"
#include "lan.h"
typedef uint64_t OSTime;
#define OSSecondsToTicks(n) ((n)*1000ull)
enum { CONNECTION_LIMIT=4, ISSUE_GENERAL=3, AUDIO_NOTICE_DISCONNECTED=4, AUDIO_NOTICE_ERROR=2 };
typedef unsigned AudioNotice;
typedef struct {unsigned direction,notice_kind;bool notice_error;char title[95],message[160];LanServer notice_peer;} TransferIssue;
static struct {uint64_t toast_started;char toast_title[95],toast_message[160];} view;
static TransferIssue issues[32];static unsigned count,tones,toasts;
static bool popup=true,controller_notice_quiet,controller_notice_dirty;
static TransferIssue *issue_insert(void){assert(count<32);return &issues[count++];}
static const char *cc_source(CcTextId id){
 switch(id){case CC_TX_NOTICE_PAD_LOST:return "Mando desconectado";case CC_TX_NOTICE_PAD_LOW:return "Bateria baja";
 case CC_TX_NOTICE_DEVICE_LOST:return "Dispositivo desconectado de LAN";case CC_TX_WII_U_GAMEPAD_1282:return "Wii U GamePad";
 case CC_TX_WII_REMOTE_1283:return "Wiimote";case CC_TX_WII_U_PRO_CONTROLLER_1284:return "Wii U Pro Controller";
 default:return "Mando Clasico";}
}
static const char *cc_text(CcTextId id){return cc_source(id);}
static bool update_notification_popups(void){return popup;}
static void transfer_toast(unsigned dir,const char *title){assert(dir==ISSUE_GENERAL);view.toast_started=1;++toasts;strcpy(view.toast_title,title);}
static void audio_notice(AudioNotice cue){assert(cue==AUDIO_NOTICE_DISCONNECTED||cue==AUDIO_NOTICE_ERROR);++tones;}
static uint64_t observed_client;
uint64_t lan_client_seen(const LanServer *p){assert(p->client_only);return observed_client;}
'''.replace('static const char *cc_source','const char *cc_source').replace('static const char *cc_text','const char *cc_text')
# Include the production record/emit and complete peer helper with real type.
src+=cut('static void device_notice_record(', 'static void notify_dock(')
src+=cut('typedef struct {\n    LanServer device;\n    OSTime heartbeat,last_seen,connected_since;','static OSTime probe_result_time(')
src+=r'''
static void observe(CcPadNotice *p,unsigned k,uint64_t ms){
    assert(!cc_pad_notice_seen(p,k,ms));
    assert(cc_pad_notice_seen(p,k,ms+250));
}
int main(void){
    CcPadNotice p={0};
    assert(!cc_pad_notice_absent(&p,0)&&!cc_pad_notice_absent(&p,2000)); /* no initial ghost */
    observe(&p,CC_PAD_REMOTE,3000);
    CcBattery low=cc_external_battery(CC_PAD_REMOTE,1,false);
    CcBattery normal=cc_external_battery(CC_PAD_REMOTE,3,false);
    assert(!cc_pad_notice_battery(&p,cc_external_battery(CC_PAD_REMOTE,255,false),3250));
    assert(!cc_pad_notice_battery(&p,low,3300));
    assert(!cc_pad_notice_battery(&p,low,3301)); /* duplicated frame */
    assert(cc_pad_notice_battery(&p,low,5300));
    assert(!cc_pad_notice_battery(&p,low,7300));
    assert(cc_pad_notice_seen(&p,CC_PAD_CLASSIC,7400)); /* attachment, not a controller swap */
    assert(!cc_pad_notice_battery(&p,cc_external_battery(CC_PAD_CLASSIC,1,false),9400));
    assert(cc_pad_notice_seen(&p,CC_PAD_REMOTE,9500));
    assert(!cc_pad_notice_battery(&p,normal,11400)); /* one healthy glitch not a rearm */
    assert(!cc_pad_notice_battery(&p,low,13400));
    assert(!cc_pad_notice_battery(&p,normal,15400));
    assert(!cc_pad_notice_battery(&p,normal,17400));
    assert(!cc_pad_notice_battery(&p,low,19400));
    assert(cc_pad_notice_battery(&p,low,21400));
    assert(!cc_pad_notice_absent(&p,21500));
    assert(cc_pad_notice_seen(&p,CC_PAD_REMOTE,21900)); /* transient probe */
    assert(!cc_pad_notice_absent(&p,22000));
    assert(!cc_pad_notice_absent(&p,22500));
    assert(cc_pad_notice_absent(&p,23000));
    assert(!cc_pad_notice_absent(&p,24000)); /* exactly one */
    observe(&p,CC_PAD_PRO,25000);
    assert(!cc_pad_notice_battery(&p,cc_external_battery(CC_PAD_PRO,0,true),25300));
    assert(!cc_pad_notice_battery(&p,cc_external_battery(CC_PAD_PRO,0,true),27300));
    assert(!cc_pad_notice_battery(&p,cc_external_battery(CC_PAD_PRO,0,false),29300));
    assert(cc_pad_notice_battery(&p,cc_external_battery(CC_PAD_PRO,0,false),31300));
    cc_pad_notice_intent(&p,32000);
    assert(!cc_pad_notice_seen(&p,CC_PAD_PRO,32001)); /* stale buffered input */
    assert(!cc_pad_notice_absent(&p,32100));
    assert(!cc_pad_notice_seen(&p,CC_PAD_PRO,32101)); /* one stale reconnect frame */
    assert(!cc_pad_notice_absent(&p,32200)&&!cc_pad_notice_absent(&p,33200));
    observe(&p,CC_PAD_GAMEPAD,35000);
    assert(!cc_pad_notice_battery(&p,cc_gamepad_battery(0),35300)); /* charging, never zero percent */
    assert(!cc_pad_notice_battery(&p,cc_gamepad_battery(1),36300));
    assert(cc_pad_notice_battery(&p,cc_gamepad_battery(1),37300));
    cc_pad_notice_suspend(&p);
    assert(!cc_pad_notice_absent(&p,40000));
    observe(&p,CC_PAD_GAMEPAD,41000);
    assert(!cc_pad_notice_battery(&p,cc_gamepad_battery(1),42000)); /* still same low episode */
    assert(!cc_pad_notice_battery(&p,cc_gamepad_battery(0),43000)); /* genuine charge re-arms */
    assert(!cc_pad_notice_battery(&p,cc_gamepad_battery(1),45000));
    assert(cc_pad_notice_battery(&p,cc_gamepad_battery(1),46000));
    /* Actual insertion path: no toast replacement, no actions beyond read/delete. */
    controller_notice_emit(2,CC_PAD_REMOTE,CC_PAD_NOTICE_LOW);
    assert(count==1&&tones==1&&toasts==1&&controller_notice_dirty);
    assert(strstr(issues[0].title,"P3")&&issues[0].notice_kind==NC_CONTROLLER&&!issues[0].notice_error);
    assert(!(nc_row_buttons((NoticeRow){.id=1,.kind=NC_CONTROLLER},0)&(1u<<NC_MENU)));
    controller_notice_emit(4,CC_PAD_GAMEPAD,CC_PAD_NOTICE_LOST);
    assert(count==2&&tones==2&&toasts==1&&issues[1].notice_error);
    assert(!strcmp(view.toast_title,issues[0].title));
    controller_notice_quiet=true;
    controller_notice_emit(1,CC_PAD_PRO,CC_PAD_NOTICE_LOST);
    assert(count==3&&tones==2&&toasts==1);
    /* Two views of the same actual LAN peer are one episode. */
    LanServer pc={.host="192.168.0.4",.port=8765,.name="PC",.type="windows"};
    OutboundLink pool[CONNECTION_LIMIT]={0};
    pool[0]=(OutboundLink){.device=pc,.retries=4};
    assert(!lost_device_report(pool,&pool[0],70000,false,false)); /* never connected */
    pool[0].last_seen=10000;
    pool[1]=(OutboundLink){.device=pc,.connected_since=10000};pool[1].device.client_only=true;
    observed_client=69000;
    assert(!lost_device_report(pool,&pool[0],70000,false,false)); /* another real path alive */
    observed_client=10000;
    assert(lost_device_alive(&pool[1],70000)); /* exactly the existing window */
    assert(!lost_device_alive(&pool[1],70001));
    assert(lost_device_report(pool,&pool[0],70001,false,false));
    assert(!lost_device_report(pool,&pool[1],70002,false,false));
    assert(issues[3].notice_kind==NC_DEVICE&&issues[3].notice_error&&!strcmp(issues[3].notice_peer.name,"PC"));
    pool[0]=(OutboundLink){.device=pc,.last_seen=71000};pool[1]=(OutboundLink){0};
    assert(lost_device_report(pool,&pool[0],72000,true,false)); /* confirmed remote close after reconnect */
    assert(!issues[4].notice_error);
    pool[0]=(OutboundLink){0}; /* intentional local retirement cannot alert */
    assert(!lost_device_report(pool,&pool[0],73000,true,false));
    puts("Controller episode/charge/sleep/debounce; real inbox/quiet toast and deduplicated LAN disconnect passed.");
}
'''
with tempfile.TemporaryDirectory() as d:
 p=Path(d);(p/'check.c').write_text(src,'utf8')
 exe='check.exe' if os.name=='nt' else 'check'
 cmd=['cl','/nologo','/std:c11','/utf-8','/I'+str(r),'check.c'] if shutil.which('cl') else ['cc','-std=c11','-I',str(r),'check.c','-o',exe]
 subprocess.run(cmd,cwd=p,check=True);subprocess.run([str(p/exe)],cwd=p,check=True)
