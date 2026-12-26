"""Exercise the real LAN retirement/actions with a mock transport; no network or user data."""
from pathlib import Path
import os,shutil,subprocess,tempfile
root=Path(__file__).resolve().parents[1]
main=(root/'main.c').read_text('utf8'); lan=(root/'lan.c').read_text('utf8');ui=(root/'ui.c').read_text('utf8')
def piece(s,a,b):
 p=s.index(a);return s[p:s.index(b,p+len(a))]
def func(s,a):
 p=s.index(a);end=s.index('\n}',p)+2;return s[p:end]+'\n'
h=piece(main,'static LanServer nearby[','static struct {')
source=r'''
#include <assert.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>
enum {LAN_MAX_SERVERS=8,CONNECTION_LIMIT=16,CONNECT_LINK,CHECK_LINK,TEST_LINK,DISCONNECT_LINK};
typedef struct { char host[16];unsigned short port;bool client_only; } LanServer;
typedef struct { LanServer device;bool disconnected,manual_test;unsigned client_test_start,probe_reveal,retries; } OutboundLink;
static struct {bool active;int operation;size_t slot;LanServer device;} link_job;
static struct {const LanServer *target;} view;static struct { bool started; } discovery;
static char excluded[16];static unsigned starts,allows,cancels;
static bool lan_peer_excluded(const LanServer *p){return !strcmp(p->host,excluded);}
static unsigned healed;static void nc_heal_peer(const LanServer *p){assert(p->port);++healed;}
static void lan_forget_peer(const LanServer *p){strcpy(excluded,p->host);}
static void lan_allow_peer(const LanServer *p){if(lan_peer_excluded(p))excluded[0]=0;++allows;}
static void cancel_link(void){link_job.active=false;++cancels;}
static bool same_device(const LanServer *a,const LanServer *b){return !strcmp(a->host,b->host)&&a->port==b->port;}
static bool start_link(int op,size_t slot,const LanServer *p){++starts;return !link_job.active;}
static size_t slot_for(OutboundLink *pool,const LanServer *p){
 size_t free=CONNECTION_LIMIT;for(size_t i=0;i<CONNECTION_LIMIT;++i){
 if(pool[i].device.port&&same_device(&pool[i].device,p))return i;
 if(!pool[i].device.port&&free==CONNECTION_LIMIT)free=i;}return free;
}
''' +h+''.join(func(main,k) for k in ['static bool connection_request_link(', 'static bool connection_queue_probe(', 'static void connection_retire_device(', 'static void connection_finish_drop('])+r'''
int main(void){
  LanServer a={"192.0.2.3",8765},b={"192.0.2.7",8765},closing[8]={0};size_t pending=0;
  OutboundLink links[16]={0};links[1].device=a;links[1].manual_test=true;
  links[9].device=a;links[9].device.client_only=true;links[3].device=b;
  nearby[0]=a;nearby[1]=b;nearby_count=2;
  discovery.started=true;link_job.active=true;link_job.operation=TEST_LINK;link_job.device=a;view.target=&a;
  connection_finish_drop(links,&links[1].device,closing,&pending);assert(healed==1);
  assert(!view.target&&!link_job.active&&cancels==1&&!links[1].device.port&&!links[9].device.port&&links[3].device.port);
  assert(!inventory_has_host(nearby,nearby_count,a.host)&&inventory_has_host(nearby,nearby_count,b.host));
  assert(pending==1&&same_device(&closing[0],&a)&&lan_peer_excluded(&a));
  assert(!connection_queue_probe(links,&a,true)&&!connection_request_link(links,&a,true)&&!starts&&!allows);
  /* Even a successful completion of a scan started before this action cannot republish a. */
  LanServer stale[]={a,b};size_t count=2;
  for(size_t j=0;j<ignored_during_scan_count;++j)inventory_remove_host(stale,&count,ignored_during_scan[j].host);
  assert(count==1&&same_device(stale,&b));
  ignored_during_scan_count=0;nearby[1]=a;nearby_count=2; /* active fresh discovery */
  assert(lan_peer_excluded(&a)&&!connection_queue_probe(links,&a,false)&&!links[1].device.port);
  assert(connection_request_link(links,&a,true)&&starts==1&&allows==1&&!lan_peer_excluded(&a));
  return 0;
}
'''
assert 'if (manual && !lan_peer_excluded(manual)' in main
assert 'if(discovery.started && ignored_during_scan_count' in main and 'ignored_during_scan_count=0;' in main
assert 'while(lan_take_closed_peer(&remote_close))' in main and 'if(client&&(!seen||(now>=seen&&now-seen>OSSecondsToTicks(60))))' in main
assert 'bool linked=(peer&&peer->ready)||remote_verified(client_address)' in lan
assert 'if(lan_gpu_ring(output,&ring,flat' in ui and 'float frac=ring->fraction/256.f' in ui
assert 'if(lan_motion.hosting)calls+=lan_draw_waves(output,own,now,false);' in ui and 'if(lan_motion.scanning)calls+=lan_draw_search_waves' in ui
with tempfile.TemporaryDirectory() as d:
 p=Path(d);(p/'check.c').write_text(source,'utf8')
 name='check.exe' if os.name=='nt' else 'check'
 subprocess.run(['cl','/nologo','/std:c11','/utf-8','check.c'] if shutil.which('cl') else ['cc','-std=c11','check.c','-o',name],cwd=p,check=True)
 subprocess.run([str(p/name)],cwd=p,check=True)
print("Verified dual-role slot retirement, blocked stale scan/probe/reconnect, fresh discovery then explicit link, and live wave path.")
