/* Isolated optional account decoration. No shared Drive curl buffers, no
 * network or SD reads on the render thread, and no authority on photo GETs. */
#include "drive_profile_cache.h"
extern bool drive_profile_decode(const unsigned char *,size_t,unsigned char[DP_BYTES],unsigned *);
typedef struct {unsigned char *p;size_t used,cap;} DPBuffer;
typedef struct {int64_t utc;bool valid;} DPDate;
static size_t dp_date_header(char *data,size_t size,size_t count,void *context){
    size_t n=size*count;DPDate *d=context;
    if(n>=5&&!strncasecmp(data,"HTTP/",5))d->valid=false;
    else if(n>5&&!strncasecmp(data,"Date:",5)){
        size_t i=5;while(i<n&&(data[i]==' '||data[i]=='\t'))++i;
        d->valid=cloud_http_date(data+i,n-i,&d->utc);
    }return n;
}
typedef struct {
    char access[sizeof(access_token)],refresh[sizeof(refresh_token)],app[sizeof(client)],app_secret[sizeof(secret)];
    char file[360],part[370],namefile[360],namepart[370];bool purge,persist,verified,want_retry,diagnostic;
    unsigned epoch;
    DriveProfile info;
} DPJob;
static DPJob dp_job;
static DriveProfile dp_ui;
static pthread_t dp_thread;
static bool dp_active,dp_wanted,dp_needs_purge;
static unsigned dp_epoch,dp_diagnostic;
static bool dp_diagnostic_request;
unsigned drive_diagnostic_state(void){return dp_diagnostic;}
bool drive_diagnostic_start(void){
    if(!view.linked||active||dp_active||view.pending||dp_needs_purge||dp_diagnostic_request)return false;
    dp_diagnostic_request=true;dp_diagnostic=DRIVE_DIAG_RUNNING;return true;
}
static OSTime dp_next;
static atomic_bool dp_stop,dp_done;
static size_t dp_receive(char *p,size_t size,size_t count,void *user){
    DPBuffer *b=user;if(!size||count>SIZE_MAX/size || atomic_load(&dp_stop))return 0;
    size_t n=size*count;if(n>b->cap-b->used)return 0;
    memcpy(b->p+b->used,p,n);b->used+=n;b->p[b->used]=0;return n;
}
static int dp_cancel(void *unused,curl_off_t a,curl_off_t b,curl_off_t c,curl_off_t d){
    (void)unused;(void)a;(void)b;(void)c;(void)d;return atomic_load(&dp_stop);
}
#define DP_ABOUT "https://www.googleapis.com/drive/v3/about?fields=user(displayName,photoLink,permissionId)"
#define DP_TOKEN "https://oauth2.googleapis.com/token"
static bool dp_request(const char *url,const char *access,const char *form,DPBuffer *b){
    if(atomic_load(&dp_stop) || (access && strcmp(url,DP_ABOUT)) || (form && strcmp(url,DP_TOKEN)) ||
       (!access&&!form&&!dp_photo_url(url)))return false;
    b->used=0;b->p[0]=0;CURL *c=curl_easy_init();if(!c)return false;
    struct curl_slist *headers=NULL;char auth[sizeof(access_token)+32];
    struct curl_blob ca={drive_ca_begin,(size_t)((uintptr_t)drive_ca_end-(uintptr_t)drive_ca_begin),CURL_BLOB_NOCOPY};
    bool good=false;long status=0;DPDate date={0};
#define DP_OPT(k,v) do{if(curl_easy_setopt(c,k,v)!=CURLE_OK)goto finish;}while(0)
    DP_OPT(CURLOPT_URL,url);DP_OPT(CURLOPT_CAINFO_BLOB,&ca);
    DP_OPT(CURLOPT_SSL_VERIFYPEER,1L);DP_OPT(CURLOPT_SSL_VERIFYHOST,2L);
    DP_OPT(CURLOPT_FOLLOWLOCATION,0L);DP_OPT(CURLOPT_NOSIGNAL,1L);
    DP_OPT(CURLOPT_CONNECTTIMEOUT,4L);DP_OPT(CURLOPT_TIMEOUT,9L);
    DP_OPT(CURLOPT_MAXFILESIZE_LARGE,(curl_off_t)b->cap);
    DP_OPT(CURLOPT_WRITEFUNCTION,dp_receive);DP_OPT(CURLOPT_WRITEDATA,b);
    DP_OPT(CURLOPT_NOPROGRESS,0L);DP_OPT(CURLOPT_XFERINFOFUNCTION,dp_cancel);
    if(access){DP_OPT(CURLOPT_HEADERFUNCTION,dp_date_header);DP_OPT(CURLOPT_HEADERDATA,&date);
        snprintf(auth,sizeof(auth),"Authorization: Bearer %s",access);
        headers=curl_slist_append(NULL,auth);if(!headers)goto finish;DP_OPT(CURLOPT_HTTPHEADER,headers);}
    if(form){DP_OPT(CURLOPT_POSTFIELDS,form);}
    good=curl_easy_perform(c)==CURLE_OK && curl_easy_getinfo(c,CURLINFO_RESPONSE_CODE,&status)==CURLE_OK && status==200;
    if(good&&access&&date.valid)drive_clock_observe(date.utc);
finish:
    curl_easy_cleanup(c);curl_slist_free_all(headers);return good&&!atomic_load(&dp_stop);
#undef DP_OPT
}
static bool dp_access(DPJob *j,DPBuffer *b){
    if(*j->access)return true;
    if(!*j->refresh||!*j->app||!*j->app_secret)return false;
    CURL *c=curl_easy_init();if(!c)return false;
    char *id=curl_easy_escape(c,j->app,0),*s=curl_easy_escape(c,j->app_secret,0),*r=curl_easy_escape(c,j->refresh,0);
    char form[8500];int n=(id&&s&&r)?snprintf(form,sizeof(form),"grant_type=refresh_token&client_id=%s&client_secret=%s&refresh_token=%s",id,s,r):-1;
    curl_free(id);curl_free(s);curl_free(r);curl_easy_cleanup(c);
    return n>0&&(size_t)n<sizeof(form)&&dp_request(DP_TOKEN,NULL,form,b)&&
           field((const char*)b->p,"access_token",j->access,sizeof(j->access));
}
/* Remove all disk records from an old session even if unlink raced a fetch.
 * All SD I/O, including purge, is serialized on this optional worker. */
static void dp_purge_avatar(const DPJob *j){if(*j->file){remove(j->file);remove(j->part);}}
static void dp_purge(const DPJob *j){dp_purge_avatar(j);if(*j->namefile){remove(j->namefile);remove(j->namepart);}}
static void *dp_work(void *unused){
    (void)unused;DPJob *j=&dp_job;
    OSThread *self=OSGetCurrentThread();OSSetThreadAffinity(self,OS_THREAD_ATTRIB_AFFINITY_ANY);
    if(OSGetThreadPriority(self)<23)OSSetThreadPriority(self,23);
    if(j->purge)dp_purge(j);
    if(!*j->access&&!*j->refresh)goto done;
    unsigned char json[8193];DPBuffer b={json,0,sizeof(json)-1};
    if(!dp_access(j,&b)||!dp_request(DP_ABOUT,j->access,NULL,&b)||!b.used||memchr(json,0,b.used))goto done;
    cJSON *doc=cJSON_ParseIsolated((const char*)json,b.used+1);
    const cJSON *u=cJSON_GetObjectItemCaseSensitive(doc,"user");
    const char *id=string(u,"permissionId"),*link=string(u,"photoLink");
    if(!dp_identity(id)){cJSON_Delete(doc);goto done;}
    dp_screen_name(j->info.name,string(u,"displayName"));j->verified=true;
    if(j->diagnostic){cJSON_Delete(doc);goto done;}
    if(j->persist&&*j->namefile){
        unsigned char identity[32];mbedtls_sha256_context names;mbedtls_sha256_init(&names);
        bool valid=mbedtls_sha256_starts_ret(&names,0)==0&&
            mbedtls_sha256_update_ret(&names,(const unsigned char*)id,strlen(id)+1)==0&&
            mbedtls_sha256_finish_ret(&names,identity)==0;mbedtls_sha256_free(&names);
        char cached_name[161]={0};
        bool cached=valid&&dp_read_name(j->namefile,identity,cached_name);
        if(!cached)remove(j->namefile);
        if(cached&&!*j->info.name)snprintf(j->info.name,sizeof(j->info.name),"%s",cached_name);
        if(valid&&*j->info.name&&(!cached||strcmp(cached_name,j->info.name))&&!atomic_load(&dp_stop)&&
           dp_stash_name(j->namepart,identity,j->info.name)){
            if(!atomic_load(&dp_stop)){
                /* Some FAT implementations do not replace an existing file. */
                remove(j->namefile);
                if(rename(j->namepart,j->namefile)!=0)remove(j->namepart);
            }else remove(j->namepart);
        }
    }
    if(!dp_photo_url(link)){if(j->persist)dp_purge_avatar(j);cJSON_Delete(doc);goto done;}
    unsigned char key[32];mbedtls_sha256_context hash;mbedtls_sha256_init(&hash);
    bool keyed=mbedtls_sha256_starts_ret(&hash,0)==0 &&
        mbedtls_sha256_update_ret(&hash,(const unsigned char*)id,strlen(id)+1)==0 &&
        mbedtls_sha256_update_ret(&hash,(const unsigned char*)link,strlen(link))==0 &&
        mbedtls_sha256_finish_ret(&hash,key)==0;mbedtls_sha256_free(&hash);
    if(j->persist && keyed && *j->file && dp_read_cache(j->file,key,&j->info))j->info.photo=true;
    else{
        if(j->persist)dp_purge_avatar(j);
        unsigned char *src=malloc(DP_INPUT_LIMIT+1);
        if(src){DPBuffer img={src,0,DP_INPUT_LIMIT};
            char high[2049];
            if(dp_high_url(link,high))j->info.photo=dp_request(high,NULL,NULL,&img)&&
                drive_profile_decode(src,img.used,j->info.rgba,&j->info.source_side);
            if(!j->info.photo&&!atomic_load(&dp_stop))j->info.photo=dp_request(link,NULL,NULL,&img)&&
                drive_profile_decode(src,img.used,j->info.rgba,&j->info.source_side);
            if(j->info.photo && j->persist && keyed && *j->file&&!atomic_load(&dp_stop)&&dp_stash(j->part,key,&j->info)){
                if(atomic_load(&dp_stop)||rename(j->part,j->file)!=0)remove(j->part);
            }
            free(src);}
        if(!j->info.photo)j->want_retry=true;
    }if(j->info.photo)dp_prepare_views(&j->info);cJSON_Delete(doc);
done:
    memset(j->app_secret,0,sizeof(j->app_secret));memset(j->access,0,sizeof(j->access));memset(j->refresh,0,sizeof(j->refresh));
    atomic_store(&dp_done,true);return NULL;
}
static void dp_paths(DPJob *j){
    if(!*mount_path)return;
    int n=snprintf(j->file,sizeof(j->file),"%s" CREAM_CONFIG_DIR "/cache/drive-avatar-v1.bin",mount_path);
    if(n<=0||(size_t)n>=sizeof(j->file)){*j->file=0;return;}
    snprintf(j->part,sizeof(j->part),"%s.part",j->file);
    n=snprintf(j->namefile,sizeof(j->namefile),"%s" CREAM_CONFIG_DIR "/cache/drive-name-v1.bin",mount_path);
    if(n<=0||(size_t)n>=sizeof(j->namefile)){*j->namefile=0;return;}
    snprintf(j->namepart,sizeof(j->namepart),"%s.part",j->namefile);
}
static void dp_reset(void){
    ++dp_epoch;dp_diagnostic=DRIVE_DIAG_IDLE;dp_diagnostic_request=false;dp_wanted=false;dp_next=0;dp_needs_purge=true;
    memset(&dp_ui,0,sizeof(dp_ui));if(dp_active)atomic_store(&dp_stop,true);
}
const DriveProfile *drive_profile(void){
    if(!view.linked&&!setup_auth_ready)return NULL;
    dp_wanted=true;return &dp_ui;
}
static bool dp_tick(OSTime now){
    bool changed=false;
    if(dp_active&&atomic_load(&dp_done)){
        pthread_join(dp_thread,NULL);dp_active=false;
        if(dp_job.diagnostic){
            if(dp_job.epoch==dp_epoch&&view.linked){dp_diagnostic=dp_job.verified?DRIVE_DIAG_OK:DRIVE_DIAG_FAILED;changed=true;}
        }else if(dp_job.epoch==dp_epoch&&(view.linked||setup_auth_ready)&&dp_job.verified){
            dp_ui=dp_job.info;changed=true;
            if(!dp_job.want_retry)dp_next=now+OSSecondsToTicks(3600);
        }
        memset(&dp_job,0,sizeof(dp_job));
    }
    const bool diagnostic=dp_diagnostic_request&&view.linked;
    const bool requested=diagnostic||(dp_wanted&&now>=dp_next&&(view.linked||setup_auth_ready));
    if(dp_active || (!requested&&!dp_needs_purge) || active)return changed;
    memset(&dp_job,0,sizeof(dp_job));dp_paths(&dp_job);
    dp_job.epoch=dp_epoch;dp_job.purge=dp_needs_purge;dp_job.persist=view.linked&&!diagnostic;dp_job.diagnostic=diagnostic;
    if(requested){
        if(*access_token&&token_expires>now)snprintf(dp_job.access,sizeof(dp_job.access),"%s",access_token);
        else{snprintf(dp_job.refresh,sizeof(dp_job.refresh),"%s",refresh_token);snprintf(dp_job.app,sizeof(dp_job.app),"%s",client);
             snprintf(dp_job.app_secret,sizeof(dp_job.app_secret),"%s",secret);}
    }
    atomic_store(&dp_done,false);atomic_store(&dp_stop,false);
    if(pthread_create(&dp_thread,NULL,dp_work,NULL)==0){
        dp_active=true;dp_needs_purge=false;if(diagnostic)dp_diagnostic_request=false;else if(requested){dp_wanted=false;dp_next=now+OSSecondsToTicks(120); }
    }else{memset(&dp_job,0,sizeof(dp_job));if(diagnostic){dp_diagnostic_request=false;dp_diagnostic=DRIVE_DIAG_FAILED;changed=true;}else if(requested)dp_next=now+OSSecondsToTicks(120);}
    return changed;
}
static void dp_shutdown(void){
    if(dp_active){atomic_store(&dp_stop,true);pthread_join(dp_thread,NULL);dp_active=false;}
    if(dp_needs_purge){DPJob *j=&dp_job;memset(j,0,sizeof(*j));dp_paths(j);dp_purge(j);}
    memset(&dp_job,0,sizeof(dp_job));memset(&dp_ui,0,sizeof(dp_ui));
}
