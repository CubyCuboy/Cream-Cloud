"""Exercise the actual native worker's stage lifecycle against a synchronous mock peer."""
from pathlib import Path
import os,shutil,subprocess,tempfile
root=Path(__file__).resolve().parents[1]
q=(root/'send_queue.c').read_text(encoding='utf8')
def cut(a,b):
 i=q.index(a);return q[i:q.index(b,i)]
s=r"""
#include <stdint.h>
#include "account_export_choice.h"
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <assert.h>
#include <sys/stat.h>
#ifdef _WIN32
#include <direct.h>
#define mkdir(a,b) _mkdir(a)
#endif
typedef uint64_t OSTime;
#define QUEUE_BATCHES 4
#define QUEUE_MAX_TARGETS 4
#define ARCHIVE_PROFILES 1
#define CREAM_TEMP_DIR "/tmp"
#define CREAM_BACKUP_DIR "/backups"
#define SAVE_TREE_MIME "tree"
#define cc_text(id) "Waiting"
typedef struct {int count;} BackupInfo;
typedef struct {char game[32];} SaveExport;
typedef struct {char name[32];} ArchiveProfile;
typedef struct {char name[32],host[16],type[24];} LanServer;
typedef struct {char id[33],sha[65];long offset;} LanResumeSend;
typedef enum {QUEUED,PACKING,UPLOADING,SENT,OFFERED,SEND_REJECTED,SEND_FAILED,SEND_CANCELLED,RECONNECTING} SendState;
typedef enum {TRANSFER_PAUSE,TRANSFER_RESUME,TRANSFER_CANCEL,TRANSFER_PRIORITIZE} TransferControl;
typedef int pthread_mutex_t,pthread_cond_t,pthread_t;
#define PTHREAD_MUTEX_INITIALIZER 0
#define PTHREAD_COND_INITIALIZER 0
#define _Atomic
#define pthread_mutex_lock(x) ((void)0)
#define pthread_mutex_unlock(x) ((void)0)
#define pthread_cond_broadcast(x) ((void)0)
static uint64_t tm=12;
#define OSGetSystemTime() (++tm)
#define OSGetTime() (++tm)
#define OSTicksToMilliseconds(t) (t)
static void archive_component(char *d,size_t n,const char *s){snprintf(d,n,"%s",s);}
static unsigned packed_count;
static bool pack(FILE *f){char seq[]="golden-payload";++packed_count;return fwrite(seq,1,sizeof(seq),f)==sizeof(seq);}
#define archive_account(f,...) pack(f)
#define archive_save(...) false
#define archive_save_many(...) false
#define sd_free_space(...) false
#define backup_repack(...) false
#define save_tree_from_zip(...) false
#define media_mime(...) "zip"
#define media_record_send_measured(...) ((void)0)
bool send_queue_control(unsigned,size_t,TransferControl);
""" + cut("typedef struct {","static const char *ticket_source(") + r"""
static bool ticket_write(const Batch*b,Destination*d,bool a){return true;}
static void ticket_retire(const Batch*b,Destination*d){}
static bool lan_recovery_peer_matches(const LanServer*p,bool(*r)(void)){return true;}
""" + cut("static bool unfinished(","static void discard_stage(") + r"""
static FILE *first_stage;
static unsigned order[12],calls,delivered;
static bool lan_upload_file(const LanServer *device,FILE *f,const char *name,const char *mime,
 void (*progress)(unsigned),bool (*running)(void),char *detail,size_t cap,bool *offered,char offer[48],
 void (*reconnect)(bool),LanResumeSend *resume,bool (*checkpoint)(void)){
 *offered=false;offer[0]=0;assert(running()&&f);unsigned who=active_batch->id;order[calls++]=who;
 assert(checkpoint());
 if(who==2&&!resume->offset){
    first_stage=f;strcpy(resume->id,"remote-ticket");resume->offset=7;progress(50);
    /* Older waiting job, source changed and urgent new request. */
    assert(send_queue_control(1,0,TRANSFER_RESUME));
    assert(send_queue_control(3,0,TRANSFER_PRIORITIZE));
    assert(!checkpoint());return false;
 }
 if(who==2){
    assert(f==first_stage&&!strcmp(resume->id,"remote-ticket")&&resume->offset==7);
    char rest[32]={0};assert(fseek(f,resume->offset,SEEK_SET)==0);
    assert(fread(rest,1,sizeof(rest),f)==8&&!strcmp(rest,"payload"));
 }
 ++delivered;progress(100);return true;
}
""" + cut("static void discard_stage(","static void *worker(") + cut("bool send_queue_control(","void send_queue_load_interrupted(") + r"""
static void dispatch(void){
 Batch *b=next_batch();assert(b);b->working=true;b->targets[0].state=PACKING;
 process(b);b->working=false;
}
int main(void){
 for(unsigned i=0;i<3;++i){Batch *b=&batches[i];b->id=i+1;b->count=1;b->account_backup=true;b->account_online=ACCOUNT_ONLINE_EXCLUDE;
  strcpy(b->mount,".");strcpy(b->save.game,"test");}
 assert(send_queue_control(1,0,TRANSFER_PAUSE));dispatch();
 assert(batches[1].targets[0].state==QUEUED&&batches[1].targets[0].progress==50&&batches[1].stage_file);
 dispatch();dispatch();dispatch();
 assert(order[0]==2&&order[1]==3&&order[2]==2&&order[3]==1);
 assert(delivered==3&&packed_count==3&&batches[1].targets[0].attempts==1);
 for(unsigned i=0;i<3;++i){
   char path[256];strcpy(path,batches[i].stage_archive);assert(*path);
   discard_stage(&batches[i]);assert(!batches[i].stage_file);assert(fopen(path,"rb")==NULL);
 }
 return 0;
}
"""
with tempfile.TemporaryDirectory() as d:
 p=Path(d);(p/'stage.c').write_text(s,encoding='utf8');exe='stage.exe' if os.name=='nt' else 'stage'
 args=['cl','/nologo','/std:c11','/utf-8','/I'+str(root),'stage.c'] if shutil.which('cl') else ['cc','-std=c11','-I'+str(root),'stage.c','-o',exe]
 subprocess.run(args,cwd=d,check=True);subprocess.run([str(p/exe)],cwd=d,check=True)
print("Native staged sends: same FILE, confirmed offset and session; automatic order 2→3→2→1; temporary files cleaned.")
