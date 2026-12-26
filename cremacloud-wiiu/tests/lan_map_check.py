from pathlib import Path
import os
import shutil
import subprocess
import tempfile

root=Path(__file__).resolve().parents[1]
ui=(root/'ui.c').read_text(encoding='utf-8')
main=(root/'main.c').read_text(encoding='utf-8')
lan=(root/'lan.c').read_text(encoding='utf-8')
def block(src, start, stop):
    a=src.index(start)
    return src[a:src.index(stop,a)]

source=r'''
#include <stdio.h>
#include <ctype.h>
#include <string.h>
#include <assert.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include "cJSON.h"
typedef int64_t OSTime;
typedef struct { int x,y,w,h; } Rect;
#include "workspace_width.h"
typedef struct { char host[16],name[80],type[24];unsigned short port;bool client_only; } LanServer;
static bool compact_drawer;
typedef struct { uint64_t probe_started,probe_ended; bool probe_ok; const char *status; int probe_ms,status_ms; bool live_measured; LanServer device; } UiConnection;
typedef struct { size_t connection_count; UiConnection connections[6]; LanServer lan_detail_peer; } UiView;
typedef struct { OSTime probe_started,probe_ended; bool probe_ok; } OutboundLink;
#define OSMillisecondsToTicks(x) (x)
#define OSTicksToMilliseconds(x) (x)
#define OSSecondsToTicks(x) ((x)*1000)
static OSTime OSGetSystemTime(void){static OSTime t; return ++t;}
'''+block((root/'lan.h').read_text(encoding='utf8'),'enum { PROBE_LEG_MS','#include')+block(ui,'enum { LAN_MAP_CARDS','static const Rect drive_entry')+block(ui,'typedef struct { int cable, sweep;','static bool lan_probe_repaint')+block(ui,'static void lan_point','static void lan_wire_stroke')+block(main,'static OSTime probe_result_time','static size_t slot_for')+block(ui,'static bool notch_measured(const UiConnection *link)\n{','static void draw_connection_bars')+r'''
enum { LAN_PROBE_ID_CAP=65 };
typedef enum { LAN_PROBE_NONE, LAN_PROBE_RUNNING, LAN_PROBE_MEASURED, LAN_PROBE_FAILED } LanProbePhase;
typedef struct { LanProbePhase phase; bool requested_by_host; unsigned revision; int ms; char id[LAN_PROBE_ID_CAP]; } LanHostedProbe;
static unsigned hosted_revision;
enum{LAN_MAX_SERVERS=8,LAN_RECENT_MAX=6};
typedef struct { char name[160],state[16];uint64_t bytes,total; } LanRecentEntry;
typedef int pthread_mutex_t;
#define PTHREAD_MUTEX_INITIALIZER 0
static void pthread_mutex_lock(pthread_mutex_t *m){(void)m;}
static void pthread_mutex_unlock(pthread_mutex_t *m){(void)m;}
typedef struct { LanServer device; bool ready; OSTime seen,probe_started; LanHostedProbe probe; } LanPeer;
static uint32_t client_address=1;
static LanPeer android_peer={.device={.name="NX721J",.type="android"},.ready=true,.seen=1};
static int host_code;
static bool fake_disconnect;
static LanPeer *find_peer(uint32_t address,bool allow_create) {
    (void)allow_create; return address==1?&android_peer:NULL;
}
static bool disconnected(uint32_t address){ return address==1 && fake_disconnect; }
static void http_reply(int code,const char *reason,const char *body) {
    (void)reason; assert(strstr(body,"ok")||strstr(body,"closed_by_server")); host_code=code;
}
typedef struct { char text[512]; } LanResponse;
static const char *reply;
static char posted[255];
static bool request_with_pump(const LanServer *s,const char *path,const void *body,size_t size,int code,LanResponse *response,bool logs,bool (*run)(void),bool poll)
{
    (void)s;(void)logs;(void)poll;(void)code;
    if(!run())return false;
    if(body && !strcmp(path,"/api/v1/verify-report")) snprintf(posted,sizeof(posted),"%.*s",(int)size,(const char *)body);
    snprintf(response->text,sizeof(response->text),"%s",reply);
    return true;
}
static bool connected(void){return true;}
'''+block(lan,'static const char *json_field','static bool json_matches')+r'''
#define LAN_PROTOCOL_APP "Crema Cloud"
'''+block(lan,'static bool json_matches','static void lan_display_ssid')+r'''
static bool remote_closed_event;
static void record_remote_close(const LanServer *s){(void)s;remote_closed_event=true;}
'''+block(lan,'static bool peer_reports_close','static bool verified')+block(lan,'static bool dock_probe_id_valid','void lan_notify_disconnect')+block(lan,'static const char *packet_field','static void handle_host_packet')+r'''
int main(void) {
#ifdef _WIN32
  _set_error_mode(_OUT_TO_STDERR);
#endif
  UiView detail={.connection_count=2,.connections={
      {.device={.host="192.0.2.1",.name="Test",.type="pc",.port=3030}},
      {.device={.host="192.0.2.2",.name="Test",.type="pc",.port=3030}}}};
  detail.lan_detail_peer=detail.connections[1].device;
  assert(lan_detail_connection(&detail)==&detail.connections[1]);
  detail.lan_detail_peer.port++;
  assert(!lan_detail_connection(&detail));
  compact_drawer=true;
  assert(lan_detail_back().x>=48 && lan_detail_test().x+lan_detail_test().w<=840);
  compact_drawer=false;
  Rect root=proto_lan_console;
  Rect map=proto_lan_map;
  for(unsigned wide=0;wide<2;++wide){
    Rect host=pane_rect(wide,proto_lan_host),find=pane_rect(wide,proto_lan_find),ip=pane_rect(wide,proto_lan_ip);
    assert(host.x==(wide?48:168)&&ip.x+ip.w<=840&&host.x+host.w<find.x&&find.x+find.w<ip.x);
    assert(wide?find.w>proto_lan_find.w:find.w==proto_lan_find.w);
    assert(pane_rect(wide,proto_lan_probe_all).x>pane_rect(wide,proto_lan_drop).x);
  }
  assert(abs((2*root.x+root.w)-(2*map.x+map.w))<=1);
  assert(abs((2*root.y+root.h)-(2*map.y+map.h))<=1);
  Rect ip_button=proto_lan_show_ip;
  assert(ip_button.x>=map.x && ip_button.x+ip_button.w<=map.x+map.w);
  assert(ip_button.y>=49 && ip_button.y+ip_button.h<proto_lan_host.y);
  assert(proto_lan_host.w>=200&&proto_lan_find.w>=220);
  assert(proto_lan_host.x+proto_lan_host.w<=proto_lan_find.x);
  assert(proto_lan_find.x+proto_lan_find.w<=proto_lan_ip.x);
  for(unsigned ms=0;ms<3000;++ms){
    LanSearchWave server=lan_server_wave(root,ms);
    assert(server.opacity<=210 && server.bounds.x<root.x && server.bounds.y<root.y);
    assert(server.bounds.x+server.bounds.w>root.x+root.w);
  }
  for(unsigned ms=0;ms<2880;++ms)for(unsigned n=0;n<2;++n){
    LanSearchWave wave=lan_search_wave(root,ms,n);
    Rect r=wave.bounds;
    assert(wave.opacity<=210 && wave.radius>=12);
    assert(r.x>=map.x+2&&r.y>=map.y+2);
    assert(r.x+r.w<=map.x+map.w-2&&r.y+r.h<=map.y+map.h-2);
    assert(r.x<root.x&&r.y<root.y&&r.x+r.w>root.x+root.w&&r.y+r.h>root.y+root.h);
    for(size_t i=0;i<6;++i){
        Rect peer=lan_map_card(i);
        assert(r.x>=peer.x+peer.w || r.x+r.w<=peer.x);
        Rect eye=lan_map_peer_ip(peer);
        Rect open=lan_map_action_for(peer,false),hidden=lan_map_action_for(peer,true);
        assert(open.x>=eye.x+eye.w && hidden.x==eye.x && hidden.w>open.w &&
               hidden.x+hidden.w==peer.x+peer.w-7);
        assert(r.x>=eye.x+eye.w || r.x+r.w<=eye.x || r.y>=eye.y+eye.h || r.y+r.h<=eye.y);
    }
  }
  /* A themed return only begins after the backend provided its real reply. */
  UiConnection pending={.probe_started=100,.status="Probando."};
  for(OSTime ms=100;ms<10000;ms+=17)assert(!lan_map_pulse(&pending,ms).returning);
  pending.probe_ended=100+PROBE_LEG_MS+PROBE_HOLD_MS+200;pending.probe_ok=true;
  assert(!lan_map_pulse(&pending,pending.probe_ended-1).returning);
  assert(lan_map_pulse(&pending,pending.probe_ended+1).returning);
  pending.probe_ok=false;assert(!lan_map_pulse(&pending,pending.probe_ended+1).returning&&lan_map_pulse(&pending,pending.probe_ended+1).failed);
  /* Smooth subpixel travel: 30 consecutive frames actually move, not
     just five integer-pixel jumps over the complete cycle. */
  unsigned last=0;for(unsigned i=0;i<30;++i){LanSearchWave a=lan_search_wave(root,50+i*16,0);
    unsigned distance=(unsigned)(root.x-a.bounds.x)*256+a.fraction;assert(distance>last);last=distance;}
  assert(lan_search_wave(root,0,0).opacity==0);
  assert(lan_search_wave(root,120,0).opacity==210);
  assert(lan_search_wave(root,1439,0).opacity==0);
  for(size_t i=0;i<6;i++){
    int x,y;
    Rect tile=lan_map_card(i);
    assert(tile.y>=139 && tile.y+tile.h<=434 && tile.h>=85);
    Rect ip=lan_map_peer_ip(tile),action=lan_map_peer_action(tile);
    assert(action.x>=tile.x && action.x+action.w<=tile.x+tile.w);
    assert(ip.y>=tile.y && ip.y+ip.h<=tile.y+tile.h);
    assert(ip.x>=tile.x && ip.x+ip.w<action.x && ip.w>=90);
    assert(ip.y==action.y && ip.h==action.h);
    assert(ip.x>=map.x && ip.x+ip.w<=map.x+map.w);
    lan_point(root,tile,i,0,&x,&y); assert(x==(i%2?root.x+root.w:root.x));
    lan_point(root,tile,i,1000,&x,&y); assert(x==(i%2?tile.x:tile.x+tile.w));assert(y==tile.y+tile.h/2);
    if(i+2<6)for(int t=0;t<=1000;t+=10){
      int xx,yy;lan_point(root,lan_map_card(i+2),i+2,t,&xx,&yy);
      lan_point(root,tile,i,t,&x,&y);assert(y<yy);
    }
  }
  assert(lan_map_first(0)==0&&lan_map_first(5)==0&&lan_map_first(6)==6&&lan_map_first(14)==12);
  UiConnection good={100,180,true}, late={100,5400,true}, missing={100,7000,false}, waiting={100,0,false};
  good.status="Conectado"; good.probe_ms=41;
  assert(connection_bars(&good)==3);
  good.live_measured=true;good.status_ms=16;assert(connection_bars(&good)==4);good.live_measured=false;
  good.probe_ms=-1; assert(connection_bars(&good)==0);
  good.probe_ms=15; good.status="Desconectado"; assert(connection_bars(&good)==0);
  assert(lan_map_pulse(&good,100).cable==0);
  assert(lan_map_pulse(&good,950).cable==1000);
  assert(lan_map_pulse(&good,1200).cable==1000);
  assert(lan_map_pulse(&good,1700).cable<1000);
  assert(lan_map_pulse(&good,2430).flash);
  assert(probe_result_time(&(OutboundLink){100,180,true})==2450);
  assert(probe_result_time(&(OutboundLink){100,5400,true})==6250);
  assert(probe_result_time(&(OutboundLink){100,7000,false})==7000);
  assert(!lan_map_pulse(&missing,6999).failed && lan_map_pulse(&missing,7000).failed);

  assert(!lan_map_pulse(&good,2571).active);
  assert(lan_map_pulse(&late,4500).cable==1000);
  assert(lan_map_pulse(&late,5500).cable<1000);
  assert(lan_map_pulse(&missing,7100).cable==-1);
  assert(lan_map_pulse(&waiting,1300).cable==1000);
  LanServer server={.name="PC",.type="windows"};char id[LAN_PROBE_ID_CAP];
  reply="{\"mutual_verified\":true,\"closed_by_server\":false,\"reported_ready\":true,\"server_name\":\"PC\",\"server_device_type\":\"windows\",\"peers\":[{\"name\":\"Wii U\",\"type\":\"wiiu_app\",\"ping\":true,\"packet\":true,\"dock_request_id\":\"nested\"}],\"dock_probe_phase\":\"RUNNING\",\"dock_probe_ms\":null,\"dock_measure_here\":true,\"dock_request_id\":\"-1234\"}";
  assert(lan_poll_probe_request(&server,id,connected,NULL) && !strcmp(id,"-1234"));
  reply="{\"mutual_verified\":true,\"server_name\":\"PC\",\"server_device_type\":\"windows\",\"recent_activity\":[{\"name\":\"clip.mp4\",\"state\":\"partial\",\"bytes\":256,\"total\":512}]}";
  LanRecentEntry rows[LAN_RECENT_MAX];
  assert(lan_poll_probe_request(&server,id,connected,NULL));
  assert(lan_peer_recent(&server,rows)==1 && !strcmp(rows[0].name,"clip.mp4") && rows[0].bytes==256);
  strcpy(server.name,"Other");
  assert(lan_peer_recent(&server,rows)==0);
  strcpy(server.name,"PC");
  reply="{\"mutual_verified\":false,\"dock_probe_phase\":\"RUNNING\",\"dock_measure_here\":true,\"dock_request_id\":\"-1234\"}";
  assert(!lan_poll_probe_request(&server,id,connected,NULL) && !*id);
  reply="{\"mutual_verified\":true,\"server_name\":\"PC\",\"server_device_type\":\"windows\",\"dock_probe_phase\":\"RUNNING\",\"dock_measure_here\":false,\"dock_request_id\":\"-1234\"}";
  assert(lan_poll_probe_request(&server,id,connected,NULL) && !*id);
  reply="{\"mutual_verified\":true,\"server_name\":\"PC\",\"server_device_type\":\"windows\",\"dock_probe_phase\":\"RUNNING\",\"dock_measure_here\":true,\"dock_request_id\":\"bad/id\"}";
  assert(lan_poll_probe_request(&server,id,connected,NULL) && !*id);
  reply="{\"mutual_verified\":true,\"server_name\":\"PC\",\"server_device_type\":\"windows\",\"peers\":[{\"dock_probe_phase\":\"RUNNING\",\"dock_measure_here\":true,\"dock_request_id\":\"nested\"}],\"dock_probe_phase\":null}";
  assert(lan_poll_probe_request(&server,id,connected,NULL) && !*id);
  strcpy(server.name,"PC");strcpy(server.type,"windows");
  int ms;
  reply="{\"mutual_verified\":false,\"closed_by_server\":true,\"server_name\":\"Different PC\",\"server_device_type\":\"windows\"}";
  assert(!lan_poll_probe_request(&server,id,connected,&ms) && !remote_closed_event);
  reply="{\"mutual_verified\":false,\"closed_by_server\":true,\"server_name\":\"PC\",\"server_device_type\":\"windows\"}";
  assert(!lan_poll_probe_request(&server,id,connected,&ms) && remote_closed_event && ms==-1);
  remote_closed_event=false;
  reply="{\"app\":\"Crema Cloud\",\"protocol_version\":1,\"status\":\"ok\",\"device_type\":\"windows\",\"device_name\":\"PC\"}";
  assert(lan_measure_probe(&server,connected,&ms) && ms>0);
  strcpy(server.name,"Different PC");
  assert(!lan_measure_probe(&server,connected,&ms) && ms==-1);
  reply="{\"ok\":true}";
  assert(lan_report_probe_result(&server,"-1234",41,connected));
  assert(strstr(posted,"\"dock_request_id\":\"-1234\"") && strstr(posted,"\"dock_probe_ms\":41"));
  assert(lan_report_probe_result(&server,"-1234",-1,connected));
  assert(strstr(posted,"\"dock_probe_phase\":\"FAILED\"") && strstr(posted,"\"dock_probe_ms\":null"));
  assert(!lan_report_probe_result(&server,"bad/id",41,connected));
  LanHostedProbe probe={0};
  /* Wii U hosting: Android may publish its verified initial measurement. */
  assert(hosted_probe_update(&probe,"",LAN_PROBE_MEASURED,31) && probe.ms==31);
  assert(!hosted_probe_update(&probe,"stale",LAN_PROBE_MEASURED,8));
  assert(hosted_probe_update(&probe,"android",LAN_PROBE_RUNNING,-1));
  assert(!hosted_probe_update(&probe,"",LAN_PROBE_MEASURED,10));
  assert(!hosted_probe_update(&probe,"stale",LAN_PROBE_MEASURED,10));
  assert(!hosted_probe_update(&probe,"android",LAN_PROBE_MEASURED,-1));
  assert(hosted_probe_update(&probe,"android",LAN_PROBE_MEASURED,29) && probe.ms==29 && !probe.requested_by_host);
  /* Wii U hosting and asking the already paired Android client to measure. */
  probe=(LanHostedProbe){.phase=LAN_PROBE_RUNNING,.requested_by_host=true,.id="wiiu",.ms=-1};
  assert(!hosted_probe_update(&probe,"desktop",LAN_PROBE_RUNNING,-1));
  assert(!hosted_probe_update(&probe,"stale",LAN_PROBE_MEASURED,14));
  assert(hosted_probe_update(&probe,"wiiu",LAN_PROBE_MEASURED,12) && probe.ms==12 && probe.requested_by_host);

  /* Exercise the host's actual HTTP report handler with an Android payload. */
  handle_host_verify_report("{\"name\":\"NX721J\",\"type\":\"android\","
    "\"dock_probe_phase\":\"STABLE\",\"dock_probe_ms\":9,\"dock_request_id\":null}");
  assert(host_code==200 && android_peer.probe.ms==9);
  unsigned revision=android_peer.probe.revision;
  handle_host_verify_report("{\"name\":\"A different phone\",\"type\":\"android\","
    "\"dock_probe_phase\":\"STABLE\",\"dock_probe_ms\":4,\"dock_request_id\":null}");
  assert(host_code==409 && android_peer.probe.revision==revision);
  fake_disconnect=true;
  handle_host_verify_report("{\"name\":\"NX721J\",\"type\":\"android\","
    "\"dock_probe_phase\":\"STABLE\",\"dock_probe_ms\":4,\"dock_request_id\":null}");
  assert(host_code==409 && android_peer.probe.revision==revision);
  fake_disconnect=false;
  android_peer.probe=(LanHostedProbe){.phase=LAN_PROBE_RUNNING,.requested_by_host=true,.id="wiiu-host-1",.ms=-1};
  handle_host_verify_report("{\"name\":\"NX721J\",\"type\":\"android\","
    "\"dock_probe_phase\":\"STABLE\",\"dock_probe_ms\":14,\"dock_request_id\":\"stale\"}");
  assert(host_code==409 && android_peer.probe.phase==LAN_PROBE_RUNNING);
  handle_host_verify_report("{\"name\":\"NX721J\",\"type\":\"android\","
    "\"dock_probe_phase\":\"STABLE\",\"dock_probe_ms\":14,\"dock_request_id\":\"wiiu-host-1\"}");
  assert(host_code==200 && android_peer.probe.ms==14 && android_peer.probe.requested_by_host);
  return 0;
}
'''
assert main.count('if (!start_link(CONNECT_LINK,slot,peer))')==1
assert main.count('connection_request_link(outbound,')>=3
assert main.count('connection_queue_probe(outbound,')>=3
assert main.count('connection_request_drop(outbound,')>=2 and 'drop_open(peers_to_close,n,' in main and 'connection_finish_drop(pool,&p->peers[i]' in main
assert 'wireless update' not in ui
assert 'lan_scan_motion || lan_arrival_motion || notch_motion_repaint' in ui
assert 'lan_draw_search_waves(output,own,now)' in ui
assert 'if (!view->lan_private_ips && contains(pane_rect(compact_drawer,proto_lan_show_ip)' in ui
assert 'operation != TEST_LINK && link_job.probe_ms>=0' in main
assert 'lan_host_probe_begin(&link->device)' in main
assert 'peer->device.type,packet_field(root,"type")' in lan
with tempfile.TemporaryDirectory() as tmp:
    path=Path(tmp)
    shutil.copyfile(root/'workspace_width.h',path/'workspace_width.h')
    (path/'check.c').write_text(source,encoding='utf-8')
    for name in ('cJSON.h','cJSON.c'):
        shutil.copyfile(root/'third_party'/name,path/name)
    if shutil.which('cl'):
        args=['cl','/nologo','/std:c11','/utf-8','check.c','cJSON.c']
    else:
        args=['cc','-std=c11','check.c','cJSON.c','-lm','-o','check'+('.exe' if os.name=='nt' else '')]
    subprocess.run(args,cwd=tmp,check=True)
    subprocess.run([str(path/('check.exe' if os.name=='nt' else 'check'))],cwd=tmp,check=True)
print('LAN route geometry, probe timing, Wii U client status, and Wii U host IP/identity/request checks passed.')
