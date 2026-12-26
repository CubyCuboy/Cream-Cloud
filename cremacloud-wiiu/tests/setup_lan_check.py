"""Actual wizard LAN dispatch and completion, with a deterministic network stub."""
from pathlib import Path
import tempfile,shutil,subprocess,os
root=Path(__file__).resolve().parents[1]
main=(root/'main.c').read_text('utf8')
def cut(start,end):
 return main[main.index(start):main.index(end,main.index(start))]
code=r'''
#include "setup_wizard.h"
#include <assert.h>
#include <stdatomic.h>
enum { LAN_MAX_SERVERS=8 };
typedef struct {char name[80];} LanServer;
static LanServer setup_lan_found[LAN_MAX_SERVERS];
static struct {bool started,probe_ok;unsigned setup_kind;size_t count;int probe_ms;atomic_bool cancel;LanServer found[LAN_MAX_SERVERS],manual;} discovery;
static unsigned connect_attempts,jobs;
static bool connected=true,start_allowed=true;
static bool start_network(bool *ac){++connect_attempts;return connected;}
static bool start_scan_kind(const LanServer *p,unsigned kind){
 ++jobs;if(!start_allowed)return false;
 discovery.started=true;discovery.setup_kind=kind;discovery.manual=p?*p:(LanServer){0};
 atomic_store(&discovery.cancel,false);return true;
}
'''+cut('static void setup_lan_cancel(void)','static bool send_file')+cut('static void setup_lan_choose(','static bool start_host(')+r'''
int main(void){
 SetupWizard w={.active=true};bool network=false,ac=false;
 setup_lan_choose(&w,2,&network,&ac);assert(!jobs&&!connect_attempts);
 setup_lan_choose(&w,1,&network,&ac);assert(!jobs&&!connect_attempts);
 setup_lan_choose(&w,0,&network,&ac);assert(jobs==1&&w.lan_state==SETUP_LAN_SCANNING&&connect_attempts==1&&discovery.setup_kind==1);
 setup_lan_choose(&w,0,&network,&ac);assert(jobs==1);
 discovery.started=false;discovery.count=2;strcpy(discovery.found[0].name,"PC");strcpy(discovery.found[1].name,"Phone");
 setup_lan_complete(&w);assert(w.lan_count==2&&w.lan_selected==0&&w.lan_state==SETUP_LAN_FOUND&&!strcmp(w.lan_name,"PC"));
 setup_lan_choose(&w,1,&network,&ac);assert(jobs==1&&w.lan_selected==1&&!strcmp(w.lan_name,"Phone"));
 setup_lan_choose(&w,2,&network,&ac);assert(jobs==2&&discovery.setup_kind==2&&!strcmp(discovery.manual.name,"Phone")&&w.lan_state==SETUP_LAN_PINGING);
 discovery.started=false;discovery.probe_ok=true;discovery.probe_ms=38;setup_lan_complete(&w);
 assert(w.lan_state==SETUP_LAN_PING_OK&&w.lan_ms==38);
 setup_lan_choose(&w,2,&network,&ac);discovery.started=false;discovery.probe_ok=false;discovery.probe_ms=-1;setup_lan_complete(&w);
 assert(w.lan_state==SETUP_LAN_PING_FAILED);
 setup_lan_choose(&w,0,&network,&ac);setup_lan_cancel();assert(atomic_load(&discovery.cancel));
 discovery.started=false;discovery.count=8;setup_lan_complete(&w);assert(!w.lan_count);
 connected=false;network=false;setup_lan_choose(&w,0,&network,&ac);assert(w.lan_state==SETUP_LAN_START_FAILED);
 connected=true;setup_lan_choose(&w,0,&network,&ac);discovery.started=false;discovery.count=0;setup_lan_complete(&w);assert(w.lan_state==SETUP_LAN_EMPTY);
 w.active=false;discovery.setup_kind=1;discovery.count=8;setup_lan_complete(&w);assert(!w.lan_count);
 return 0;
}
'''
worker=cut('static void *scan_worker(', 'static bool start_scan_kind(')
assert 'lan_measure_probe' in worker and 'lan_discover_private' in worker
assert 'lan_register_verified' not in code and 'lan_send_file' not in code and 'lan_verify_background' not in code
assert 'setup_lan_complete(&view.setup);' in main
lan=(root/'lan.c').read_text('utf8')
for label in ('UDP: IPv4 propia=','UDP: servidor compatible','HTTP: puerto=','HTTP: servidor compatible'):
 assert 'if(!private_log)WHBLogPrintf("'+label in lan
with tempfile.TemporaryDirectory() as tmp:
 d=Path(tmp);(d/'wizard.c').write_text(code,encoding='utf8')
 cmd=['cl','/nologo','/std:c11','/utf-8',f'/I{root}','wizard.c'] if shutil.which('cl') else ['cc','-std=c11','-I',str(root),'wizard.c','-o','wizard']
 subprocess.run(cmd,cwd=d,check=True)
 subprocess.run([str(d/('wizard.exe' if os.name=='nt' else 'wizard'))],cwd=d,check=True)
print('Wizard LAN: explicit discovery, device selection, real ping worker route, cancellation, negative/no-network results, no session registration passed.')
