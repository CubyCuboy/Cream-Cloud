"""Use production metadata request/cache path with a fake HTTPS transport.
No GitHub, console, SD or network is contacted."""
from pathlib import Path
import os,shutil,subprocess,tempfile
from manifest_fixture import new_test_key,sign,encode,payload,c_string,c_key
key,der,key_id=new_test_key()
A=encode(sign(key,key_id,encode(payload(1,("9.8.7",)))))
B=encode(sign(key,key_id,encode(payload(2,("9.8.7-fix2",)))))
C=encode(sign(key,key_id,encode(payload(2,("9.8.7",)))))
D=sign(key,key_id,encode(payload(3,("9.8.7-fix2",))))
D["signature"]=("A" if D["signature"][0]!="A" else "B")+D["signature"][1:]
fixture_defs=c_key(der,key_id)+"\n".join(f"#define BODY_{n} {c_string(v)}" for n,v in (("A",A),("B",B),("C",C),("D",encode(D))))+"\n"
root=Path(__file__).resolve().parents[1]
s=(root/'update.c').read_text('utf8')
def cut(a,b): i=s.index(a);return s[i:s.index(b,i+1)]
assert 'worker_retry_ms=0;worker_maintenance=!auto_job;' in s
assert 'worker_retry_ms=0;worker_maintenance=!auto_job||' not in s
assert 'if(!installing&&!recovery_job&&!auto_job&&foreground_seen&&!boot_target[0]&&!boot_backup[0]&&' in s
assert 'mount_path[0]&&(running_app[0]||loader_destination())&&apply_file(running_app))retention_discover=true;' in s
production=cut('static size_t metadata_cb(', 'static bool apply_verify(')+cut('static size_t update_header_cb(', '/* The SD devoptab')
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
#include "localization.h"
#include "manifest_test_crypto.h"
#include "update_manifest.h"
#include "update_manifest_checkpoint.h"
enum { UPDATE_MAX_METADATA=CC_MANIFEST_MAX_ENVELOPE };
"""+fixture_defs+r"""
typedef struct {char *data;size_t length,capacity;bool overflow;} Metadata;
typedef struct {char version[32];} UpdateOffer;
typedef struct {unsigned count;} UpdateCatalog;
typedef enum {OFFER_BAD,OFFER_CURRENT,OFFER_AVAILABLE} OfferResult;
static Metadata metadata_cache;
static char metadata_etag[CC_UPDATE_ETAG_CAP];
static UpdateCatalog worker_catalog;
static UpdateView worker_view;
static UpdateOffer recovery_current,worker_offer;
static char worker_installed_notes[16384],recovery_candidate[768],running_app[352],staged_app[448];
static bool recovery_job,recovery_ready,worker_maintenance,retention_discover,canceled;
static char retention_anchor[128];
static uint64_t worker_retry_ms;
static unsigned maintenance_count,retention_count,discovery_count,parsed_count;
#define atomic_load(p) (*(p))
static void clear_metadata_cache(void){free(metadata_cache.data);metadata_cache=(Metadata){0};metadata_etag[0]=0;}
const char *cc_text(CcTextId id){(void)id;return "synthetic response";}
static void fail(const char *status){worker_view.phase=UPDATE_ERROR;snprintf(worker_view.status,sizeof(worker_view.status),"%s",status);}
static void migrate_recovery(const UpdateCatalog *c){(void)c;++maintenance_count;}
static void retain_recovery(const UpdateCatalog *c,const char *a,const char *b,const char *v){assert(c&&c->count&&(!a||a[0])&&!b&&v[0]);++retention_count;if(!a)++discovery_count;}
static bool apply_verify(const char *a,void *b){(void)a;(void)b;return false;}
static CcManifestFloor verified_floor;
static CcManifestFloorResult manifest_floor_accept(const CcManifest *m){
    CcManifestFloorResult r=cc_manifest_floor_check(&verified_floor,m);
    if(r==CC_MANIFEST_FLOOR_ADVANCE){verified_floor.sequence=m->sequence;memcpy(verified_floor.hash,m->fingerprint,32);return CC_MANIFEST_FLOOR_OK;}
    return r;
}
static bool manifest_wiiu_catalog(const cJSON *doc){return cJSON_IsArray(doc);}
static const char *json_text(const cJSON *o,const char *k){const cJSON *v=cJSON_GetObjectItemCaseSensitive(o,k);return cJSON_IsString(v)?v->valuestring:"";}
static bool unique_stable_tag(const cJSON *o,const char *t){(void)o;(void)t;return false;}
static bool release_asset(const cJSON *r,UpdateOffer *o){(void)r;(void)o;return false;}
static void bounded_notes(char *out,size_t n,const char *in){snprintf(out,n,"%s",in);}
static bool read_installed_notes(const cJSON *d,char *t,size_t n){(void)d;(void)t;(void)n;return true;}
static OfferResult read_offer(const cJSON *doc,UpdateOffer *o,char *notes,size_t n){
    ++parsed_count;
    if(!cJSON_IsArray(doc))return OFFER_BAD;
    const char *tag=json_text(cJSON_GetArrayItem(doc,0),"tag_name");
    if(strncmp(tag,"wiiu-v",6))return OFFER_BAD;
    const char *version=tag+6;
    if(strcmp(version,"9.8.7")&&strcmp(version,"9.8.7-fix2"))return OFFER_BAD;
    snprintf(o->version,sizeof(o->version),"%s",version);
    snprintf(notes,n,"validated fixture");
    return OFFER_AVAILABLE;
}
static bool read_catalog(const cJSON *d,UpdateCatalog *c){(void)d;c->count=1;return true;}
static unsigned catalog_find(const UpdateCatalog *c,const char *v){return c->count&&*v?0:1;}
static bool select_catalog(UpdateView *v,UpdateOffer *o,const UpdateCatalog *c,unsigned index){
    if(!c->count||index)return false;
    snprintf(v->version,sizeof(v->version),"%s",o->version);v->phase=UPDATE_AVAILABLE;return true;
}

typedef int CURLcode;
enum {CURLE_OK,CURLE_FAILED_INIT,CURLE_HTTP_RETURNED_ERROR};
enum {CURLOPT_HTTPHEADER,CURLOPT_WRITEFUNCTION,CURLOPT_WRITEDATA,CURLOPT_HEADERFUNCTION,CURLOPT_HEADERDATA,CURLINFO_RESPONSE_CODE};
typedef size_t (*Callback)(char *,size_t,size_t,void *);
struct curl_slist {char data[256];struct curl_slist *next;};
typedef struct {struct curl_slist *headers;Callback body,header;void *bodydata,*headerdata;} CURL;
static CURL handle;
static long response;
static CURLcode result;
static const char *body_text,*etag_header,*retry_header,*rate_header,*reset_header;
static char sent_condition[256];
static struct curl_slist *curl_slist_append(struct curl_slist *list,const char *data){
    struct curl_slist *n=calloc(1,sizeof(*n));assert(n);
    snprintf(n->data,sizeof(n->data),"%s",data);
    if(!list)return n;
    struct curl_slist *end=list;while(end->next)end=end->next;end->next=n;return list;
}
static void curl_slist_free_all(struct curl_slist *list){while(list){struct curl_slist *n=list->next;free(list);list=n;}}
static CURL *update_connection(const char *url,bool redirects){assert(!strcmp(url,CC_MANIFEST_URL)&&!redirects);handle=(CURL){0};return &handle;}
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
    sent_condition[0]=0;
    for(struct curl_slist *l=c->headers;l;l=l->next)
        if(!strncmp(l->data,"If-None-Match: ",15))snprintf(sent_condition,sizeof(sent_condition),"%s",l->data);
    char line[40];snprintf(line,sizeof(line),"HTTP/2 %ld\r\n",response);emit(c,line);
    emit(c,etag_header);emit(c,retry_header);emit(c,rate_header);emit(c,reset_header);
    if(result==CURLE_OK&&body_text)assert(c->body((char*)body_text,1,strlen(body_text),c->bodydata)==strlen(body_text));
    return result;
}
static CURLcode curl_easy_getinfo(CURL *c,int option,long *out){(void)c;assert(option==CURLINFO_RESPONSE_CODE);*out=response;return CURLE_OK;}
static void curl_easy_cleanup(CURL *c){(void)c;}
static time_t curl_getdate(const char *v,const time_t *unused){(void)unused;return !strcmp(v,"fixture-date")?time(NULL)+600:-1;}
"""+production+r"""
static void run(long code,CURLcode rc,const char *body,const char *etag){
    response=code;result=rc;body_text=body;etag_header=etag;
    worker_view=(UpdateView){0};worker_offer=(UpdateOffer){0};worker_catalog.count=0;worker_retry_ms=0;
    check_release();
}
int main(void){
    /* First automatic probe: discovery must not hash/scan old archives. */
    snprintf(retention_anchor,sizeof(retention_anchor),"fixture");
    worker_maintenance=false;
    run(200,CURLE_OK,BODY_A,"ETag: W/\"abc\"\r\n");
    assert(worker_view.phase==UPDATE_AVAILABLE&&!strcmp(worker_view.version,"9.8.7")&&metadata_cache.data&&!sent_condition[0]);
    assert(!strcmp(metadata_etag,"W/\"abc\"")&&maintenance_count==0&&retention_count==0&&parsed_count==1);
    char *cache=metadata_cache.data;
    worker_maintenance=false;
    CcUpdateHttp headers={0};
    const char good[]="ETAG: W/\"good\"\r\n";cc_update_header(&headers,good,strlen(good));
    assert(!strcmp(headers.etag,"W/\"good\""));
    const char evil[]="ETag: \"bad\r\nInjected: yes\"\r\n";cc_update_header(&headers,evil,strlen(evil));
    assert(!headers.etag[0]);
    run(304,CURLE_OK,NULL,NULL);
    assert(!strcmp(sent_condition,"If-None-Match: W/\"abc\"")&&metadata_cache.data==cache&&
        worker_view.phase==UPDATE_AVAILABLE&&!strcmp(worker_view.version,"9.8.7")&&parsed_count==2&&maintenance_count==0&&retention_count==0);
    /* Explicit foreground check still migrates pre/post metadata and prunes with an anchor. */
    worker_maintenance=true;
    run(200,CURLE_OK,BODY_B,"etag: \"new\"\r\n");
    assert(worker_view.phase==UPDATE_AVAILABLE&&!strcmp(worker_view.version,"9.8.7-fix2")&&!strcmp(metadata_etag,"\"new\"")&&maintenance_count==2&&retention_count==1);
    worker_maintenance=false;
    unsigned before=parsed_count;
    run(200,CURLE_OK,BODY_A,"ETag: \"stale\"\r\n");
    assert(worker_view.phase==UPDATE_ERROR&&parsed_count==before&&!metadata_cache.data&&verified_floor.sequence==2);
    run(200,CURLE_OK,BODY_C,"ETag: \"equivocation\"\r\n");
    assert(worker_view.phase==UPDATE_ERROR&&parsed_count==before&&!metadata_cache.data&&verified_floor.sequence==2);
    run(200,CURLE_OK,BODY_D,"ETag: \"bad-signature\"\r\n");
    assert(worker_view.phase==UPDATE_ERROR&&parsed_count==before&&!metadata_cache.data&&verified_floor.sequence==2);
    run(200,CURLE_OK,"[{}]","ETag: \"broken\"\r\n");
    assert(worker_view.phase==UPDATE_ERROR&&!metadata_cache.data&&!metadata_etag[0]);
    run(304,CURLE_OK,NULL,NULL);
    assert(worker_view.phase==UPDATE_ERROR&&!sent_condition[0]);
    retry_header="Retry-After: 140\r\n";
    run(429,CURLE_HTTP_RETURNED_ERROR,NULL,NULL);
    assert(worker_view.phase==UPDATE_ERROR&&worker_retry_ms>=140000);
    retry_header="Retry-After: fixture-date\r\n";
    run(403,CURLE_HTTP_RETURNED_ERROR,NULL,NULL);
    assert(worker_retry_ms>=599000);
    retry_header=NULL;rate_header="X-RateLimit-Remaining: 0\r\n";char reset[80];
    snprintf(reset,sizeof(reset),"X-RateLimit-Reset: %lld\r\n",(long long)time(NULL)+360);reset_header=reset;
    run(200,CURLE_OK,BODY_B,"ETag: \"rate\"\r\n");
    assert(worker_view.phase==UPDATE_AVAILABLE&&worker_retry_ms>=359000);
    /* Manual, healthy FTP install with no journal gets a discovery pass;
       neither periodic discovery nor a missing healthy gate triggers it. */
    rate_header=NULL;reset_header=NULL;retention_anchor[0]=0;retention_discover=true;worker_maintenance=false;
    run(304,CURLE_OK,NULL,NULL);assert(retention_count==1&&discovery_count==0);
    worker_maintenance=true;retention_discover=false;
    run(304,CURLE_OK,NULL,NULL);assert(retention_count==1&&discovery_count==0);
    retention_discover=true;
    run(304,CURLE_OK,NULL,NULL);assert(retention_count==2&&discovery_count==1);
    clear_metadata_cache();
    puts("Production HTTP cache: validated 200, conditional 304, changed Fix, invalid response, unconditional retry, sanitized ETag, Retry-After and rate reset passed.");
}
"""
with tempfile.TemporaryDirectory() as td:
    p=Path(td);(p/'check.c').write_text(code,'utf8');exe='check.exe' if os.name=='nt' else 'check'
    cmd=['cl','/nologo','/std:c11','/utf-8','/I'+str(root),'/I'+str(root/'tests'),'check.c',str(root/'third_party/cJSON.c'),'/link','bcrypt.lib','crypt32.lib'] if shutil.which('cl') else ['cc','-std=c11','-I',str(root),'-I',str(root/'tests'),'check.c',str(root/'third_party/cJSON.c'),'-lm','-lcrypto','-o',exe]
    subprocess.run(cmd,cwd=p,check=True);subprocess.run([str(p/exe)],cwd=p,check=True)
