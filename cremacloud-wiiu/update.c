#include "update.h"
#include "update_http_policy.h"
#include "update_feed_policy.h"
#include "update_manifest.h"
#include "update_manifest_key.h"
#include "display_bytes.h"
#include "update_transaction.h"
#include "update_ready_record.h"
#include "cream_paths.h"
#include <coreinit/dynload.h>
#include "localization.h"
#include "file_browser.h"
#include "third_party/cJSON.h"
#include <curl/curl.h>
#include <mbedtls/sha256.h>
#include <coreinit/time.h>
#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include <time.h>
#include <dirent.h>

extern unsigned char drive_ca_begin[],drive_ca_end[];
#define UPDATE_REPO "CubyCuboy/Cream-Cloud"
#define UPDATE_ASSETS "https://github.com/" UPDATE_REPO "/releases/download/"
enum { UPDATE_MAX_METADATA=CC_MANIFEST_MAX_ENVELOPE, UPDATE_MAX_ASSET=192*1024*1024, UPDATE_MIN_ASSET=64 };
typedef struct {
    char version[32],url[256],name[96];
    uint64_t bytes;
    unsigned char sha[32];
} UpdateOffer;
typedef struct { unsigned part[4]; } Version;
typedef enum { OFFER_BAD,OFFER_CURRENT,OFFER_AVAILABLE } OfferResult;
/* The signed Wii U channel contains at most 30 releases. The extra slot represents
 * this installed version even when its release is outside that window. Notes
 * and asset identity are kept together, so browsing cannot reuse another SHA. */
enum { UPDATE_CATALOG_MAX=CC_MANIFEST_MAX_RELEASES+1 };
typedef struct {
    Version parsed;
    UpdateOffer asset;
    char notes[sizeof(((UpdateView*)0)->notes)];
} CatalogRelease;
typedef struct {
    unsigned count;
    unsigned order[UPDATE_CATALOG_MAX];
    CatalogRelease item[UPDATE_CATALOG_MAX];
} UpdateCatalog;
typedef struct { char *data; size_t length,capacity; bool overflow; } Metadata;
typedef struct { FILE *file; uint64_t bytes,limit; bool failed; } Download;

static UpdateView view,worker_view;
static UpdateOffer offer,worker_offer,recovery_current;
static UpdateCatalog release_catalog,worker_catalog;
static uint32_t release_catalog_sequence;
static Metadata signed_catalog;
static bool background_download,ready_screen,ready_prompt,ready_probe_pending,ready_probe_job,apply_authorized;
static char ready_paths[2][448];
static bool recovery_job,recovery_authorized;
static atomic_bool recovery_ready;
static char recovery_candidate[768];
static char migration_sibling[448],migration_target[352],retention_anchor[128];
static char mount_path[256];
static char running_app[352],staged_app[448],result_path[448];
static CcUpdatePolicy policy;
static CcUpdateSession boot_session;
static bool auto_job,boot_marked,legacy_result,foreground_seen;
static bool worker_maintenance,retention_discover;
static uint64_t worker_retry_ms;
static int64_t policy_last_flush;
typedef struct {Metadata body;char etag[CC_UPDATE_ETAG_CAP];CcFeedSchedule schedule;CcTextId last_error;} UpdateFeed;
static UpdateFeed update_feeds[CC_FEED_COUNT];
static uint64_t mirror_confirm_at;
static void clear_feed_cache(UpdateFeed *feed){
    free(feed->body.data);feed->body=(Metadata){0};feed->etag[0]=0;
}
static void clear_metadata_cache(void){
    for(unsigned i=0;i<CC_FEED_COUNT;i++)clear_feed_cache(&update_feeds[i]);
    memset(update_feeds,0,sizeof(update_feeds));mirror_confirm_at=0;
}
static char legacy_name[72];
static int policy_slot=-1;
static char policy_paths[2][448],boot_target[352],boot_backup[448],trial_path[448],boot_marker_path[448];
static OSDynLoad_Module loader_module;
static int (*unmount_bundle)(void);
static int (*launch_homebrew)(const char *);
static char restart_relative[352];
#ifdef CREAM_BUNDLED_UPDATE_NOTES
#include "installed_update_notes.h"
#else
static const char cc_bundled_notes[]={0};
#endif
static char installed_notes[16384],worker_installed_notes[16384];
static bool loader_destination(void)
{
    char raw[352]={0},relative[352];
    int (*get_version)(uint32_t *)=NULL;
    int (*get_path)(char *,uint32_t)=NULL;
    uint32_t version=0;
    if(OSDynLoad_Acquire("homebrew_rpx_loader",&loader_module)!=OS_DYNLOAD_OK)return false;
    if(OSDynLoad_FindExport(loader_module,OS_DYNLOAD_EXPORT_FUNC,"RL_GetVersion",(void **)&get_version)!=OS_DYNLOAD_OK ||
       OSDynLoad_FindExport(loader_module,OS_DYNLOAD_EXPORT_FUNC,"RL_GetPathOfRunningExecutable",(void **)&get_path)!=OS_DYNLOAD_OK ||
       OSDynLoad_FindExport(loader_module,OS_DYNLOAD_EXPORT_FUNC,"RL_UnmountCurrentRunningBundle",(void **)&unmount_bundle)!=OS_DYNLOAD_OK ||
       !get_version||!get_path||!unmount_bundle||get_version(&version)!=0||version<2||
       get_path(raw,sizeof(raw))!=0||!memchr(raw,0,sizeof(raw))||
       !cc_update_app_path(raw,relative,sizeof(relative))) {
        OSDynLoad_Release(loader_module);loader_module=NULL;unmount_bundle=NULL;
        return false;
    }
    int n=snprintf(running_app,sizeof(running_app),"%s/%s",mount_path,relative);
    if(n<=0||n>=(int)sizeof(running_app)) {
        running_app[0]=0;OSDynLoad_Release(loader_module);loader_module=NULL;unmount_bundle=NULL;
        return false;
    }
    /* Optional documented Aroma/librpxloader capability. Unlike the install
       transaction it is not required, and no unsupported relaunch is attempted. */
    if(OSDynLoad_FindExport(loader_module,OS_DYNLOAD_EXPORT_FUNC,"RL_LaunchHomebrew",(void **)&launch_homebrew)!=OS_DYNLOAD_OK)
        launch_homebrew=NULL;
    snprintf(restart_relative,sizeof(restart_relative),"%s",relative);
    return true;
}
bool update_restart_supported(void){return !recovery_ready && launch_homebrew && restart_relative[0];}
bool update_restart_after_apply(int result){
    /* The new file must already be verified and the original safely backed up.
       Never launch a downloaded/staging path or rely on an undocumented restart. */
    char validated[352];
    return result==CC_UPDATE_APPLY_OK && update_restart_supported() &&
        cc_update_app_path(restart_relative,validated,sizeof(validated)) &&
        !strcmp(validated,restart_relative) && launch_homebrew(validated)==0;
}
static bool active,install_job;
static pthread_t thread;
static atomic_bool canceled,finished,committing;
static atomic_uint worker_phase,worker_progress,worker_received;
static uint64_t download_start_ms;

static bool parse_version(const char *text,Version *v)
{
    if(!text || !*text || strlen(text)>=sizeof(((UpdateOffer*)0)->version))return false;
    for(unsigned i=0;i<3;++i) {
        if(*text<'0' || *text>'9' || (*text=='0' && text[1]>='0' && text[1]<='9'))return false;
        unsigned part=0,digits=0;
        while(*text>='0' && *text<='9') {
            if(++digits>8)return false;
            part=part*10u+(unsigned)(*text++-'0');
        }
        v->part[i]=part;
        if(i<2 && *text++!='.')return false;
    }
    /* A stable same-release hotfix is an explicitly numbered revision. Other
       suffixes, prereleases, ambiguous numbers and trailing text stay invalid. */
    v->part[3]=0;
    if(!*text)return true;
    if(strncmp(text,"-fix",4))return false;
    text+=4;
    if(*text<'1'||*text>'9')return false;
    unsigned revision=0,digits=0;
    while(*text>='0'&&*text<='9'){
        if(++digits>3)return false;
        revision=revision*10u+(unsigned)(*text++-'0');
    }
    if(*text||!revision)return false;
#ifdef CREAM_INTERNAL_BUILD
    /* Stable public revisions occupy even ranks; an internal snapshot
       of its exact public base occupies the intervening odd rank. */
    v->part[3]=revision*2u;
#else
    v->part[3]=revision;
#endif
    return true;
}

static bool parse_installed_version(Version *v)
{
#ifdef CREAM_INTERNAL_BUILD
    if(!parse_version(CREAM_UPDATE_PUBLIC_BASE,v))return false;
    v->part[3]++;
    return true;
#else
    return parse_version(CREAM_UPDATE_VERSION,v);
#endif
}

static int compare_version(Version a,Version b)
{
    for(unsigned i=0;i<4;++i)
        if(a.part[i]!=b.part[i])return a.part[i]<b.part[i]?-1:1;
    return 0;
}

static const char *json_text(const cJSON *object,const char *key)
{
    const cJSON *value=cJSON_GetObjectItemCaseSensitive(object,key);
    return cJSON_IsString(value) && value->valuestring?value->valuestring:"";
}

static int hex_digit(unsigned char c)
{
    if(c>='0' && c<='9')return c-'0';
    if(c>='a' && c<='f')return c-'a'+10;
    if(c>='A' && c<='F')return c-'A'+10;
    return -1;
}

static bool parse_digest(const char *text,unsigned char hash[32])
{
    if(strlen(text)!=71 || strncmp(text,"sha256:",7))return false;
    for(unsigned i=0;i<32;++i) {
        const int a=hex_digit((unsigned char)text[7+2*i]),b=hex_digit((unsigned char)text[8+2*i]);
        if(a<0 || b<0)return false;
        hash[i]=(unsigned char)(a*16+b);
    }
    return true;
}

/* Per-platform release headings ("## Wii U", "### Android", "PC:").
 * If a release has platform sections, omit the shared lead and other sections.
 * Without headings, wiiu-v* is already a dedicated console release. */
static int note_platform(const char *s,size_t n)
{
    while(n && (*s==' '||*s=='\t'||*s=='#'||*s=='*')){s++;n--;}
    while(n && (s[n-1]==' '||s[n-1]=='\r'||s[n-1]==':'||s[n-1]=='*'||s[n-1]=='#'))--n;
    if(!n || n>48)return 0;
    char key[49];for(size_t i=0;i<n;++i)key[i]=s[i]>='A'&&s[i]<='Z'?s[i]+32:s[i];key[n]=0;
    if(!strcmp(key,"wii u")||!strcmp(key,"wiiu")||!strcmp(key,"nintendo wii u"))return 1;
    if(!strcmp(key,"android")||!strcmp(key,"windows")||!strcmp(key,"pc")||!strcmp(key,"desktop")||
       !strcmp(key,"android y pc")||!strcmp(key,"pc y android")||!strcmp(key,"android / pc")||
       !strcmp(key,"android & windows")||!strcmp(key,"android and pc"))return 2;
    return 0;
}
static void bounded_notes(char *out,size_t capacity,const char *source)
{
    if(!out||!capacity)return;
    out[0]=0;if(!source||!*source)return;
    bool sections=false;
    for(const char *p=source;*p;){size_t n=strcspn(p,"\n");if(note_platform(p,n)){sections=true;break;}
        p+=n;if(*p)++p;}
    size_t used=0;bool keep=!sections;
    for(const char *p=source;*p&&used<capacity-1;){
        size_t n=strcspn(p,"\n");int platform=note_platform(p,n);
        if(platform)keep=platform==1;
        else if(keep){
            if(used)out[used++]='\n';
            size_t room=capacity-1-used,take=n>room?room:n;
            if(take<n)while(take && ((unsigned char)p[take]&0xc0)==0x80)--take;
            for(size_t j=0;j<take;++j)out[used++]=(unsigned char)p[j]<' '?' ':p[j];
            if(take<n)break;
        }
        p+=n;if(*p)++p;
    }
    while(used && (out[used-1]=='\n'||out[used-1]==' '))--used;
    out[used]=0;
}

static bool unique_stable_tag(const cJSON *list,const char *tag);

/* Notes for the installed version have their own identity. They may be
   refreshed from the signed release feed, but an offer can never replace the installed notes. */
static bool read_installed_notes(const cJSON *list,char *out,size_t capacity)
{
    if(!cJSON_IsArray(list)||!unique_stable_tag(list,"wiiu-v" CREAM_UPDATE_VERSION))return false;
    const cJSON *release;
    cJSON_ArrayForEach(release,list){
        if(!cJSON_IsFalse(cJSON_GetObjectItemCaseSensitive(release,"draft")) ||
           !cJSON_IsFalse(cJSON_GetObjectItemCaseSensitive(release,"prerelease")) ||
           strcmp(json_text(release,"tag_name"),"wiiu-v" CREAM_UPDATE_VERSION))continue;
        bounded_notes(out,capacity,json_text(release,"body"));
        return *out!=0;
    }
    return false;
}
/* One canonical stable tag, regardless of GitHub's chronological order. A
 * duplicate identity is ambiguous and is not allowed to select an asset. */
static bool stable_version(const cJSON *release,Version *version)
{
    const char *tag=json_text(release,"tag_name");
    return cJSON_IsFalse(cJSON_GetObjectItemCaseSensitive(release,"draft")) &&
        cJSON_IsFalse(cJSON_GetObjectItemCaseSensitive(release,"prerelease")) &&
        !strncmp(tag,"wiiu-v",6) && parse_version(tag+6,version);
}
static bool unique_stable_tag(const cJSON *list,const char *tag)
{
    unsigned matches=0;
    const cJSON *release;
    cJSON_ArrayForEach(release,list){
        Version version;
        if(stable_version(release,&version)&&!strcmp(json_text(release,"tag_name"),tag)&&++matches>1)return false;
    }
    return matches==1;
}
static bool release_asset(const cJSON *release,UpdateOffer *out)
{
    const char *tag=json_text(release,"tag_name");
    Version version;
    if(!stable_version(release,&version))return false;
    *out=(UpdateOffer){0};
    snprintf(out->version,sizeof(out->version),"%s",tag+6);
    snprintf(out->name,sizeof(out->name),"Cream-Cloud-WiiU-%s.wuhb",out->version);
    int url_size=snprintf(out->url,sizeof(out->url),UPDATE_ASSETS "%s/%s",tag,out->name);
    if(url_size<0 || (size_t)url_size>=sizeof(out->url))return false;
    const cJSON *assets=cJSON_GetObjectItemCaseSensitive(release,"assets"),*asset;
    if(!cJSON_IsArray(assets))return false;
    bool found=false;
    cJSON_ArrayForEach(asset,assets) {
        if(strcmp(json_text(asset,"name"),out->name))continue;
        if(found || strcmp(json_text(asset,"browser_download_url"),out->url) ||
           !parse_digest(json_text(asset,"digest"),out->sha))return false;
        const cJSON *size=cJSON_GetObjectItemCaseSensitive(asset,"size");
        if(!cJSON_IsNumber(size) || !(size->valuedouble>=UPDATE_MIN_ASSET && size->valuedouble<=UPDATE_MAX_ASSET))return false;
        out->bytes=(uint64_t)size->valuedouble;
        if((double)out->bytes!=size->valuedouble)return false;
        found=true;
    }
    return found;
}
static OfferResult read_offer(const cJSON *list,UpdateOffer *out,char *notes,size_t notes_capacity)
{
    Version current,best;
    if(!cJSON_IsArray(list) || !parse_installed_version(&current))return OFFER_BAD;
    best=current;
    const cJSON *release,*selected=NULL;
    cJSON_ArrayForEach(release,list) {
        Version version;
        if(!stable_version(release,&version)||compare_version(version,best)<=0)continue;
        selected=release;best=version;
    }
    if(!selected)return OFFER_CURRENT;
    /* Preserve fail-closed automatic checking of the newest stable tag.
       The catalogue below never silently falls back to a lower offer. */
    if(!unique_stable_tag(list,json_text(selected,"tag_name"))||!release_asset(selected,out))return OFFER_BAD;
    bounded_notes(notes,notes_capacity,json_text(selected,"body"));
    return OFFER_AVAILABLE;
}
static void catalog_insert(UpdateCatalog *catalog,Version parsed,const UpdateOffer *asset,const char *notes)
{
    if(catalog->count>=UPDATE_CATALOG_MAX)return;
    unsigned n=catalog->count++,position=n;
    CatalogRelease *entry=&catalog->item[n];
    entry->parsed=parsed;entry->asset=*asset;
    bounded_notes(entry->notes,sizeof(entry->notes),notes);
    while(position&&compare_version(catalog->item[catalog->order[position-1]].parsed,parsed)<0){
        catalog->order[position]=catalog->order[position-1];--position;
    }
    catalog->order[position]=n;
}
static const CatalogRelease *catalog_at(const UpdateCatalog *catalog,unsigned index)
{
    return index<catalog->count?&catalog->item[catalog->order[index]]:NULL;
}
static unsigned catalog_find(const UpdateCatalog *catalog,const char *version)
{
    for(unsigned i=0;i<catalog->count;++i)
        if(!strcmp(catalog_at(catalog,i)->asset.version,version))return i;
    return catalog->count;
}
static bool read_catalog(const cJSON *list,UpdateCatalog *catalog)
{
    catalog->count=0;
    Version installed;
    if(!cJSON_IsArray(list)||!parse_installed_version(&installed))return false;
    UpdateOffer current={0};
    snprintf(current.version,sizeof(current.version),"%s",CREAM_UPDATE_VERSION);
    /* Installed package is always a navigable entry, never a download. */
    catalog_insert(catalog,installed,&current,"");
    const cJSON *release;
    cJSON_ArrayForEach(release,list){
        Version version;
        if(!stable_version(release,&version)||compare_version(version,installed)==0||
           !unique_stable_tag(list,json_text(release,"tag_name")))continue;
        UpdateOffer candidate;
        if(!release_asset(release,&candidate))continue;
        catalog_insert(catalog,version,&candidate,json_text(release,"body"));
    }
    return true;
}

static void fail(const char *status)
{
    worker_view.failed_phase=(UpdatePhase)atomic_load(&worker_phase);
    worker_view.phase=UPDATE_ERROR;
    snprintf(worker_view.status,sizeof(worker_view.status),"%s",status);
}

static int progress_cb(void *unused,curl_off_t total,curl_off_t loaded,curl_off_t a,curl_off_t b)
{
    (void)unused;(void)total;(void)loaded;(void)a;(void)b;
    return atomic_load(&canceled)?1:0;
}

static CURL *update_connection(const char *url,bool redirects)
{
    CURL *curl=curl_easy_init();
    if(!curl)return NULL;
    struct curl_blob trust={drive_ca_begin,(size_t)((uintptr_t)drive_ca_end-(uintptr_t)drive_ca_begin),CURL_BLOB_NOCOPY};
#define REQUIRED(opt,val) if(curl_easy_setopt(curl,(opt),(val))!=CURLE_OK)goto fail_curl
    REQUIRED(CURLOPT_URL,url);
    REQUIRED(CURLOPT_CAINFO_BLOB,&trust);
    REQUIRED(CURLOPT_SSL_VERIFYHOST,2L);
    REQUIRED(CURLOPT_SSL_VERIFYPEER,1L);
#if LIBCURL_VERSION_NUM >= 0x075500
    REQUIRED(CURLOPT_PROTOCOLS_STR,"https");
    REQUIRED(CURLOPT_REDIR_PROTOCOLS_STR,"https");
#else
    REQUIRED(CURLOPT_PROTOCOLS,(long)CURLPROTO_HTTPS);
    REQUIRED(CURLOPT_REDIR_PROTOCOLS,(long)CURLPROTO_HTTPS);
#endif
    REQUIRED(CURLOPT_FOLLOWLOCATION,redirects?1L:0L);
    REQUIRED(CURLOPT_MAXREDIRS,3L);
    REQUIRED(CURLOPT_USERAGENT,"CreamCloud-WiiU/" CREAM_UPDATE_VERSION);
    REQUIRED(CURLOPT_CONNECTTIMEOUT,12L);
    REQUIRED(CURLOPT_TIMEOUT,redirects?900L:35L);
    REQUIRED(CURLOPT_LOW_SPEED_LIMIT,64L);
    REQUIRED(CURLOPT_LOW_SPEED_TIME,25L);
    REQUIRED(CURLOPT_NOSIGNAL,1L);
    REQUIRED(CURLOPT_FAILONERROR,1L);
    REQUIRED(CURLOPT_NOPROGRESS,0L);
    REQUIRED(CURLOPT_XFERINFOFUNCTION,progress_cb);
    return curl;
fail_curl:
    curl_easy_cleanup(curl);
    return NULL;
#undef REQUIRED
}

static size_t metadata_cb(char *bytes,size_t size,size_t count,void *userdata)
{
    Metadata *m=userdata;
    if(size && count>SIZE_MAX/size){m->overflow=true;return 0;}
    const size_t n=size*count;
    if(n>UPDATE_MAX_METADATA-m->length){m->overflow=true;return 0;}
    const size_t need=m->length+n+1;
    if(need>m->capacity) {
        size_t new_size=m->capacity?m->capacity*2:4096;
        if(new_size<need)new_size=need;
        if(new_size>UPDATE_MAX_METADATA+1)new_size=UPDATE_MAX_METADATA+1;
        char *next=realloc(m->data,new_size);
        if(!next){m->overflow=true;return 0;}
        m->data=next;m->capacity=new_size;
    }
    if(n)memcpy(m->data+m->length,bytes,n);
    m->length+=n;
    m->data[m->length]=0;
    return n;
}

static bool apply_verify(const char *,void *);
static bool apply_file(const char *);
static bool apply_absent(const char *);
static void migrate_recovery(const UpdateCatalog *);
static void retain_recovery(const UpdateCatalog *,const char *,const char *,const char *);
static void resolve_boot_backup(void);
static int probe_path(const char *,struct stat *);
static bool flush_file(FILE *);
#include "update_manifest_store.inc"
#include "update_manifest_catalog.inc"
/* Publish one coherent entry to the UI and its exact candidate to the job.
   Only this routine changes browsed metadata; a worker gets its own copy
   once installation is explicitly confirmed. */
static bool select_catalog(UpdateView *target,UpdateOffer *asset,const UpdateCatalog *catalog,unsigned index)
{
    const CatalogRelease *chosen=catalog_at(catalog,index);
    Version current;
    if(!chosen||!parse_installed_version(&current))return false;
    const int relation=compare_version(chosen->parsed,current);
    if(relation&&!chosen->asset.bytes)return false;
    memset(target,0,sizeof(*target));
    *asset=chosen->asset;
    target->release_count=catalog->count;target->release_index=index;
    target->downgrade=relation<0;
    snprintf(target->version,sizeof(target->version),"%s",asset->version);
    if(!relation){
        target->phase=UPDATE_CURRENT;
        snprintf(target->status,sizeof(target->status),"%s",cc_text(CC_TX_UP_CHOSEN_INSTALLED));
        return true;
    }
    target->phase=UPDATE_AVAILABLE;
    target->expected_bytes=(unsigned)asset->bytes;
    snprintf(target->filename,sizeof(target->filename),"%s",asset->name);
    snprintf(target->notes,sizeof(target->notes),"%s",chosen->notes);
    char size[32];cream_display_bytes(size,sizeof(size),asset->bytes);
    snprintf(target->status,sizeof(target->status),cc_text(relation<0?CC_TX_UP_OLDER_AVAILABLE:CC_TX_VERSION_S_AVAILABLE_U_MIB_1065),asset->version,size);
    return true;
}
static size_t update_header_cb(char *bytes,size_t size,size_t count,void *userdata){
    if(size&&count>SIZE_MAX/size)return 0;
    const size_t n=size*count;
    CcUpdateHttp *h=userdata;
    cc_update_header(h,bytes,n);
    /* GitHub normally uses numeric Retry-After; the HTTP-date variant is
       also permitted. Parse only this bounded, exact header with libcurl. */
    const char *colon=memchr(bytes,':',n);
    if(colon&&cc_update_header_name(bytes,(size_t)(colon-bytes),"retry-after")){
        const char *v=colon+1;size_t len=n-(size_t)(v-bytes);
        while(len&&(*v==' '||*v=='\t')){++v;--len;}
        while(len&&(v[len-1]=='\r'||v[len-1]=='\n'||v[len-1]==' '||v[len-1]=='\t'))--len;
        uint64_t seconds;
        if(!cc_update_uint(v,len,&seconds)&&len&&len<80){
            char date[80];memcpy(date,v,len);date[len]=0;
            time_t epoch=curl_getdate(date,NULL);
            if(epoch>0)h->retry_epoch=(uint64_t)epoch;
        }
    }
    return n;
}

/* Every origin is untrusted until it passes the SAME pinned signature,
 * signed catalog schema and shared durable replay floor. No REST/unsigned
 * fallback, redirects, credentials or cross-origin ETag reuse. */
typedef struct {CcManifest manifest;OfferResult result;CcTextId error;bool ok,checkpoint;} FeedReply;
static FeedReply fetch_feed(unsigned source)
{
    UpdateFeed *feed=&update_feeds[source];
    FeedReply reply={.error=feed->last_error?feed->last_error:CC_TX_MANIFEST_HTTPS};
    uint64_t now=OSTicksToMilliseconds(OSGetSystemTime());
    if(atomic_load(&canceled)||!cc_feed_due(&feed->schedule,now))return reply;
    const char *url=source==CC_FEED_PRIMARY?CC_MANIFEST_URL:CC_MANIFEST_MIRROR_URL;
    Metadata input={0};
    CURL *curl=update_connection(url,false);
    if(!curl){reply.error=feed->last_error=CC_TX_COULD_NOT_CONFIGURE_A_SECURE_CONNECTIO_0664;cc_feed_finished(&feed->schedule,now,false,0);return reply;}
    struct curl_slist *headers=curl_slist_append(NULL,"Accept: application/json");
    const bool conditional=!recovery_job&&feed->body.data&&feed->body.length&&
        cc_update_etag_valid(feed->etag,strlen(feed->etag));
    if(headers&&conditional){
        char match[CC_UPDATE_ETAG_CAP+20];snprintf(match,sizeof(match),"If-None-Match: %s",feed->etag);
        struct curl_slist *next=curl_slist_append(headers,match);
        if(!next){curl_slist_free_all(headers);headers=NULL;}else headers=next;
    }
    CcUpdateHttp http={0};CURLcode rc=CURLE_FAILED_INIT;long response=0;
    if(headers && curl_easy_setopt(curl,CURLOPT_HTTPHEADER,headers)==CURLE_OK &&
       curl_easy_setopt(curl,CURLOPT_WRITEFUNCTION,metadata_cb)==CURLE_OK &&
       curl_easy_setopt(curl,CURLOPT_WRITEDATA,&input)==CURLE_OK &&
       curl_easy_setopt(curl,CURLOPT_HEADERFUNCTION,update_header_cb)==CURLE_OK &&
       curl_easy_setopt(curl,CURLOPT_HEADERDATA,&http)==CURLE_OK) {
        rc=curl_easy_perform(curl);
        curl_easy_getinfo(curl,CURLINFO_RESPONSE_CODE,&response);
    }
    curl_easy_cleanup(curl);curl_slist_free_all(headers);
    now=OSTicksToMilliseconds(OSGetSystemTime());
    uint64_t retry=cc_update_http_delay(&http,response,(int64_t)time(NULL));
    if(atomic_load(&canceled)){free(input.data);if(retry)cc_feed_finished(&feed->schedule,now,true,retry);return reply;}
    /* A 304 is evidence only for this origin's exact validated envelope.
       Recheck the pinned signature AND the shared floor (another origin may
       have advanced it). Recovery uses a fresh 200, never an offline cache. */
    bool reused=rc==CURLE_OK&&response==304&&conditional;
    if(reused){free(input.data);input=feed->body;}
    if(rc!=CURLE_OK || (response!=200&&!reused) || !input.length || memchr(input.data,0,input.length)){
        if(!reused)free(input.data);
        if(reused||response==304||response==200)clear_feed_cache(feed);
        reply.error=input.overflow?CC_TX_MANIFEST_LIMIT:
            (response==403||response==429)?CC_TX_MANIFEST_RATE_LIMIT:CC_TX_MANIFEST_HTTPS;
        feed->last_error=reply.error;cc_feed_finished(&feed->schedule,now,false,retry);return reply;
    }
    const CcManifestKey pinned={cc_update_key_spki,sizeof(cc_update_key_spki),cc_update_key_id};
    if(!cc_manifest_open(input.data,input.length,&pinned,&reply.manifest)||!manifest_wiiu_catalog(reply.manifest.wiiu)){
        reply.error=CC_TX_MANIFEST_INVALID;goto rejected;
    }
    /* A malformed/unselectable catalog must not advance durable sequence.
       Reading its candidate here is still private until the floor is accepted. */
    UpdateOffer candidate;char ignored[1];
    reply.result=read_offer(reply.manifest.wiiu,&candidate,ignored,sizeof(ignored));
    if(reply.result==OFFER_BAD){reply.error=CC_TX_WII_U_RELEASE_LACKS_A_PACKAGE_WITH_PUB_0554;goto rejected;}
    if(atomic_load(&canceled)){
        cc_manifest_close(&reply.manifest);if(!reused)free(input.data);
        if(retry)cc_feed_finished(&feed->schedule,now,true,retry);return reply;
    }
    CcManifestFloorResult accepted=manifest_floor_accept(&reply.manifest);
    if(accepted!=CC_MANIFEST_FLOOR_OK){
        reply.checkpoint=accepted==CC_MANIFEST_FLOOR_UNAVAILABLE;
        reply.error=reply.checkpoint?CC_TX_MANIFEST_CHECKPOINT:CC_TX_MANIFEST_STALE;goto rejected;
    }
    reply.ok=true;
    if(!reused){
        clear_feed_cache(feed);
        feed->body=input;snprintf(feed->etag,sizeof(feed->etag),"%s",http.etag);
    }
    feed->last_error=retry?CC_TX_MANIFEST_RATE_LIMIT:0;
    cc_feed_finished(&feed->schedule,now,true,retry);return reply;
rejected:
    cc_manifest_close(&reply.manifest);if(!reused)free(input.data);
    clear_feed_cache(feed);feed->last_error=reply.error;cc_feed_finished(&feed->schedule,now,false,retry);return reply;
}

/* Recovery remains exact local-byte verification against public descriptors;
 * merely selecting a mirror cannot grant authority to apply a backup. */
static bool feed_recovery_pair(const CcManifest *manifest)
{
    recovery_current=(UpdateOffer){0};
    bool current_ok=false,previous_ok=false;const cJSON *release;
    cJSON_ArrayForEach(release,manifest->wiiu){
        const char *tag=json_text(release,"tag_name");UpdateOffer candidate;
        if(!unique_stable_tag(manifest->wiiu,tag)||!release_asset(release,&candidate))continue;
        if(!strcmp(candidate.version,CREAM_UPDATE_VERSION)){
            if(apply_verify(running_app,&candidate)){recovery_current=candidate;current_ok=true;}
        }else if(!previous_ok&&apply_verify(recovery_candidate,&candidate)){
            worker_offer=candidate;previous_ok=true;
            bounded_notes(worker_view.notes,sizeof(worker_view.notes),json_text(release,"body"));
        }
        if(atomic_load(&canceled)||(current_ok&&previous_ok))break;
    }
    return current_ok&&previous_ok&&!atomic_load(&canceled);
}

static void check_release(void)
{
    /* Discovery remains latency-sensitive; archive maintenance is foreground
       only, and performed once for the finally chosen signed catalog. */
    if(!recovery_job&&worker_maintenance)migrate_recovery(NULL);
    if(atomic_load(&canceled))return;
    FeedReply primary=fetch_feed(CC_FEED_PRIMARY),mirror={0};
    bool pair=recovery_job&&primary.ok&&feed_recovery_pair(&primary.manifest);
    uint64_t now=OSTicksToMilliseconds(OSGetSystemTime());
    bool confirm=primary.ok&&!recovery_job&&primary.result==OFFER_CURRENT&&now>=mirror_confirm_at;
    bool need_mirror=!primary.ok||(recovery_job&&!pair)||confirm;
    if(need_mirror&&!primary.checkpoint&&!atomic_load(&canceled)&&cc_feed_due(&update_feeds[CC_FEED_MIRROR].schedule,now)){
        mirror=fetch_feed(CC_FEED_MIRROR);
        mirror_confirm_at=cc_update_deadline(OSTicksToMilliseconds(OSGetSystemTime()),CC_FEED_CONFIRM_MS);
        if(recovery_job&&mirror.ok&&(!primary.ok||mirror.manifest.sequence>primary.manifest.sequence))
            pair=feed_recovery_pair(&mirror.manifest);
    }
    /* Prefer Firebase when both signed payloads match or its healthy response
       is newer. A mirror may replace it only with a newer accepted sequence;
       stale/equivocating or unreachable mirrors never erase a healthy primary. */
    FeedReply *chosen=mirror.ok&&(!primary.ok||mirror.manifest.sequence>primary.manifest.sequence)?&mirror:&primary;
    if(atomic_load(&canceled))goto done;
    if(!chosen->ok){
        now=OSTicksToMilliseconds(OSGetSystemTime());
        uint64_t a=cc_feed_wait(&update_feeds[CC_FEED_PRIMARY].schedule,now),b=cc_feed_wait(&update_feeds[CC_FEED_MIRROR].schedule,now);
        worker_retry_ms=a<b?a:b; /* both unavailable: do not delay beyond the first eligible origin */
        /* Report verification/checkpoint rejection ahead of a secondary
           transport failure; neither response can masquerade as current. */
        CcTextId error=primary.error;
        if(mirror.checkpoint||primary.checkpoint)error=CC_TX_MANIFEST_CHECKPOINT;
        else if(primary.error!=CC_TX_MANIFEST_STALE&&primary.error!=CC_TX_MANIFEST_INVALID&&mirror.error)error=mirror.error;
        fail(cc_text(error));goto done;
    }
    const cJSON *doc=chosen->manifest.wiiu;
    if(recovery_job){
        if(!pair){fail(cc_text(CC_TX_RECOVERY_NO_VERIFIED_PAIR));goto done;}
        recovery_ready=true;
        snprintf(staged_app,sizeof(staged_app),"%s",recovery_candidate);
        worker_view.phase=UPDATE_READY;worker_view.progress=100;
        snprintf(worker_view.version,sizeof(worker_view.version),"%s",worker_offer.version);
        snprintf(worker_view.status,sizeof(worker_view.status),cc_text(CC_TX_RECOVERY_VERIFIED_READY),worker_offer.version,CREAM_UPDATE_VERSION);
        goto done;
    }
    recovery_current=(UpdateOffer){0};
    const cJSON *release;
    cJSON_ArrayForEach(release,doc){
        UpdateOffer candidate;
        if(unique_stable_tag(doc,json_text(release,"tag_name"))&&release_asset(release,&candidate)&&!strcmp(candidate.version,CREAM_UPDATE_VERSION)){
            recovery_current=candidate;break;
        }
    }
    (void)read_installed_notes(doc,worker_installed_notes,sizeof(worker_installed_notes));
    OfferResult result=read_offer(doc,&worker_offer,worker_view.notes,sizeof(worker_view.notes));
    const bool catalog_ok=result!=OFFER_BAD&&read_catalog(doc,&worker_catalog);
    const unsigned selected=catalog_find(&worker_catalog,result==OFFER_CURRENT?CREAM_UPDATE_VERSION:worker_offer.version);
    if(!catalog_ok||!select_catalog(&worker_view,&worker_offer,&worker_catalog,selected)){
        worker_catalog.count=0;fail(cc_text(CC_TX_WII_U_RELEASE_LACKS_A_PACKAGE_WITH_PUB_0554));goto done;
    }
    if(!atomic_load(&canceled)){
        const Metadata *verified=&update_feeds[chosen==&mirror?CC_FEED_MIRROR:CC_FEED_PRIMARY].body;
        char *copy=verified->length?malloc(verified->length):NULL;
        if(copy){memcpy(copy,verified->data,verified->length);free(signed_catalog.data);signed_catalog=(Metadata){.data=copy,.length=verified->length,.capacity=verified->length};}
        else{free(signed_catalog.data);signed_catalog=(Metadata){0};}
    }
    if(!atomic_load(&canceled)&&worker_maintenance){
        migrate_recovery(&worker_catalog);
        if(retention_anchor[0]||retention_discover)retain_recovery(&worker_catalog,retention_anchor[0]?retention_anchor:NULL,NULL,CREAM_UPDATE_VERSION);
    }
    if(result==OFFER_CURRENT)snprintf(worker_view.status,sizeof(worker_view.status),"%s",cc_text(CC_TX_NO_NEWER_STABLE_VERSION_0642));
done:
    cc_manifest_close(&primary.manifest);cc_manifest_close(&mirror.manifest);
}

/* The SD devoptab exports stat and has no FAT symlinks; lstat is not
 * exported by the Wii U build. */
static int probe_path(const char *path,struct stat *st)
{
#ifdef __WIIU__
    return stat(path,st);
#else
    return lstat(path,st);
#endif
}

static bool update_paths(char folder[352],char final[448],const UpdateOffer *update)
{
    if(!*mount_path||!*running_app||!unmount_bundle)return false;
    struct stat st;
    if(probe_path(running_app,&st)!=0||!S_ISREG(st.st_mode))return false;
    snprintf(folder,352,"%s",running_app);
    char *slash=strrchr(folder,'/');
    if(!slash)return false;
    *slash=0;
    int n=snprintf(final,448,"%s/.CreamCloud-update-%s.ready",folder,update->version);
    return n>0 && n<448;
}

static int exclusive_file(const char *path)
{
    int flags=O_WRONLY|O_CREAT|O_EXCL;
#ifdef O_NOFOLLOW
    flags|=O_NOFOLLOW;
#endif
    return open(path,flags,0600);
}

static size_t download_cb(char *bytes,size_t size,size_t count,void *userdata)
{
    Download *d=userdata;
    if(atomic_load(&canceled) || (size && count>SIZE_MAX/size))return 0;
    const size_t n=size*count;
    if(n>d->limit-d->bytes){d->failed=true;return 0;}
    if(fwrite(bytes,1,n,d->file)!=n){d->failed=true;return 0;}
    d->bytes+=n;
    atomic_store(&worker_received,(unsigned)d->bytes);
    atomic_store(&worker_progress,(unsigned)(d->bytes*100/d->limit));
    return n;
}

static bool flush_file(FILE *file)
{
    if(fflush(file)!=0)return false;
    return fsync(fileno(file))==0 || errno==ENOSYS || errno==ENOTSUP;
}

static bool valid_asset_url(const char *url)
{
    return url && (!strncmp(url,UPDATE_ASSETS,strlen(UPDATE_ASSETS)) ||
        !strncmp(url,"https://release-assets.githubusercontent.com/",sizeof("https://release-assets.githubusercontent.com/")-1) ||
        !strncmp(url,"https://objects.githubusercontent.com/",sizeof("https://objects.githubusercontent.com/")-1));
}

static bool download_asset(const UpdateOffer *update,FILE *file)
{
    CURL *curl=update_connection(update->url,true);
    if(!curl){fail(cc_text(CC_TX_COULD_NOT_CONFIGURE_HTTPS_DOWNLOAD_0665));return false;}
    Download transfer={.file=file,.limit=update->bytes};
    CURLcode rc=CURLE_FAILED_INIT;
    long response=0;
    char *url=NULL;
    if(curl_easy_setopt(curl,CURLOPT_WRITEFUNCTION,download_cb)==CURLE_OK &&
       curl_easy_setopt(curl,CURLOPT_WRITEDATA,&transfer)==CURLE_OK &&
       curl_easy_setopt(curl,CURLOPT_MAXFILESIZE_LARGE,(curl_off_t)update->bytes)==CURLE_OK) {
        rc=curl_easy_perform(curl);
        curl_easy_getinfo(curl,CURLINFO_RESPONSE_CODE,&response);
        curl_easy_getinfo(curl,CURLINFO_EFFECTIVE_URL,&url);
    }
    const bool ok=rc==CURLE_OK && response==200 && valid_asset_url(url) && transfer.bytes==update->bytes;
    curl_easy_cleanup(curl);
    if(!ok)fail(transfer.failed?cc_text(CC_TX_COULD_NOT_WRITE_THE_DOWNLOAD_TO_SD_OR_0670):
               cc_text(CC_TX_INCOMPLETE_OR_INVALID_DOWNLOAD_0352));
    return ok;
}

static bool verify_asset(FILE *source,FILE *destination,const UpdateOffer *update)
{
    unsigned char bytes[16*1024],hash[32];
    rewind(source);
    mbedtls_sha256_context ctx;
    mbedtls_sha256_init(&ctx);
    bool ok=mbedtls_sha256_starts_ret(&ctx,0)==0;
    uint64_t total=0;
    while(ok && !atomic_load(&canceled)) {
        size_t n=fread(bytes,1,sizeof(bytes),source);
        if(!n)break;
        if(n>update->bytes-total || (!total && (n<4 || memcmp(bytes,"WUHB",4)))){ok=false;break;}
        total+=n;
        ok=mbedtls_sha256_update_ret(&ctx,bytes,n)==0 && (!destination || fwrite(bytes,1,n,destination)==n);
    }
    ok=ok && !atomic_load(&canceled) && total==update->bytes && !ferror(source) &&
        mbedtls_sha256_finish_ret(&ctx,hash)==0 && !memcmp(hash,update->sha,sizeof(hash));
    mbedtls_sha256_free(&ctx);
    return ok;
}

#include "update_recovery_archive.inc"
#include "update_retention.inc"

/* The newest complete receipt wins structurally. Its file path is derived
   from the loader, and its envelope must pass the pinned signature and
   durable floor, followed by the actual WUHB SHA-256. */
static bool ready_read_slot(unsigned slot,CcReadyRecord *record){
    struct stat st;
    if(!ready_paths[slot][0]||probe_path(ready_paths[slot],&st)!=0||!S_ISREG(st.st_mode)||
       st.st_size<=0||(uint64_t)st.st_size>CC_MANIFEST_MAX_ENVELOPE+512u)return false;
    FILE *f=fopen(ready_paths[slot],"rb");if(!f)return false;
    bool ok=cc_ready_read(f,record);if(fclose(f)!=0)ok=false;if(!ok)cc_ready_free(record);return ok;
}
static int ready_latest(CcReadyRecord *record){
    CcReadyRecord prior={0};int selected=-1;
    for(unsigned i=0;i<2;i++){
        CcReadyRecord candidate={0};
        if(!ready_read_slot(i,&candidate))continue;
        if(selected<0||candidate.generation>prior.generation){cc_ready_free(&prior);prior=candidate;selected=(int)i;}
        else cc_ready_free(&candidate);
    }
    *record=prior;return selected;
}
static bool ready_save_verified(void){
    if(!signed_catalog.data||!signed_catalog.length||!mount_path[0]||!running_app[0]||
       worker_view.downgrade||!cc_policy_notice_version(worker_offer.version))return false;
    CcReadyRecord prior={0};int slot=ready_latest(&prior);uint32_t generation=prior.generation;cc_ready_free(&prior);
    if(generation==UINT32_MAX)return false;
    unsigned dest=slot==0?1:0;
    if(!ready_paths[dest][0])return false;
    struct stat st;
    if(probe_path(ready_paths[dest],&st)==0){if(!S_ISREG(st.st_mode))return false;}
    else if(errno!=ENOENT)return false;
    CcReadyRecord r={.generation=generation+1,.envelope=signed_catalog.data,.length=signed_catalog.length};
    snprintf(r.base,sizeof(r.base),"%s",CREAM_UPDATE_VERSION);
    snprintf(r.version,sizeof(r.version),"%s",worker_offer.version);
    snprintf(r.target,sizeof(r.target),"%s",running_app+strlen(mount_path)+1);
    FILE *f=fopen(ready_paths[dest],"wb");if(!f)return false;
    bool ok=cc_ready_write(f,&r)&&flush_file(f);if(fclose(f)!=0)ok=false;
    if(ok){CcReadyRecord check={0};ok=ready_read_slot(dest,&check)&&check.generation==r.generation&&
        !strcmp(check.base,r.base)&&!strcmp(check.version,r.version)&&!strcmp(check.target,r.target)&&
        check.length==r.length&&!memcmp(check.envelope,r.envelope,r.length);cc_ready_free(&check);}
    return ok;
}
static void ready_resume(void){
    CcReadyRecord r={0};CcManifest manifest={0};
    if(ready_latest(&r)<0||strcmp(r.base,CREAM_UPDATE_VERSION)||
       strcmp(r.target,running_app+strlen(mount_path)+1)||atomic_load(&canceled))goto done;
    const CcManifestKey pinned={cc_update_key_spki,sizeof(cc_update_key_spki),cc_update_key_id};
    if(!cc_manifest_open(r.envelope,r.length,&pinned,&manifest)||!manifest_wiiu_catalog(manifest.wiiu)||
       cc_manifest_floor_check(&manifest_floor,&manifest)==CC_MANIFEST_FLOOR_STALE||!read_catalog(manifest.wiiu,&worker_catalog))goto done;
    unsigned index=catalog_find(&worker_catalog,r.version);
    if(!select_catalog(&worker_view,&worker_offer,&worker_catalog,index)||worker_view.phase!=UPDATE_AVAILABLE||worker_view.downgrade)goto done;
    char folder[352],final[448];
    if(!update_paths(folder,final,&worker_offer)||!apply_verify(final,&worker_offer)||atomic_load(&canceled)||
       manifest_floor_accept(&manifest)!=CC_MANIFEST_FLOOR_OK)goto done;
    (void)read_installed_notes(manifest.wiiu,worker_installed_notes,sizeof(worker_installed_notes));
    recovery_current=(UpdateOffer){0};const cJSON *item;
    cJSON_ArrayForEach(item,manifest.wiiu){UpdateOffer current;
        if(release_asset(item,&current)&&!strcmp(current.version,CREAM_UPDATE_VERSION)){recovery_current=current;break;}}
    free(signed_catalog.data);signed_catalog=(Metadata){.data=r.envelope,.length=r.length,.capacity=r.length};r.envelope=NULL;
    snprintf(staged_app,sizeof(staged_app),"%s",final);
    worker_view.phase=UPDATE_READY;worker_view.progress=100;worker_view.ready_persisted=true;
    snprintf(worker_view.status,sizeof(worker_view.status),"%s",cc_text(CC_TX_STAGED_UPDATE_READY));
done:
    if(worker_view.phase!=UPDATE_READY){worker_view=(UpdateView){0};worker_offer=(UpdateOffer){0};worker_catalog.count=0;}
    cc_manifest_close(&manifest);cc_ready_free(&r);
}
static void ready_verified(void){
    worker_view.phase=UPDATE_READY;worker_view.progress=100;
    const bool persisted=worker_view.downgrade||ready_save_verified();
    worker_view.ready_persisted=persisted&&!worker_view.downgrade;
    snprintf(worker_view.status,sizeof(worker_view.status),"%s",cc_text(persisted?CC_TX_STAGED_UPDATE_READY:CC_TX_UP_BG_RECEIPT_FAILED));
}

static void install_release(void)
{
    char folder[352],final[448],temporary[448];
    if(!update_paths(folder,final,&worker_offer)) {
        fail(cc_text(CC_TX_UPDATE_TARGET_UNAVAILABLE));
        return;
    }
    struct stat st;
    if(probe_path(final,&st)==0) {
        if(S_ISREG(st.st_mode) && st.st_size>0 && (uint64_t)st.st_size==worker_offer.bytes) {
            atomic_store(&worker_phase,UPDATE_VERIFYING);
            FILE *same=fopen(final,"rb");
            const bool valid=same && verify_asset(same,NULL,&worker_offer);
            if(same)fclose(same);
            if(valid) {
                snprintf(staged_app,sizeof(staged_app),"%s",final);
                ready_verified();
                return;
            }
        }
        fail(cc_text(CC_TX_DESTINATION_EXISTS_AND_DOES_NOT_MATCH_0388));
        return;
    }
    if(errno!=ENOENT){fail(cc_text(CC_TX_COULD_NOT_CHECK_THE_SD_DESTINATION_0663));return;}
    uint64_t free_bytes;
    if(sd_free_space(mount_path,&free_bytes) && free_bytes<worker_offer.bytes*2+65536) {
        fail(cc_text(CC_TX_NOT_ENOUGH_SD_SPACE_FOR_THE_TEMPORARY_0632));
        return;
    }
    int temp_fd=-1;
    const unsigned long long nonce=(unsigned long long)OSGetTime();
    for(unsigned attempt=0;attempt<8;++attempt) {
        int n=snprintf(temporary,sizeof(temporary),"%s/.creamcloud-update-%llx-%u.part",folder,nonce,attempt);
        if(n<0 || (size_t)n>=sizeof(temporary))break;
        temp_fd=exclusive_file(temporary);
        if(temp_fd>=0 || errno!=EEXIST)break;
    }
    if(temp_fd<0){fail(cc_text(CC_TX_COULD_NOT_CREATE_THE_TEMPORARY_FILE_ON_0667));return;}
    FILE *file=fdopen(temp_fd,"wb");
    bool ok=false;
    if(file) {
        ok=download_asset(&worker_offer,file);
        if(ok && !flush_file(file)){fail(cc_text(CC_TX_COULD_NOT_SAVE_THE_DOWNLOAD_ON_SD_0675));ok=false;}
        if(fclose(file)!=0 && ok){fail(cc_text(CC_TX_COULD_NOT_CLOSE_THE_DOWNLOAD_0662));ok=false;}
    } else {
        close(temp_fd);fail(cc_text(CC_TX_COULD_NOT_OPEN_THE_TEMPORARY_FILE_0651));
    }
    if(ok && !atomic_load(&canceled)) {
        atomic_store(&worker_phase,UPDATE_VERIFYING);
        file=fopen(temporary,"rb");
        if(!file || !verify_asset(file,NULL,&worker_offer)) {
            fail(cc_text(CC_TX_SIZE_WUHB_HEADER_OR_SHA_256_DOES_NOT_M_0391));
        } else {
            atomic_store(&committing,true);
            if(!atomic_load(&canceled)) {
                atomic_store(&worker_phase,UPDATE_INSTALLING);
                int target=exclusive_file(final);
                if(target<0)fail(cc_text(CC_TX_NOT_INSTALLED_DESTINATION_EXISTS_OR_CA_0650));
                else {
                    FILE *output=fdopen(target,"wb");
                    bool copied=false;
                    if(output) {
                        copied=verify_asset(file,output,&worker_offer) && flush_file(output);
                        if(fclose(output)!=0)copied=false;
                    } else close(target);
                    if(copied) {
                        /* Check that the saved file can be read and matches the verified input. */
                        output=fopen(final,"rb");
                        copied=output && verify_asset(output,NULL,&worker_offer);
                        if(output)fclose(output);
                    }
                    if(copied) {
                        snprintf(staged_app,sizeof(staged_app),"%s",final);
                        ready_verified();
                    } else {
                        unlink(final); /* Only the file reserved by this attempt. */
                        fail(cc_text(CC_TX_COULD_NOT_SAVE_THE_NEW_VERSION_PREVIOU_0676));
                    }
                }
            }
        }
        if(file)fclose(file);
    }
    unlink(temporary); /* Only the unique file created by this job. */
}

static void *run(void *unused)
{
    (void)unused;
    if(install_job)install_release();else if(ready_probe_job)ready_resume();else check_release();
    if(atomic_load(&canceled) && worker_view.phase!=UPDATE_READY) {
        worker_view.phase=install_job?UPDATE_AVAILABLE:UPDATE_IDLE;
        worker_view.failed_phase=UPDATE_IDLE;worker_view.progress=0;
        snprintf(worker_view.status,sizeof(worker_view.status),cc_text(CC_TX_OPERATION_CANCELED_0726));
    }
    atomic_store(&finished,true);
    return NULL;
}

static bool launch(bool installing)
{
    if(active)return false;
    install_job=installing;
    worker_retry_ms=0;worker_maintenance=!auto_job;
    migration_sibling[0]=migration_target[0]=retention_anchor[0]=0;retention_discover=false;
    if(!installing&&!recovery_job&&boot_marked&&boot_target[0]&&boot_backup[0]){
        char hidden[128];
        if(cc_update_sibling_archive(boot_target,boot_backup,hidden,sizeof(hidden))){
            snprintf(migration_sibling,sizeof(migration_sibling),"%s",boot_backup);
            snprintf(migration_target,sizeof(migration_target),"%s",boot_target);
        }
        if(!auto_job&&(cc_update_archive_path(boot_backup,hidden,sizeof(hidden))||
            cc_update_sibling_archive(boot_target,boot_backup,hidden,sizeof(hidden))))
            snprintf(retention_anchor,sizeof(retention_anchor),"%s",hidden);
    }
    /* A manual FTP/sideload may have no updater boot journal at all. Only a
     * known healthy foreground and the loader-identified real executable may
     * authorize discovering a verified public recovery anchor. An unresolved
     * journal is not a journal-free install; leave that rollback untouched. */
    if(!installing&&!recovery_job&&!auto_job&&foreground_seen&&!boot_target[0]&&!boot_backup[0]&&
       mount_path[0]&&(running_app[0]||loader_destination())&&apply_file(running_app))retention_discover=true;
    atomic_store(&committing,false);atomic_store(&finished,false);atomic_store(&canceled,false);
    atomic_store(&worker_progress,0);atomic_store(&worker_received,0);
    download_start_ms=OSTicksToMilliseconds(OSGetSystemTime());
    atomic_store(&worker_phase,installing?UPDATE_DOWNLOADING:UPDATE_CHECKING);
    snprintf(worker_installed_notes,sizeof(worker_installed_notes),"%s",installed_notes);
    if(installing){worker_view=view;worker_offer=offer;}
    else{
        worker_view=(UpdateView){0};worker_offer=(UpdateOffer){0};worker_catalog.count=0;
        if(!auto_job){view=(UpdateView){0};} /* keep last verified catalog privately until a new result */
    }
    /* An invisible metadata probe must not erase an available package,
       browsed catalogue or its notes on a background network failure. */
    if(!auto_job){
        view.phase=installing?UPDATE_DOWNLOADING:UPDATE_CHECKING;view.failed_phase=UPDATE_IDLE;view.progress=0;view.status[0]=0;
        view.received_bytes=view.elapsed_seconds=0;view.expected_bytes=installing?(unsigned)offer.bytes:0;
    }
    pthread_attr_t attrs;
    if(pthread_attr_init(&attrs)==0) {
        if(pthread_attr_setstacksize(&attrs,256*1024)==0)
            active=pthread_create(&thread,&attrs,run,NULL)==0;
        pthread_attr_destroy(&attrs);
    }
    if(!active) {
        if(auto_job){worker_view.failed_phase=UPDATE_CHECKING;worker_view.phase=UPDATE_ERROR;
            snprintf(worker_view.status,sizeof(worker_view.status),cc_text(CC_TX_COULD_NOT_START_UPDATE_MANAGER_0681));}
        else{view.failed_phase=view.phase;view.phase=UPDATE_ERROR;
            snprintf(view.status,sizeof(view.status),cc_text(CC_TX_COULD_NOT_START_UPDATE_MANAGER_0681));}
    }
    return active;
}

const UpdateView *update_view(void){return &view;}
const char *update_installed_notes(void){return installed_notes[0]?installed_notes:cc_bundled_notes;}
static int64_t update_now(void){
    time_t now=time(NULL);return now>0?(int64_t)now:0;
}
static uint64_t update_ms(void){return OSTicksToMilliseconds(OSGetSystemTime());}
static bool save_policy(const CcUpdatePolicy *next){
    int slot=policy_slot==0?1:0;
    if(!policy_paths[slot][0]||policy.sequence==UINT32_MAX)return false;
    uint32_t seq=policy.sequence+1;FILE *f=fopen(policy_paths[slot],"wb");
    if(!f)return false;
    bool ok=cc_policy_encode(f,next,seq)&&flush_file(f);
    if(fclose(f)!=0)ok=false;
    if(ok){policy=*next;policy.sequence=seq;policy_slot=slot;policy_last_flush=update_now();}
    return ok;
}
const CcUpdatePolicy *update_policy(void){return &policy;}
bool update_notification_popups(void){return policy.popups;}
bool update_set_notification_popups(bool enabled){
    CcUpdatePolicy next=policy;next.popups=enabled;if(!save_policy(&next))return false;
    if(!enabled){cc_policy_clear_offer(&boot_session);boot_session.toast_version[0]=0;}return true;
}
bool update_notice_visible(const CcUpdateNotice *notice){
    Version installed,parsed;return notice&&!(notice->flags&CC_UPDATE_NOTICE_DISMISSED)&&strcmp(policy.skipped,notice->version)&&
        parse_installed_version(&installed)&&parse_version(notice->version,&parsed)&&compare_version(parsed,installed)>0;
}
bool update_notice_flag(const char *version,unsigned flag,bool enabled){
    if(version&&update_ready_available()&&!strcmp(version,view.version))return flag==CC_UPDATE_NOTICE_READ;
    int index=cc_policy_notice_index(&policy,version);if(index<0||!(flag==CC_UPDATE_NOTICE_READ||flag==CC_UPDATE_NOTICE_DISMISSED))return false;
    CcUpdatePolicy next=policy;CcUpdateNotice *n=&next.notices[index];
    if(enabled)n->flags|=flag;else n->flags&=~flag;
    bool ok=n->flags==policy.notices[index].flags||save_policy(&next);
    if(ok&&enabled&&flag==CC_UPDATE_NOTICE_DISMISSED){cc_policy_observe(&boot_session,version);
        if(!strcmp(boot_session.pending_version,version)||!strcmp(boot_session.visible_version,version))cc_policy_clear_offer(&boot_session);}
    return ok;
}
bool update_notice_later(const char *version){
    if(version&&update_ready_available()&&!strcmp(version,view.version))return true;
    int index=cc_policy_notice_index(&policy,version);if(index<0)return false;
    CcUpdatePolicy next=policy;next.notices[index].flags|=CC_UPDATE_NOTICE_READ;
    snprintf(next.snoozed,sizeof(next.snoozed),"%s",version);next.snooze_until=update_now()+3600;
    if(!save_policy(&next))return false;cc_policy_observe(&boot_session,version);
    if(!strcmp(boot_session.pending_version,version)||!strcmp(boot_session.visible_version,version))cc_policy_clear_offer(&boot_session);
    return true;
}
bool update_notice_select(const char *version){
    if(version&&view.version[0]&&!strcmp(version,view.version)&&(update_ready_available()||update_background_active()))return true;
    Version installed,parsed;if(active||recovery_ready||view.phase==UPDATE_READY||!parse_installed_version(&installed)||
        !parse_version(version,&parsed)||compare_version(parsed,installed)<=0)return false;
    const unsigned index=catalog_find(&release_catalog,version);if(index>=release_catalog.count||!select_catalog(&view,&offer,&release_catalog,index))return false;
    cc_policy_observe(&boot_session,version);cc_policy_clear_offer(&boot_session);boot_session.startup_resolved=true;return true;
}
bool update_metadata_active(void){return active&&!install_job&&!recovery_job;}
bool update_select_previous(void){
    Version installed;if(active||recovery_ready||view.phase==UPDATE_READY||!parse_installed_version(&installed))return false;
    for(unsigned i=0;i<release_catalog.count;i++){const CatalogRelease *r=catalog_at(&release_catalog,i);
        if(r&&compare_version(r->parsed,installed)<0){if(!select_catalog(&view,&offer,&release_catalog,i))return false;
            cc_policy_clear_offer(&boot_session);return true;}}
    return false;
}
bool update_set_automatic(bool enabled){
    CcUpdatePolicy next=policy;next.automatic=enabled;
    if(!save_policy(&next))return false;
    if(!enabled){
        cc_policy_clear_offer(&boot_session);boot_session.startup_resolved=true;boot_session.toast_version[0]=0;
        if(active&&auto_job)atomic_store(&canceled,true);
    }else if(!active)boot_session.next_check_ms=boot_session.server_until_ms;
    return true;
}
bool update_promote_background(void){
    if(!active){
        /* A regular wizard already displays this exact available release.
           Returning home should not turn it into another automatic notice. */
        if(view.phase==UPDATE_AVAILABLE&&!view.downgrade&&boot_session.offer_pending){
            cc_policy_observe(&boot_session,view.version);cc_policy_clear_offer(&boot_session);
        }
        return false;
    }
    if(!auto_job||atomic_load(&canceled))return false;
    /* Joining the existing HTTPS worker is an explicit foreground check,
       not a second request or consent to download. */
    auto_job=false;cc_policy_clear_offer(&boot_session);boot_session.startup_resolved=true;
    view=(UpdateView){.phase=UPDATE_CHECKING};
    return true;
}
bool update_check(void){
    /* Manual search ignores skip/snooze, never triggers a second popup. */
    if(active)return update_promote_background();
    cc_policy_clear_offer(&boot_session);boot_session.startup_resolved=true;boot_session.checking=true;auto_job=false;
    if(launch(false))return true;
    cc_policy_finished(&boot_session,update_ms(),CC_UPDATE_CHECK_FAILED,0);
    return false;
}
void update_startup_poll(bool network,bool quiet,uint64_t now){
    if(ready_probe_pending&&!active&&quiet){
        ready_probe_pending=false;
        if((running_app[0]||loader_destination())&&apply_file(running_app)){
            ready_probe_job=true;auto_job=true;
            if(!launch(false)){ready_probe_job=false;auto_job=false;}
            return;
        }
    }
    if(active||view.phase==UPDATE_READY||recovery_ready||boot_session.offer_pending||boot_session.visible_version[0]||
       !cc_policy_start(&boot_session,&policy,network,quiet,now))return;
    auto_job=true;
    if(!launch(false)){
        auto_job=false;
        cc_policy_finished(&boot_session,now,CC_UPDATE_CHECK_FAILED,0);
    }
}
void update_startup_abandon(void){
    /* Only initial Home may present a startup offer. A release discovered
       after navigation is a normal notification, never a delayed modal. */
    boot_session.startup_resolved=true;
    if(boot_session.offer_pending||boot_session.visible_version[0])cc_policy_clear_offer(&boot_session);
}
bool update_take_notice_toast(char version[32]){
    if(!version||!boot_session.toast_version[0])return false;
    bool show=policy.popups&&cc_policy_offer(&policy,boot_session.toast_version,update_now());
    if(show)snprintf(version,32,"%s",boot_session.toast_version);
    boot_session.toast_version[0]=0;return show;
}
void update_background_pause(bool blocked){
    /* A real transfer, scan, restore or playback wins over a metadata
       probe even when it begins after the probe started. */
    if(blocked&&active&&auto_job&&!atomic_load(&finished))atomic_store(&canceled,true);
}
bool update_take_prompt(bool quiet,bool *resumed){
    if(resumed)*resumed=false;
    if(!policy.popups||!quiet||active||view.phase!=UPDATE_AVAILABLE||view.downgrade)return false;
    return cc_policy_take_offer(&boot_session,&policy,view.version,update_now(),resumed);
}
void update_defer_prompt(void){
    if(view.phase==UPDATE_AVAILABLE&&!view.downgrade)cc_policy_defer_offer(&boot_session,view.version);
}
bool update_offer_action(UpdateOfferAction action){
    if(action==UPDATE_OFFER_OPEN){cc_policy_clear_offer(&boot_session);return true;}
    if(action==UPDATE_OFFER_DISABLE)return update_set_automatic(false);
    CcUpdatePolicy next=policy;
    if(action==UPDATE_OFFER_SKIP){snprintf(next.skipped,sizeof(next.skipped),"%s",view.version);
        int n=cc_policy_notice_index(&next,view.version);if(n>=0)next.notices[n].flags|=CC_UPDATE_NOTICE_DISMISSED;}
    else if(action==UPDATE_OFFER_LATER){
        /* Keep the same release quiet until the next launch, without
           hiding a different (newer) release published during this one. */
        snprintf(next.snoozed,sizeof(next.snoozed),"%s",view.version);next.snooze_until=update_now()+3600;
        int n=cc_policy_notice_index(&next,view.version);if(n>=0)next.notices[n].flags|=CC_UPDATE_NOTICE_READ;
    }else return false;
    if(!save_policy(&next))return false;
    cc_policy_clear_offer(&boot_session);return true;
}
bool update_release_step(int direction)
{
    if(active||recovery_ready||(view.phase!=UPDATE_AVAILABLE&&view.phase!=UPDATE_CURRENT&&view.phase!=UPDATE_ERROR)||
       release_catalog.count!=view.release_count||!view.release_count||(direction!=-1&&direction!=1))return false;
    const int next=(int)view.release_index+direction;
    if(next<0||next>=(int)release_catalog.count||!select_catalog(&view,&offer,&release_catalog,(unsigned)next))return false;
    /* Manual browsing is never an automatic offer, particularly a downgrade. */
    cc_policy_clear_offer(&boot_session);
    return true;
}
static bool install_selected(bool older_confirmed,bool background)
{
    if(view.phase!=UPDATE_AVAILABLE||active||recovery_ready||!offer.bytes||view.downgrade!=older_confirmed||
       view.release_count!=release_catalog.count)return false;
    const CatalogRelease *selected=catalog_at(&release_catalog,view.release_index);
    Version current;
    if(!selected||!parse_installed_version(&current)||strcmp(view.version,offer.version)||
       strcmp(selected->asset.version,offer.version)||selected->asset.bytes!=offer.bytes||
       memcmp(selected->asset.sha,offer.sha,sizeof(offer.sha))||
       strcmp(selected->asset.name,offer.name)||strcmp(selected->asset.url,offer.url))return false;
    const int relation=compare_version(selected->parsed,current);
    if(!relation||(relation<0)!=older_confirmed)return false;
    if(!running_app[0] && (!mount_path[0]||!loader_destination())) {
        view.failed_phase=UPDATE_DOWNLOADING;view.phase=UPDATE_ERROR;
        snprintf(view.status,sizeof(view.status),"%s",cc_text(CC_TX_UPDATE_TARGET_UNAVAILABLE));
        return false;
    }
    apply_authorized=false;background_download=background&&!older_confirmed;ready_screen=!background_download;
    if(launch(true))return true;
    background_download=ready_screen=false;return false;
}
bool update_install(void){return install_selected(false,false);}
bool update_install_background(void){return install_selected(false,true);}
bool update_install_older(void){return install_selected(true,false);}
bool update_background_active(void){return background_download&&active&&install_job;}
bool update_ready_probe_active(void){return active&&ready_probe_job;}
bool update_ready_available(void){return view.phase==UPDATE_READY&&!recovery_ready&&!view.downgrade;}
bool update_ready_fence(void){return view.phase==UPDATE_READY&&(recovery_ready||ready_screen||!background_download);}
bool update_ready_prompt_pending(void){return ready_prompt;}
bool update_take_ready_prompt(bool quiet){if(!quiet||!ready_prompt||!update_ready_available())return false;ready_prompt=false;return true;}
bool update_park_ready(void){if(!update_ready_available()||apply_authorized)return false;background_download=true;ready_screen=false;ready_prompt=false;return true;}
void update_open_ready(void){if(update_ready_available()){ready_screen=true;ready_prompt=false;}}
bool update_authorize_apply(void){if(active||view.phase!=UPDATE_READY)return false;apply_authorized=true;return true;}
bool update_cancel_allowed(void){return active&&!atomic_load(&committing)&&!atomic_load(&finished);}
bool update_recovery_available(void)
{
    return boot_target[0]&&boot_backup[0]&&boot_marked;
}
bool update_recovery_prepare(void)
{
    if(active||view.phase==UPDATE_READY||!update_recovery_available()||
       (!running_app[0]&&!loader_destination()))return false;
    if(strcmp(running_app+strlen(mount_path)+1,boot_target))return false;
    resolve_boot_backup();
    char hidden[128];
    if(!cc_update_backup_path(boot_backup)&&!cc_update_sibling_archive(boot_target,boot_backup,hidden,sizeof(hidden)))return false;
    int n=snprintf(recovery_candidate,sizeof(recovery_candidate),"%s/%s",mount_path,boot_backup);
    if(n<=0||n>=(int)sizeof(staged_app)||!apply_file(recovery_candidate))return false;
    recovery_job=true;recovery_ready=false;recovery_authorized=false;apply_authorized=false;ready_screen=true;background_download=false;
    if(launch(false))return true;
    recovery_job=false;return false;
}
bool update_is_recovery(void){return atomic_load(&recovery_ready);}
void update_recovery_authorize(void){if(update_is_recovery()&&view.phase==UPDATE_READY)recovery_authorized=true;}
void update_recovery_abort(void){
    if(!update_is_recovery()||active||view.phase!=UPDATE_READY)return;
    recovery_authorized=apply_authorized=false;atomic_store(&recovery_ready,false);staged_app[0]=0;
    offer=(UpdateOffer){0};view=(UpdateView){0};
}
bool update_cancel(void)
{
    if(!active || atomic_load(&committing) || atomic_load(&finished))return false;
    atomic_store(&canceled,true);
    return true;
}

bool update_tick(void)
{
    if(!active)return false;
    if(atomic_load(&finished)) {
        pthread_join(thread,NULL);
        if(ready_probe_job){
            const bool interrupted=atomic_load(&canceled);
            active=auto_job=ready_probe_job=false;
            if(interrupted){ready_probe_pending=true;return false;}
            if(worker_view.phase==UPDATE_READY){
                view=worker_view;offer=worker_offer;release_catalog=worker_catalog;release_catalog_sequence=manifest_floor.sequence;
                snprintf(installed_notes,sizeof(installed_notes),"%s",worker_installed_notes);
                background_download=true;ready_screen=apply_authorized=false;ready_prompt=true;return true;
            }
            if(release_catalog.count&&release_catalog_sequence!=manifest_floor.sequence){release_catalog.count=0;release_catalog_sequence=0;view=(UpdateView){0};offer=(UpdateOffer){0};return true;}
            return false;
        }
        const bool background=auto_job,was_cancelled=atomic_load(&canceled);
        const bool check=!install_job&&!recovery_job;
        const bool check_ok=check&&!was_cancelled&&
            (worker_view.phase==UPDATE_AVAILABLE||worker_view.phase==UPDATE_CURRENT);
        active=false;
        /* A canceled/failed worker may nevertheless have advanced the shared
           durable floor. Never retain an offer from a superseded catalog.
           If both origins merely failed, keep the last verified catalog for
           explicit exact-version notes, while the manual UI reports failure. */
        const bool stale_catalog=release_catalog.count&&release_catalog_sequence!=manifest_floor.sequence;
        if(stale_catalog){release_catalog.count=0;release_catalog_sequence=0;}
        if(!background||check_ok||stale_catalog){
            view=worker_view;offer=worker_offer;
            if(!recovery_job)resolve_boot_backup();
            if(check_ok&&view.release_count==worker_catalog.count){
                release_catalog=worker_catalog;release_catalog_sequence=manifest_floor.sequence;
                snprintf(installed_notes,sizeof(installed_notes),"%s",worker_installed_notes);
            }else if(!install_job){
                offer=(UpdateOffer){0};view.release_count=view.release_index=0;
                if(view.phase==UPDATE_READY&&recovery_ready)offer=worker_offer;
            }
        }
        bool startup_result=false;
        if(check){
            cc_policy_finished(&boot_session,update_ms(),was_cancelled?CC_UPDATE_CHECK_CANCELLED:
                check_ok?CC_UPDATE_CHECK_OK:CC_UPDATE_CHECK_FAILED,worker_retry_ms);
            if(background&&check_ok){
                /* The first successful automatic startup check answers the
                   initial offer once, even when its center record already
                   exists. Later probes can add records/toasts, never a modal. */
                startup_result=!boot_session.startup_resolved;
                boot_session.startup_resolved=true;
                if(startup_result&&policy.popups&&view.phase==UPDATE_AVAILABLE&&!view.downgrade)
                    cc_policy_queue_offer(&boot_session,&policy,view.version,update_now());
            }else if(check_ok&&view.phase==UPDATE_AVAILABLE&&!view.downgrade)
                cc_policy_observe(&boot_session,view.version);
        }
        recovery_job=false;
        if(!was_cancelled){
            CcUpdatePolicy next=policy;
            if(!install_job)next.checked=update_now();
            const bool notice_added=check_ok&&view.phase==UPDATE_AVAILABLE&&!view.downgrade&&cc_policy_notice_record(&next,view.version);
            if(notice_added&&background&&!startup_result&&policy.popups&&cc_policy_offer(&policy,view.version,update_now()))
                snprintf(boot_session.toast_version,sizeof(boot_session.toast_version),"%s",view.version);
            if(worker_view.phase==UPDATE_ERROR)snprintf(next.failure,sizeof(next.failure),"%s",worker_view.status);
            else if(check_ok)next.failure[0]=0;
            /* Repeated identical 304/current results still update the
               in-memory last-check time without writing the SD twice/min. */
            if(notice_added||!background||strcmp(next.failure,policy.failure)||!policy_last_flush||
               (next.checked>policy_last_flush&&next.checked-policy_last_flush>=300)){
                if(!install_job||worker_view.phase==UPDATE_ERROR){
                    if(!save_policy(&next)&&(!install_job||background)){
                        if(notice_added){policy.notice_count=next.notice_count;memcpy(policy.notices,next.notices,sizeof(policy.notices));}
                        policy.checked=next.checked;
                        snprintf(policy.failure,sizeof(policy.failure),"%s",next.failure);
                    }
                }
            }else policy.checked=next.checked;
        }
        if(install_job&&view.phase!=UPDATE_READY){background_download=ready_screen=false;}
        auto_job=false;
        return !background||check_ok||stale_catalog;
    }
    if(auto_job)return false; /* Background metadata has no synthetic UI progress. */
    UpdatePhase phase=(UpdatePhase)atomic_load(&worker_phase);
    unsigned percent=atomic_load(&worker_progress);
    bool changed=phase!=view.phase || percent!=view.progress;
    view.phase=phase;view.progress=percent;
    if(phase==UPDATE_DOWNLOADING&&changed){
        view.received_bytes=atomic_load(&worker_received);
        view.elapsed_seconds=(unsigned)((OSTicksToMilliseconds(OSGetSystemTime())-download_start_ms)/1000);
    }
    return changed;
}

/* Deterministic archive mapping is valid even after losing power between
   moving the verified payload and moving its receipt. */
static void resolve_boot_backup(void)
{
    char hidden[128],old[768],next[768];
    if(!boot_backup[0]||!mount_path[0])return;
    if(!cc_update_archive_path(boot_backup,hidden,sizeof(hidden))&&
       !cc_update_sibling_archive(boot_target,boot_backup,hidden,sizeof(hidden)))return;
    if(!strcmp(boot_backup,hidden))return;
    int a=snprintf(old,sizeof(old),"%s/%s",mount_path,boot_backup),b=snprintf(next,sizeof(next),"%s/%s",mount_path,hidden);
    if(a>0&&a<(int)sizeof(old)&&b>0&&b<(int)sizeof(next)&&apply_absent(old)&&apply_file(next))
        snprintf(boot_backup,sizeof(boot_backup),"%s",hidden);
}
void update_init(const char *mount)
{
    if(active)return;
    recovery_job=recovery_ready=recovery_authorized=false;recovery_candidate[0]=0;
    clear_metadata_cache();worker_maintenance=retention_discover=false;worker_retry_ms=0;policy_last_flush=0;
    installed_notes[0]=worker_installed_notes[0]=0;
    view=(UpdateView){0};offer=(UpdateOffer){0};mount_path[0]=0;running_app[0]=staged_app[0]=0;
    release_catalog.count=worker_catalog.count=0;release_catalog_sequence=0;
    free(signed_catalog.data);signed_catalog=(Metadata){0};
    background_download=ready_screen=ready_prompt=ready_probe_pending=ready_probe_job=apply_authorized=false;
    result_path[0]=0;
    if(mount && strlen(mount)<sizeof(mount_path))snprintf(mount_path,sizeof(mount_path),"%s",mount);
    manifest_floor_load(mount_path);
    for(unsigned i=0;i<2;i++){
        ready_paths[i][0]=0;
        if(mount_path[0]){int n=snprintf(ready_paths[i],sizeof(ready_paths[i]),"%s" CREAM_CONFIG_DIR "/update-ready-%u.cfg",mount_path,i);
            if(n<=0||n>=(int)sizeof(ready_paths[i]))ready_paths[i][0]=0;
            else if(apply_file(ready_paths[i]))ready_probe_pending=true;}
    }
    if(mount_path[0]) {
        int n=snprintf(result_path,sizeof(result_path),"%s" CREAM_CONFIG_DIR "/update-result.txt",mount_path);
        if(n<=0||n>=(int)sizeof(result_path))result_path[0]=0;
    }
    policy=cc_policy_defaults();policy_slot=-1;boot_session=(CcUpdateSession){0};auto_job=boot_marked=false;
    legacy_result=foreground_seen=false;legacy_name[0]=0;
    boot_target[0]=boot_backup[0]=trial_path[0]=boot_marker_path[0]=0;
    for(int i=0;i<2;i++){
        policy_paths[i][0]=0;if(!mount_path[0])continue;
        snprintf(policy_paths[i],sizeof(policy_paths[i]),"%s" CREAM_CONFIG_DIR "/update-options-%d.cfg",mount_path,i);
        CcUpdatePolicy saved;FILE *f=fopen(policy_paths[i],"rb");
        if(f){if(cc_policy_decode(f,&saved)&&saved.sequence>policy.sequence){policy=saved;policy_slot=i;}fclose(f);}
    }
    if(result_path[0]){
        snprintf(trial_path,sizeof(trial_path),"%s" CREAM_CONFIG_DIR "/update-trial.txt",mount_path);
        snprintf(boot_marker_path,sizeof(boot_marker_path),"%s" CREAM_CONFIG_DIR "/update-boot-ok.txt",mount_path);
        FILE *f=fopen(trial_path,"rb");char v[35],target[354],backup[450],end[8],safe[352];
        if(f){
            if(cc_policy_field(f,v,sizeof(v))&&!strcmp(v,CREAM_UPDATE_VERSION)&&cc_policy_field(f,target,sizeof(target))&&
                cc_update_app_path(target,safe,sizeof(safe))&&!strcmp(safe,target)&&cc_policy_field(f,backup,sizeof(backup))&&
                cc_update_backup_path(backup)&&cc_policy_field(f,end,sizeof(end))&&!strcmp(end,"END")){
                snprintf(boot_target,sizeof(boot_target),"%s",safe);snprintf(boot_backup,sizeof(boot_backup),"%s",backup);
            }fclose(f);
        }
    }
    if(result_path[0]) {
        FILE *f=fopen(result_path,"rb");
        if(f) {
            int result=0;char version[32]={0};Version previous,current;
            int fields=fscanf(f,"%d %31s",&result,version);
            if(fields==2 && result==CC_UPDATE_APPLY_RECOVERY_VISIBLE && !strcmp(version,CREAM_UPDATE_VERSION) && boot_target[0]){
                char sibling[448];if(cc_update_recovery_sibling(boot_target,boot_backup,sibling,sizeof(sibling)))
                    snprintf(boot_backup,sizeof(boot_backup),"%s",sibling);
            }
            if(fields==2 && result==CC_UPDATE_APPLY_OK && !strcmp(version,CREAM_UPDATE_VERSION) && !boot_target[0]){
                legacy_result=true;
                FILE *legacy=fopen(boot_marker_path,"rb");char v[35],dst[354],backup[450],end[8],checked[352];
                if(legacy){
                    if(cc_policy_field(legacy,v,sizeof(v))&&!strcmp(v,version)&&cc_policy_field(legacy,dst,sizeof(dst))&&
                        cc_update_app_path(dst,checked,sizeof(checked))&&!strcmp(dst,checked)&&
                        cc_policy_field(legacy,backup,sizeof(backup))&&cc_update_backup_path(backup)&&
                        cc_policy_field(legacy,end,sizeof(end))&&!strcmp(end,"END")){
                        snprintf(boot_target,sizeof(boot_target),"%s",checked);snprintf(boot_backup,sizeof(boot_backup),"%s",backup);
                    }
                    fclose(legacy);
                }
            }
            if(fields==2 && result<0 &&
               parse_version(version,&previous)&&parse_installed_version(&current)&&
               compare_version(previous,current)>0) {
                view.failed_phase=UPDATE_INSTALLING;view.phase=UPDATE_ERROR;
                snprintf(view.status,sizeof(view.status),"%s",cc_text(result==CC_UPDATE_APPLY_RECOVERY_REQUIRED?
                    CC_TX_UPDATE_RECOVERY_REQUIRED:CC_TX_UPDATE_COMMIT_FAILED));
            }
            fclose(f);
        }
    }
    resolve_boot_backup();
}

void update_shutdown(void)
{
    if(active){
        if(!atomic_load(&committing))atomic_store(&canceled,true);
        pthread_join(thread,NULL);active=false;
    }
    clear_metadata_cache();free(signed_catalog.data);signed_catalog=(Metadata){0};
}


static bool apply_file(const char *path)
{
    struct stat st;return probe_path(path,&st)==0&&S_ISREG(st.st_mode);
}
static bool apply_absent(const char *path)
{
    struct stat st;return probe_path(path,&st)!=0&&errno==ENOENT;
}
static bool apply_verify(const char *path,void *expected)
{
    struct stat st;
    if(probe_path(path,&st)!=0||!S_ISREG(st.st_mode)||st.st_size<0||(uint64_t)st.st_size!=((const UpdateOffer *)expected)->bytes)return false;
    FILE *f=fopen(path,"rb");
    const bool ok=f&&verify_asset(f,NULL,(const UpdateOffer *)expected);
    if(f)fclose(f);
    return ok;
}

const char *update_backup_name(void){return boot_backup;}
bool update_boot_verified(void){return boot_marked;}
void update_mark_foreground_ready(void){
    /* Called once after a healthy foreground frame. Exact running path + version
       prevents marking a backup or manually opened unrelated copy as installed. */
    foreground_seen=true;
    if(!active)resolve_boot_backup();
    if(boot_marked||!boot_target[0]||!boot_backup[0]||!boot_marker_path[0])return;
    if(!running_app[0]&&!loader_destination())return;
    size_t root=strlen(mount_path);
    if(strncmp(running_app,mount_path,root)||running_app[root]!='/'||strcmp(running_app+root+1,boot_target))return;
    char full[768];snprintf(full,sizeof(full),"%s/%s",mount_path,boot_backup);
    if(!apply_file(full))return;
    FILE *f=fopen(boot_marker_path,"wb");if(!f)return;
    bool ok=fprintf(f,"%s\n%s\n%s\nEND\n",CREAM_UPDATE_VERSION,boot_target,boot_backup)>0&&flush_file(f);
    if(fclose(f)!=0)ok=false;boot_marked=ok;
}
/* Pre-0.9.1 receipts have no path. Never infer the "latest" backup or
   automatically run or restore one: offer the one exact local candidate only
   after foreground boot, require owner action, and never overwrite a file. */
static bool legacy_basename(const char *name,char nonce[17]){
    const char prefix[]=".CreamCloud-previous-";size_t n=strlen(name);
    if(n<sizeof(prefix)+4||strncmp(name,prefix,sizeof(prefix)-1)||strcmp(name+n-4,".bak"))return false;
    size_t len=n-(sizeof(prefix)-1)-4;if(!len||len>16)return false;
    for(size_t i=0;i<len;i++)if(hex_digit((unsigned char)name[sizeof(prefix)-1+i])<0)return false;
    memcpy(nonce,name+sizeof(prefix)-1,len);nonce[len]=0;return true;
}
static bool legacy_folder(char folder[352]){
    if(!foreground_seen||!legacy_result||boot_backup[0])return false;
    if(!running_app[0]&&!loader_destination())return false;
    snprintf(folder,352,"%s",running_app);char *end=strrchr(folder,'/');if(!end)return false;
    *end=0;return true;
}
void update_find_legacy_backup(void){
    char folder[352],nonce[17],candidate[72]={0};legacy_name[0]=0;
    if(!legacy_folder(folder))return;
    DIR *dir=opendir(folder);if(!dir)return;unsigned matches=0;struct dirent *e;
    while((e=readdir(dir))!=NULL)if(legacy_basename(e->d_name,nonce)){
        ++matches;if(matches>1)break;snprintf(candidate,sizeof(candidate),"%s",e->d_name);
    }
    closedir(dir);
    if(matches!=1)return;
    char src[448],magic[4];snprintf(src,sizeof(src),"%s/%s",folder,candidate);
    if(!apply_file(src))return;FILE *f=fopen(src,"rb");if(!f)return;
    bool valid=fread(magic,1,4,f)==4&&!memcmp(magic,"WUHB",4);fclose(f);
    if(valid)snprintf(legacy_name,sizeof(legacy_name),"%s",candidate);
}
const char *update_legacy_backup_name(void){return legacy_name;}
bool update_enable_legacy_backup(void){
    char selected[72],folder[352],nonce[17],dir[352],src[448],dst[512],relative[120],old[512];
    snprintf(selected,sizeof(selected),"%s",legacy_name);
    update_find_legacy_backup();
    if(!selected[0]||strcmp(selected,legacy_name)||!legacy_basename(selected,nonce)||!legacy_folder(folder))return false;
    snprintf(relative,sizeof(relative),CC_UPDATE_ARCHIVE_DIR "/Previous-%s.bak",nonce);
    if(!cc_update_backup_path(relative))return false;
    snprintf(src,sizeof(src),"%s/%s",folder,selected);snprintf(dst,sizeof(dst),"%s/%s",mount_path,relative);
    snprintf(old,sizeof(old),"%s/" CC_UPDATE_LEGACY_DIR "/Previous-%s.wuhb",mount_path,nonce);
    if(!recovery_directory(dir)||!apply_absent(old)||!apply_absent(dst)||rename(src,dst)!=0)return false;
    snprintf(boot_backup,sizeof(boot_backup),"%s",relative);
    snprintf(boot_target,sizeof(boot_target),"%s",running_app+strlen(mount_path)+1);legacy_name[0]=0;
    update_mark_foreground_ready();return true;
}
static int apply_staged_update(void)
{
    retention_anchor[0]=0;
    if(!apply_authorized||view.phase!=UPDATE_READY||!staged_app[0]||!running_app[0]||(recovery_ready&&!recovery_authorized))
        return CC_UPDATE_APPLY_NOT_STAGED;
    /* The content bundle is held open by Aroma, not just by our own FILEs.
     * Only call after audio, UI, and all media workers have been destroyed.
     * If unsupported/busy, do not touch the running package. The verified
     * stage is preserved for retry from the previous version. */
    if(!unmount_bundle)return CC_UPDATE_APPLY_UNMOUNT_FAILED;
    atomic_store(&canceled,false);
    const bool verified_current=recovery_current.bytes&&!strcmp(recovery_current.version,CREAM_UPDATE_VERSION)&&apply_verify(running_app,&recovery_current);
    if(recovery_ready && (!verified_current||!apply_verify(staged_app,&offer)))return CC_UPDATE_APPLY_BAD_STAGE;
    if(unmount_bundle()!=0)return CC_UPDATE_APPLY_UNMOUNT_FAILED;
    char recovery[448],backup[448],folder[352];
    snprintf(folder,sizeof(folder),"%s",running_app);
    char *slash=strrchr(folder,'/');
    if(!slash)return CC_UPDATE_APPLY_BAD_STAGE;
    *slash=0;
    const unsigned long long nonce=(unsigned long long)OSGetTime();
    int r=snprintf(recovery,sizeof(recovery),"%s/CreamCloud-Recovery-%llx.wuhb",folder,nonce);
    /* Keep the original launchable even if the new package never starts.
       Use a new filename; never overwrite the previous known-good backup. */
    char relative[128],backup_dir[352];
    snprintf(relative,sizeof(relative),CC_UPDATE_ARCHIVE_DIR "/Previous-%llx.bak",nonce);
    int b=snprintf(backup,sizeof(backup),"%s/%s",mount_path,relative);
    if(!cc_update_backup_path(relative)||!recovery_directory(backup_dir))return CC_UPDATE_APPLY_BAD_STAGE;
    char legacy[512],receipt_check[520];
    snprintf(legacy,sizeof(legacy),"%s/" CC_UPDATE_LEGACY_DIR "/Previous-%llx.wuhb",mount_path,nonce);
    snprintf(receipt_check,sizeof(receipt_check),"%s.meta",backup);
    /* Do not replace the outstanding trial receipt on a known nonce collision. */
    if(r<=0||r>=(int)sizeof(recovery)||b<=0||b>=(int)sizeof(backup)||
       !apply_absent(recovery)||!apply_absent(backup)||!apply_absent(legacy)||!apply_absent(receipt_check))
        return CC_UPDATE_APPLY_BAD_STAGE;
    if(!trial_path[0])return CC_UPDATE_APPLY_BAD_STAGE;
    const char *target=running_app+strlen(mount_path)+1;
    FILE *journal=fopen(trial_path,"wb");if(!journal)return CC_UPDATE_APPLY_BAD_STAGE;
    bool journal_ok=fprintf(journal,"%s\n%s\n%s\nEND\n",offer.version,target,relative)>0&&flush_file(journal);
    if(fclose(journal)!=0)journal_ok=false;
    if(!journal_ok)return CC_UPDATE_APPLY_BAD_STAGE;
    const CcUpdateFs fs={apply_file,apply_absent,apply_verify,rename};
    int result=cc_update_swap(&fs,running_app,staged_app,recovery,backup,&offer);
    if(verified_current&&(result==CC_UPDATE_APPLY_OK||result==CC_UPDATE_APPLY_RECOVERY_VISIBLE)){
        const char *preserved=result==CC_UPDATE_APPLY_OK?backup:recovery;
        char receipt[520];int n=snprintf(receipt,sizeof(receipt),"%s.meta",preserved);
        if(n>0&&n<(int)sizeof(receipt)){
            if(recovery_write_receipt(receipt,&recovery_current)&&result==CC_UPDATE_APPLY_OK)
                snprintf(retention_anchor,sizeof(retention_anchor),"%s",relative);
        }
    }
    return result;
}

int update_apply_on_exit(void)
{
    const int result=apply_staged_update();
    bool recorded=false;
    if(result_path[0]&&result!=CC_UPDATE_APPLY_NOT_STAGED) {
        FILE *f=fopen(result_path,"wb");
        if(f) {
            recorded=fprintf(f,"%d %s\n",result,offer.version)>0&&flush_file(f);
            if(fclose(f)!=0)recorded=false;
        }
    }
    if(recorded&&result==CC_UPDATE_APPLY_OK&&retention_anchor[0]){
        /* The published replacement, old archive and transaction receipt are
         * complete. Preserve the new rollback and previous boot journal.
         * Power loss before this point never starts cleanup. */
        char prior[128]={0};
        if(!cc_update_archive_path(boot_backup,prior,sizeof(prior))&&
           !cc_update_sibling_archive(boot_target,boot_backup,prior,sizeof(prior)))prior[0]=0;
        retain_recovery(&release_catalog,retention_anchor,prior,offer.version);
    }
    return result;
}

void update_release_loader(void)
{
    if(loader_module){OSDynLoad_Release(loader_module);loader_module=NULL;}
    unmount_bundle=NULL;launch_homebrew=NULL;restart_relative[0]=0;
}
