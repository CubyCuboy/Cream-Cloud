"""Exercise real dual-origin check_release with signed TEST fixtures and fake
transport. Neither network, device, SD nor production key is touched."""
from pathlib import Path
import os,re,shutil,subprocess,tempfile
from manifest_fixture import new_test_key,sign,encode,payload,c_string,c_key
root=Path(__file__).resolve().parents[1]
s=(root/'update.c').read_text('utf8')
def cut(a,b):
    i=s.index(a);return s[i:s.index(b,i+1)]
current=re.search(r'#define CREAM_UPDATE_VERSION "([^"]+)"',(root/'update.h').read_text('utf8')).group(1)
key,der,key_id=new_test_key()
def signed(seq,*versions):return encode(sign(key,key_id,encode(payload(seq,versions))))
bodies={
 'A':signed(1,'9.8.7'),
 'B':signed(2,'9.8.7-fix2'),
 'CURRENT':signed(3,current,'0.9.7'),
 'C':signed(4,'9.8.8'),
 'EQUIVOCATION':signed(4,'9.8.9'),
 'PAIR_MISSING':signed(5,current),
 'PAIR':signed(6,current,'0.9.7')
}
damaged=sign(key,key_id,encode(payload(99,('9.9.9',))))
damaged['signature']=('A' if damaged['signature'][0]!='A' else 'B')+damaged['signature'][1:]
bodies['TAMPERED']=encode(damaged)
defs=c_key(der,key_id)+"\n".join(f"#define BODY_{n} {c_string(v)}" for n,v in bodies.items())+"\n"
assert 'worker_retry_ms=0;worker_maintenance=!auto_job;' in s
assert 'worker_retry_ms=0;worker_maintenance=!auto_job||' not in s
assert 'if(!installing&&!recovery_job&&!auto_job&&foreground_seen&&!boot_target[0]&&!boot_backup[0]&&' in s
assert 'mount_path[0]&&(running_app[0]||loader_destination())&&apply_file(running_app))retention_discover=true;' in s
assert 'api.github.com' not in s
code=r"""
#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "update.h"
#include "update_http_policy.h"
#include "update_feed_policy.h"
#include "localization.h"
#include "display_bytes.h"
#include "manifest_test_crypto.h"
#include "update_manifest.h"
#include "update_manifest_checkpoint.h"
"""+defs+cut("#define UPDATE_REPO","typedef struct { FILE *file;")+cut("static bool parse_version","static void fail(")+r"""
static UpdateCatalog worker_catalog;static Metadata signed_catalog;
static UpdateView worker_view;
static UpdateOffer recovery_current,worker_offer;
static char worker_installed_notes[16384],recovery_candidate[768]="backup",running_app[352]="running",staged_app[448];
static bool recovery_job,recovery_ready,worker_maintenance,retention_discover,canceled,checkpoint_blocked;
static char retention_anchor[128];
static uint64_t worker_retry_ms,now_ms;
static unsigned maintenance_count,retention_count,discovery_count;
static CcTextId failure_id;
#define atomic_load(p) (*(p))
#define OSGetSystemTime() now_ms
#define OSTicksToMilliseconds(t) (t)
const char *cc_text(CcTextId id){failure_id=id;return "synthetic response";}
static void fail(const char *status){worker_view.phase=UPDATE_ERROR;snprintf(worker_view.status,sizeof(worker_view.status),"%s",status);}
static void migrate_recovery(const UpdateCatalog *c){(void)c;++maintenance_count;}
static void retain_recovery(const UpdateCatalog *c,const char *a,const char *b,const char *v){assert(c&&c->count&&(!a||a[0])&&!b&&v[0]);++retention_count;if(!a)++discovery_count;}
static bool apply_verify(const char *path,void *arg){const UpdateOffer *o=arg;return recovery_job&&
    ((!strcmp(path,"running")&&!strcmp(o->version,CREAM_UPDATE_VERSION))||(!strcmp(path,"backup")&&!strcmp(o->version,"0.9.7")));}
static CcManifestFloor verified_floor;
static CcManifestFloorResult manifest_floor_accept(const CcManifest *m){
    if(checkpoint_blocked)return CC_MANIFEST_FLOOR_UNAVAILABLE;
    CcManifestFloorResult r=cc_manifest_floor_check(&verified_floor,m);
    if(r==CC_MANIFEST_FLOOR_ADVANCE){verified_floor.sequence=m->sequence;memcpy(verified_floor.hash,m->fingerprint,32);return CC_MANIFEST_FLOOR_OK;}
    return r;
}
#include "update_manifest_catalog.inc"
"""+cut('typedef struct {Metadata body','static char legacy_name')+cut('static bool select_catalog(','static size_t update_header_cb(')+r"""
typedef int CURLcode;
enum {CURLE_OK,CURLE_FAILED_INIT,CURLE_HTTP_RETURNED_ERROR};
enum {CURLOPT_HTTPHEADER,CURLOPT_WRITEFUNCTION,CURLOPT_WRITEDATA,CURLOPT_HEADERFUNCTION,CURLOPT_HEADERDATA,CURLINFO_RESPONSE_CODE};
typedef size_t (*Callback)(char *,size_t,size_t,void *);
struct curl_slist {char data[256];struct curl_slist *next;};
typedef struct {unsigned origin;struct curl_slist *headers;Callback body,header;void *bodydata,*headerdata;} CURL;
typedef struct {long code;CURLcode rc;const char *body,*etag,*retry,*rate,*reset;bool cancel;} FakeResponse;
static FakeResponse responses[CC_FEED_COUNT];
static CURL handle;
static unsigned calls[CC_FEED_COUNT];
static char sent_condition[CC_FEED_COUNT][256];
static struct curl_slist *curl_slist_append(struct curl_slist *list,const char *data){
    struct curl_slist *n=calloc(1,sizeof(*n));assert(n);
    snprintf(n->data,sizeof(n->data),"%s",data);
    if(!list)return n;
    struct curl_slist *end=list;while(end->next)end=end->next;end->next=n;return list;
}
static void curl_slist_free_all(struct curl_slist *list){while(list){struct curl_slist *n=list->next;free(list);list=n;}}
static CURL *update_connection(const char *url,bool redirects){
    assert(!redirects);
    unsigned id=!strcmp(url,CC_MANIFEST_URL)?CC_FEED_PRIMARY:CC_FEED_MIRROR;
    assert(id==CC_FEED_PRIMARY||!strcmp(url,CC_MANIFEST_MIRROR_URL));
    handle=(CURL){.origin=id};calls[id]++;return &handle;
}
#include <stdarg.h>
static CURLcode curl_easy_setopt(CURL *c,int option,...){
    va_list args;va_start(args,option);
    if(option==CURLOPT_HTTPHEADER)c->headers=va_arg(args,struct curl_slist *);
    else if(option==CURLOPT_WRITEFUNCTION)c->body=va_arg(args,Callback);
    else if(option==CURLOPT_WRITEDATA)c->bodydata=va_arg(args,void *);
    else if(option==CURLOPT_HEADERFUNCTION)c->header=va_arg(args,Callback);
    else if(option==CURLOPT_HEADERDATA)c->headerdata=va_arg(args,void *);
    else assert(false);
    va_end(args);return CURLE_OK;
}
static void emit(CURL *c,const char *line){
    if(line)assert(c->header((char*)line,1,strlen(line),c->headerdata)==strlen(line));
}
static CURLcode curl_easy_perform(CURL *c){
    unsigned i=c->origin;FakeResponse *r=&responses[i];sent_condition[i][0]=0;
    for(struct curl_slist *l=c->headers;l;l=l->next)
        if(!strncmp(l->data,"If-None-Match: ",15))snprintf(sent_condition[i],sizeof(sent_condition[i]),"%s",l->data);
    char line[40];snprintf(line,sizeof(line),"HTTP/2 %ld\r\n",r->code);emit(c,line);
    emit(c,r->etag);emit(c,r->retry);emit(c,r->rate);emit(c,r->reset);
    if(r->cancel)canceled=true;
    if(r->rc==CURLE_OK&&r->body&&c->body((char*)r->body,1,strlen(r->body),c->bodydata)!=strlen(r->body))
        return CURLE_HTTP_RETURNED_ERROR;
    return r->rc;
}
static CURLcode curl_easy_getinfo(CURL *c,int option,long *out){assert(option==CURLINFO_RESPONSE_CODE);*out=responses[c->origin].code;return CURLE_OK;}
static void curl_easy_cleanup(CURL *c){(void)c;}
static time_t curl_getdate(const char *v,const time_t *unused){(void)unused;return !strcmp(v,"fixture-date")?time(NULL)+600:-1;}
"""+cut('static size_t metadata_cb(', 'static bool apply_verify(')+cut('static size_t update_header_cb(','/* Every origin is untrusted')+cut('/* Every origin is untrusted','/* The SD devoptab')+r"""
#define P (update_feeds[CC_FEED_PRIMARY])
#define M (update_feeds[CC_FEED_MIRROR])
static FakeResponse ok(const char *body,const char *etag){return (FakeResponse){200,CURLE_OK,body,etag};}
static FakeResponse not_modified(void){return (FakeResponse){304,CURLE_OK};}
static FakeResponse offline(void){return (FakeResponse){0,CURLE_FAILED_INIT};}
static void run(uint64_t at,FakeResponse primary,FakeResponse mirror){
    now_ms=at;responses[0]=primary;responses[1]=mirror;
    worker_view=(UpdateView){0};worker_offer=(UpdateOffer){0};worker_catalog.count=0;worker_retry_ms=0;canceled=false;
    check_release();
}
static void restart_transport(void){clear_metadata_cache();memset(calls,0,sizeof(calls));}
static void available(const char *version,uint32_t seq){
    if(worker_view.phase!=UPDATE_AVAILABLE||strcmp(worker_view.version,version)||worker_catalog.count<=1||verified_floor.sequence!=seq)fprintf(stderr,"At %llu expected %s seq %u; phase %d version %s count %u floor %u error %d calls %u/%u\n",(unsigned long long)now_ms,version,seq,worker_view.phase,worker_view.version,worker_catalog.count,verified_floor.sequence,failure_id,calls[0],calls[1]);
    assert(worker_view.phase==UPDATE_AVAILABLE&&!strcmp(worker_view.version,version)&&worker_catalog.count>1&&verified_floor.sequence==seq);
}
int main(void){
    snprintf(retention_anchor,sizeof(retention_anchor),"fixture");
    worker_maintenance=false;
    run(1000,ok(BODY_A,"ETag: W/\"a\"\r\n"),offline());
    available("9.8.7",1);assert(calls[0]==1&&!calls[1]&&P.body.data&&!M.body.data&&!sent_condition[0][0]);
    assert(!strcmp(P.etag,"W/\"a\"")&&!maintenance_count&&!retention_count);
    char *cache=P.body.data;
    CcUpdateHttp headers={0};
    const char good[]="ETAG: W/\"good\"\r\n";cc_update_header(&headers,good,strlen(good));
    assert(!strcmp(headers.etag,"W/\"good\""));
    const char evil[]="ETag: \"bad\r\nInjected: yes\"\r\n";cc_update_header(&headers,evil,strlen(evil));assert(!headers.etag[0]);
    run(31000,not_modified(),offline());available("9.8.7",1);assert(!calls[1]&&P.body.data==cache&&!strcmp(sent_condition[0],"If-None-Match: W/\"a\""));
    FakeResponse limited={429,CURLE_HTTP_RETURNED_ERROR,NULL,NULL,"Retry-After: 140\r\n"};
    run(61000,limited,ok(BODY_B,"ETag: \"mirror-b\"\r\n"));
    available("9.8.7-fix2",2);assert(calls[0]==3&&calls[1]==1&&P.body.data==cache&&M.body.data&&!sent_condition[1][0]&&P.schedule.until_ms>=201000);
    run(91000,offline(),not_modified());available("9.8.7-fix2",2);
    assert(calls[0]==3&&calls[1]==2&&!strcmp(sent_condition[1],"If-None-Match: \"mirror-b\""));
    /* Primary's old validated ETag now refers to a stale signed sequence. */
    run(211000,not_modified(),not_modified());available("9.8.7-fix2",2);
    assert(calls[0]==4&&calls[1]==3&&!P.body.data&&!P.etag[0]&&M.body.data);
    worker_maintenance=true;
    run(271000,ok(BODY_B,"ETag: \"primary-b\"\r\n"),offline());available("9.8.7-fix2",2);
    assert(calls[0]==5&&calls[1]==3&&maintenance_count==2&&retention_count==1&&!sent_condition[0][0]);
    worker_maintenance=false;
    /* Valid primary says current. Mirror is published but behind: prefer
       primary, retain exactly its accepted floor and do not claim update. */
    run(541000,ok(BODY_CURRENT,"ETag: \"primary-current\"\r\n"),ok(BODY_B,"ETag: \"stale\"\r\n"));
    assert(worker_view.phase==UPDATE_CURRENT&&verified_floor.sequence==3&&calls[1]==4&&P.body.data&&!M.body.data);
    run(571000,not_modified(),offline());assert(worker_view.phase==UPDATE_CURRENT&&calls[1]==4);
    run(841000,not_modified(),ok(BODY_C,"ETag: \"mirror-c\"\r\n"));available("9.8.8",4);
    assert(calls[1]==5&&M.body.data&&!strcmp(M.etag,"\"mirror-c\""));
    run(871000,not_modified(),not_modified());available("9.8.8",4);assert(!P.body.data&&!P.etag[0]&&M.body.data);
    /* Both network origins fail: retain verified caches, but never treat
       cache alone as a new response or display 'current'. */
    char *last_m=M.body.data;
    run(901000,offline(),offline());assert(worker_view.phase==UPDATE_ERROR&&verified_floor.sequence==4&&M.body.data==last_m&&worker_retry_ms>0);
    unsigned old_primary=calls[0],old_mirror=calls[1];
    run(902000,offline(),offline());assert(worker_view.phase==UPDATE_ERROR&&calls[0]==old_primary&&calls[1]==old_mirror);
    run(1000000,ok(BODY_EQUIVOCATION,"ETag: \"evil\"\r\n"),not_modified());available("9.8.8",4);
    assert(!P.body.data&&!P.etag[0]&&M.body.data==last_m);
    run(1200000,ok(BODY_TAMPERED,"ETag: \"bad\"\r\n"),ok("[{}]","ETag: \"unsigned\"\r\n"));
    assert(worker_view.phase==UPDATE_ERROR&&failure_id==CC_TX_MANIFEST_INVALID&&verified_floor.sequence==4&&!P.body.data&&!M.body.data);
    restart_transport();
    run(1220000,not_modified(),not_modified());assert(worker_view.phase==UPDATE_ERROR&&!sent_condition[0][0]&&!sent_condition[1][0]);
    restart_transport();
    /* An unwriteable shared floor is local failure, not a reason to lower
       trust by accepting the mirror. */
    checkpoint_blocked=true;
    run(1300000,ok(BODY_C,NULL),ok(BODY_C,NULL));assert(worker_view.phase==UPDATE_ERROR&&failure_id==CC_TX_MANIFEST_CHECKPOINT&&!calls[1]);
    checkpoint_blocked=false;restart_transport();
    char *huge=malloc(CC_MANIFEST_MAX_ENVELOPE+2);assert(huge);memset(huge,'x',CC_MANIFEST_MAX_ENVELOPE+1);huge[CC_MANIFEST_MAX_ENVELOPE+1]=0;
    run(1400000,ok(huge,NULL),ok(BODY_C,"ETag: \"good\"\r\n"));available("9.8.8",4);free(huge);
    restart_transport();
    FakeResponse stop=ok(BODY_PAIR,NULL);stop.cancel=true;
    run(1500000,stop,ok(BODY_PAIR,NULL));assert(canceled&&verified_floor.sequence==4&&!calls[1]&&!P.body.data);
    restart_transport();
    /* Recovery must request fresh exact verified metadata, and a missing
       pair can use only an acceptable newer/equal signed mirror. */
    recovery_job=true;worker_maintenance=true;
    run(1600000,ok(BODY_PAIR_MISSING,"ETag: \"current\"\r\n"),ok(BODY_PAIR,"ETag: \"pair\"\r\n"));
    assert(recovery_ready&&worker_view.phase==UPDATE_READY&&!strcmp(worker_offer.version,"0.9.7")&&verified_floor.sequence==6&&calls[1]==1);
    assert(!sent_condition[0][0]&&!sent_condition[1][0]&&maintenance_count==2);
    recovery_job=false;recovery_ready=false;restart_transport();
    /* Retry-After for one host never suppresses an otherwise eligible host;
       when both are rate limited the shared timer waits for the earlier one. */
    FakeResponse date={403,CURLE_HTTP_RETURNED_ERROR,NULL,NULL,"Retry-After: fixture-date\r\n"};
    run(1700000,limited,date);assert(worker_view.phase==UPDATE_ERROR&&worker_retry_ms>=140000&&worker_retry_ms<150000&&M.schedule.until_ms>=2299000);
    restart_transport();
    /* Healthy manual FTP install with no journal discovers an anchor once;
       periodic requests never scan archives. */
    retention_anchor[0]=0;retention_discover=true;worker_maintenance=false;
    run(1800000,ok(BODY_PAIR,"ETag: \"p\"\r\n"),ok(BODY_PAIR,"ETag: \"m\"\r\n"));
    assert(worker_view.phase==UPDATE_CURRENT&&retention_count==1&&!discovery_count);
    worker_maintenance=true;retention_discover=false;
    run(1830000,not_modified(),offline());assert(retention_count==1&&!discovery_count);
    retention_discover=true;
    run(1860000,not_modified(),offline());assert(retention_count==2&&discovery_count==1);
    CcFeedSchedule schedule={0};cc_feed_finished(&schedule,UINT64_MAX-10,false,UINT64_MAX);
    assert(schedule.until_ms==UINT64_MAX&&cc_feed_wait(&schedule,UINT64_MAX-10)==10);
    clear_metadata_cache();
    puts("Dual signed HTTPS origin: primary preference, conditional per-host cache, independent backoff, bounded current confirmation, exact recovery, signature/replay/equivocation, cancellation, and both-fail checks passed.");
}
"""
with tempfile.TemporaryDirectory() as td:
    p=Path(td);(p/'check.c').write_text(code,'utf8');exe='check.exe' if os.name=='nt' else 'check'
    cmd=['cl','/nologo','/std:c11','/utf-8','/I'+str(root),'/I'+str(root/'tests'),'check.c',str(root/'third_party/cJSON.c'),'/link','bcrypt.lib','crypt32.lib'] if shutil.which('cl') else ['cc','-std=c11','-I',str(root),'-I',str(root/'tests'),'check.c',str(root/'third_party/cJSON.c'),'-lm','-lcrypto','-o',exe]
    subprocess.run(cmd,cwd=p,check=True);subprocess.run([str(p/exe)],cwd=p,check=True)
