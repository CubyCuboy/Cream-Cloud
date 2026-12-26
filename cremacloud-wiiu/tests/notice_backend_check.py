"""Verify operation-specific retries/withdrawals against the actual backend guards."""
from pathlib import Path
import tempfile,subprocess,shutil,os
root=Path(__file__).resolve().parents[1];s=(root/'send_queue.c').read_text('utf8');l=(root/'lan.c').read_text('utf8');d=(root/'drive.c').read_text('utf8')
q=s[s.index('static bool retry_failed('):s.index('static void log_field(')]
w=s[s.index('bool send_queue_withdraw('):s.index('bool send_queue_control(')]
ow=l[l.index('bool lan_withdraw_offer('):l.index('static void poll_download(')]
drive=d[d.index('bool drive_can_retry_ticket('):d.index('static bool retry_saved_request(void){')]
code=r'''
#include <assert.h>
#include <stdbool.h>
#include <string.h>
#include <stddef.h>
#include <errno.h>
enum{SEND_FAILED=1,QUEUED,OFFERED,SEND_CANCELLED,QUEUE_BATCHES=2,OUTBOX_LIMIT=2,DOWNLOAD,UPLOAD};
static int lock,wake,revision,t,removals,busy,outbox_lock;
typedef struct {int state,ended_at,progress;unsigned attempts;struct{char id[8];}resume;char offer_id[33];bool interrupted,recovery_locked;int device;}Destination;
typedef struct {unsigned id,count; bool working; Destination targets[2];}Batch;
static bool lan_peer_excluded(const int *device){return *device!=0;}
static Batch batches[2];
static int pthread_mutex_lock(int*p){return 0;}
static int pthread_mutex_trylock(int*p){return busy;}
static int pthread_mutex_unlock(int*p){return 0;}
static int pthread_cond_signal(int*p){return 0;}
static void home_menu_protect(void){}
static unsigned OSGetSystemTime(void){return ++t;}
static struct {int address;char id[33],path[32];}offers[2];
static struct {int file;char id[33];}download;
static int remove_stage(const char*path){assert(!strcmp(path,"staged-copy"));++removals;return 0;}
#define remove remove_stage
static struct {bool linked,pending;}view;
static bool active;static int failed=DOWNLOAD;static unsigned failure_ticket=14,calls;
static bool retry_saved_request(void){++calls;failure_ticket=0;return true;}
'''+ow+q+w+drive+r'''
int main(void){
 batches[0].id=4;batches[0].count=2;Destination *a=&batches[0].targets[0],*b=&batches[0].targets[1];
 a->state=b->state=SEND_FAILED;a->attempts=2;b->attempts=3;
 assert(!send_queue_retry_attempt(4,1,2)&&b->state==SEND_FAILED);
 b->interrupted=true;b->device=1;assert(!send_queue_retry_attempt(4,1,3));
 b->device=0;batches[0].working=true;assert(!send_queue_retry_attempt(4,1,3));batches[0].working=false;
 assert(send_queue_retry_attempt(4,1,3)&&a->state==SEND_FAILED&&b->state==QUEUED);
 assert(!send_queue_retry_attempt(4,1,3));
 b->state=OFFERED;strcpy(b->offer_id,"offer-12");offers[0].address=2;strcpy(offers[0].id,"offer-12");strcpy(offers[0].path,"staged-copy");
 assert(!send_queue_withdraw(4,1,2)&&!removals);
 download.file=1;strcpy(download.id,"offer-12");assert(!send_queue_withdraw(4,1,3)&&!removals);
 download.file=0;assert(!send_queue_withdraw(2,0,2)&&!removals);
 assert(send_queue_withdraw(4,1,3)&&removals==1&&b->state==SEND_CANCELLED);
 view.linked=true;assert(!drive_retry_snapshot(0)&&!drive_retry_snapshot(15)&&!calls);
 active=true;assert(!drive_retry_snapshot(14));active=false;view.linked=false;assert(!drive_retry_snapshot(14));
 view.linked=true;assert(drive_retry_snapshot(14)&&calls==1);assert(!drive_retry_snapshot(14)&&calls==1);
 failure_ticket=21;failed=999;assert(!drive_retry_snapshot(21));failed=UPLOAD;assert(drive_retry_snapshot(21)&&calls==2);
 /* Scoped publication clears its ticket and failed action before exposure;
    the actual backend guard must reject earlier and zero tickets. */
 failed=-1;failure_ticket=0;assert(!drive_retry_snapshot(21)&&!drive_retry_snapshot(0)&&calls==2);
 return 0;
}
'''
assert 'failure_ticket=++failure_sequence;issue_ticket=0;' in d
assert 'if((action==DOWNLOAD||action==UPLOAD)&&!slot_active)issue_ticket=failure_ticket;' in d
scoped=d[d.index('if(slot_active&&action==UPLOAD){'):d.index('strcpy(failed_request.name, filename);',d.index('if(slot_active&&action==UPLOAD){'))]
assert 'failed=-1;failure_ticket=issue_ticket=0;' in scoped and 'slot_clear();' in scoped
assert 'pending_offer.serial=++consent_sequence;' in l
with tempfile.TemporaryDirectory() as f:
 f=Path(f);(f/'check.c').write_text(code,'utf8');exe='check.exe' if os.name=='nt' else 'check'
 subprocess.run(['cl','/nologo','/std:c11','check.c'] if shutil.which('cl') else ['cc','-std=c11','check.c','-o',exe],cwd=f,check=True)
 subprocess.run([str(f/exe)],cwd=f,check=True)
print('Exact send/Drive retry, immutable attempt/receipt IDs, in-flight withdrawal protection: OK.')
