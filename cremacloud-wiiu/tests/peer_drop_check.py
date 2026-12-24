"""Run production disconnection confirmation and queue selection logic without touching real devices."""
from pathlib import Path
import tempfile,subprocess,os,shutil
root=Path(__file__).resolve().parents[1]
rc=lambda f:(root/f).read_text(encoding='utf8')
q,main=rc('send_queue.c'),rc('main.c')
def cut(s,a,b):return s[s.index(a):s.index(b,s.index(a))]
s=r"""
#include <stdbool.h>
#include <stdint.h>
#include <string.h>
#include <stdio.h>
#include <assert.h>
enum {LAN_MAX_SERVERS=8,QUEUE_BATCHES=4,QUEUE_MAX_TARGETS=3};
typedef struct {char host[16],name[80],type[24];unsigned port;bool client_only;}LanServer;
""" + rc('peer_drop.h').replace('#include "lan.h"','').replace('#pragma once','') + rc('preview_peers.h').replace('#pragma once','') + rc('transfer_preview.h').replace('#pragma once','') + r"""
typedef enum {QUEUED,PACKING,UPLOADING,SENT,OFFERED,SEND_REJECTED,SEND_FAILED,SEND_CANCELLED,RECONNECTING} SendState;
typedef struct {LanServer device;SendState state;bool interrupted,yielded,priority,paused,pause_requested,can_pause;
 unsigned started_at,ended_at,attempts,progress;char offer_id[48],error[220];struct{char id[33];unsigned offset;}resume;}Destination;
typedef struct{unsigned id;bool local_copy;size_t count;struct{char game[128];}save;Destination targets[3];}Batch;
static Batch batches[QUEUE_BATCHES];static unsigned revision;
#define pthread_mutex_lock(l) ((void)0)
#define pthread_mutex_unlock(l) ((void)0)
#define pthread_cond_broadcast(l) ((void)0)
#define OSGetSystemTime() 100
#define OSTicksToMilliseconds(t) ((uint64_t)(t)*10)
#define cc_text(k) "notice"
#define lan_offer_result(id) 0
""" + cut(q,'static bool unfinished(','static bool running(') + cut(q,'static bool send_drop_visit(','bool send_queue_withdraw(') + r"""
typedef char OutboundLink;
enum{ISSUE_RECEIVED,NC_RECEIVE_FAIL,SOUND_ACCEPT,SOUND_ERROR,SOUND_BACK,SOUND_DISCONNECT,SOUND_OPEN};
enum{VPAD_BUTTON_B=2,VPAD_BUTTON_A=1,VPAD_BUTTON_LEFT=4,VPAD_BUTTON_RIGHT=8,VPAD_BUTTON_UP=16,VPAD_BUTTON_DOWN=32};
static PeerDropPlan drop_pending,drop_check;
typedef int CcTextId;
enum {CC_TX_TV_SCREENSHOT_PNG_0257,CC_TX_WII_U_ACCOUNT_ZIP_0334,CC_TX_SAMPLE_VIDEO_MP4_1093,CC_TX_MARIO_KART_8_ZIP_1281,CC_TX_SAMPLE_PROFILE_ZIP_0759,CC_TX_DRC_SCREENSHOT_PNG_0256};
typedef struct {PeerDropPlan *drop_plan;unsigned notch_preview_disconnected,notch_preview_cancelled,notch_preview_probe_peer,notch_preview_probe,notch_preview_ips;
 int notch_preview_focus,notch_preview_peer,notch_preview_transfer,notch_preview_tab,notch_preview_level,notch_preview_changed;
 unsigned notch_preview_scenario,notch_preview_completed,notch_preview_paused;TransferPreview preview_queue;
 bool hosting,notch_demo;size_t connection_count;struct{LanServer device;}connections[3];struct{int notice_kind;} issues[1];}UiView;
static UiView view,demo;
static const UiView *ui_inbox_model(const UiView *v){return &demo;}
""" + cut(main,'static bool same_device(','static bool nc_same_receipt(') + cut(main,'static void drop_collect_demo(','static void drop_collect(') + r"""
static void drop_collect(PeerDropPlan *p){p->count=0;p->ambiguous=false;if(p->sim)drop_collect_demo(p);else send_queue_drop_list(p);}
static unsigned drops;
#define ui_notch_preview_peer_count(v) 1
#define ui_notch_preview_transfer_count(v) 1
#define ui_notch_preview_step(v,d) 0
#define connection_finish_drop(...) (++drops)
#define lan_host_stop() ((void)0)
#define audio_play(s) ((void)0)
#define audio_connection_notice(s) ((void)0)
#define add_transfer_issue(...) ((void)0)
""" + cut(main,'static bool drop_refresh(','static void demo_drop_open(') + cut(main,'static void demo_drop_all_open(','static void connection_request_drop(') + cut(main,'static void drop_input(','#include "notice_input.inc"') + r"""
int main(void){
 bool host=false,listener=false;size_t closing=0;
 LanServer a={.host="192.0.2.1",.name="PC",.port=123}, b={.host="192.0.2.2",.name="Phone",.port=123};
 batches[0]=(Batch){.id=1,.count=2,.save={"screenshot.png"},.targets={{.state=UPLOADING,.device=a,.started_at=15,.progress=46,.can_pause=true,.resume={"ticket",65536}},{.state=UPLOADING,.device=b,.progress=12}}};
 batches[1]=(Batch){.id=2,.count=1,.save={"slot.zip"},.targets={{.state=QUEUED,.device=a}}};
 drop_pending.peers[0]=a;drop_pending.peers_n=1;view.drop_plan=&drop_pending;view.connection_count=2;view.connections[0].device=a;view.connections[1].device=b;drop_collect(&drop_pending);
 assert(drop_pending.count==2 && !strcmp(drop_pending.ops[0].name,"screenshot.png")&&!strcmp(drop_pending.ops[1].name,"slot.zip"));
 assert(drop_pending.ops[0].percent==46 && drop_pending.ops[0].elapsed_ms==850 && drop_pending.ops[0].phase==DP_NORMAL);
 assert(drop_pending.ops[1].percent==0 && !drop_pending.ops[1].elapsed_ms && drop_pending.ops[1].phase==DP_WAITING);
 PeerDropPlan same=drop_pending;drop_metrics(&same.ops[0],99,9000,DP_RECONNECT);
 batches[0].targets[0].progress=48;assert(drop_refresh(&drop_pending) && drop_pending.ops[0].percent==48);
 assert(!drop_refresh(&drop_pending));batches[0].targets[0].progress=46;
 assert(drop_refresh(&drop_pending)&&drop_pending.ops[0].percent==46);
 assert(drop_equal(&same,&drop_pending)); /* telemetry is not permission to disconnect a different operation */
 drop_input(0,VPAD_BUTTON_A,NULL,NULL,&closing,&host,&listener);assert(!drops&&!view.drop_plan&&batches[0].targets[0].state==UPLOADING);
 view.drop_plan=&drop_pending;drop_input(0,VPAD_BUTTON_RIGHT,NULL,NULL,&closing,&host,&listener);
 /* New operation arrives after confirmation was drawn. Nothing can be
    interrupted until the user sees and explicitly accepts the changed list. */
 batches[2]=(Batch){.id=3,.count=1,.save={"music.wav"},.targets={{.state=OFFERED,.device=a}}};
 drop_input(0,VPAD_BUTTON_A,NULL,NULL,&closing,&host,&listener);
 assert(view.drop_plan&&drop_pending.count==3&&drop_pending.changed&&!drop_pending.yes&&!drops);
 view.connections[0].device.name[0]='X';
 drop_input(DROP_YES,0,NULL,NULL,&closing,&host,&listener);
 assert(!view.drop_plan&&!drops&&batches[0].targets[0].state==UPLOADING);
 view.connections[0].device=a;view.drop_plan=&drop_pending;
 drop_input(DROP_YES,0,NULL,NULL,&closing,&host,&listener);
 assert(drops==1&&!view.drop_plan&&batches[0].targets[0].state==SEND_FAILED&&batches[0].targets[0].interrupted);
 assert(!strcmp(batches[0].targets[0].resume.id,"ticket")&&batches[0].targets[0].resume.offset==65536&&batches[0].targets[0].progress==46);
 assert(batches[0].targets[1].state==UPLOADING&&!batches[0].targets[1].interrupted&&batches[0].targets[1].progress==12);
 assert(batches[1].targets[0].state==SEND_FAILED&&batches[2].targets[0].state==SEND_FAILED);
 batches[1].targets[0].state=QUEUED;batches[1].targets[0].device.port=124;
 drop_collect(&drop_pending);assert(drop_pending.ambiguous&&!send_queue_drop_apply(&drop_pending)&&batches[1].targets[0].state==QUEUED);
 /* The same entry point invoked by the simulated Equipos footer. A canceled
    review changes neither sample nor real state. A confirmed review cancels
    only the synthetic LAN rows, never the combined scenario's Drive rows. */
 view=(UiView){.notch_preview_scenario=4,.notch_preview_level=2,.notch_preview_ips=7,.notch_preview_probe_peer=1,.notch_preview_probe=20};
 demo=(UiView){.notch_demo=true,.connection_count=3};
 demo.connections[0].device=a;demo.connections[1].device=b;
 demo.connections[2].device=(LanServer){.host="192.0.2.3",.name="PC 2"};
 preview_reset(&view.preview_queue,100);
 demo_drop_all_open();assert(view.drop_plan&&drop_pending.sim&&drop_pending.peers_n==3&&drop_pending.count==4&&drop_demo_mask(&drop_pending)==7);
 for(size_t i=0;i<drop_pending.count;++i)assert(drop_pending.ops[i].key%3!=2&&drop_pending.ops[i].peer==drop_pending.ops[i].key%3);
 drop_input(DROP_NO,0,NULL,NULL,&closing,&host,&listener);
 assert(!view.drop_plan&&!view.notch_preview_cancelled&&!view.notch_preview_disconnected&&drops==1);
 demo_drop_all_open();drop_input(DROP_YES,0,NULL,NULL,&closing,&host,&listener);
 assert(!view.drop_plan&&view.notch_preview_disconnected==7&&view.notch_preview_cancelled==27);
 assert(!view.notch_preview_ips&&!view.notch_preview_probe&&drops==1&&batches[1].targets[0].state==QUEUED);
 return 0;
}
"""
with tempfile.TemporaryDirectory() as td:
 p=Path(td);(p/'check.c').write_text(s,encoding='utf8');exe='check.exe' if os.name=='nt' else 'check'
 args=['cl','/nologo','/utf-8','/std:c11','check.c'] if shutil.which('cl') else ['cc','-std=c11','check.c','-o',exe]
 subprocess.run(args,cwd=p,check=True);subprocess.run([str(p/exe)],cwd=p,check=True)
print('Peer impact: exact list, safe default, reconfirmation on queue changes, preserved checkpoint, unrelated peer protected.')
