/* A separate bounded, low-priority worker. It snapshots only the existing
   access token, never refreshes/relinks or mutates Drive, and never owns the
   regular request/response, listing, transfer progress or busy UI state. */
enum { CLOUD_SIZE_CACHE_CAP=48,CLOUD_SIZE_TTL_SECONDS=120,CLOUD_SIZE_FAILED_TTL=120 };
typedef struct {
    char id[CC_SIZE_ID_CAP];
    CloudSizeResult result;
    OSTime expires;
    unsigned generation;
} DriveSizeCache;
typedef struct {
    char id[CC_SIZE_ID_CAP],token[2200];
    char body[65536];size_t used;
    CloudSizeResult result;
    OSTime deadline;
    unsigned generation;
} DriveSizeJob;
static pthread_t size_thread;
static bool size_active;
static bool size_visible;
static atomic_bool size_cancel,size_done;
static unsigned size_generation=1,size_cache_next;
static DriveSizeCache size_cache[CLOUD_SIZE_CACHE_CAP];
static DriveSizeJob size_job;
static OSTime size_after; /* yield to foreground jobs/navigation */
static void invalidate_listed_metadata(void);

static void drive_size_interrupt(void)
{
    if(size_active)atomic_store(&size_cancel,true);
    size_after=OSGetSystemTime()+OSMillisecondsToTicks(350);
}
void drive_cloud_measure_visible(bool visible)
{
    if(size_visible&&!visible)drive_size_interrupt();
    size_visible=visible;
}
static void drive_size_invalidate(void)
{
    drive_size_interrupt();++size_generation;memset(size_cache,0,sizeof(size_cache));size_cache_next=0;
    invalidate_listed_metadata();
    if(view.page==DRIVE_CLOUD)for(size_t i=0;i<view.count;i++){
        if(view.size_directory[i]){
            view.size_state[i]=CC_SIZE_UNKNOWN;view.sizes[i][0]=0;view.listed_size[i]=false;
        }
    }
}
static bool size_user_stop(void *ctx){(void)ctx;return atomic_load(&size_cancel);}
static bool size_timed_out(const DriveSizeJob *job){return OSGetSystemTime()>=job->deadline;}
static int size_progress(void *ctx,curl_off_t a,curl_off_t b,curl_off_t c,curl_off_t d)
{(void)a;(void)b;(void)c;(void)d;return size_user_stop(ctx)||size_timed_out(ctx);}
static size_t size_body(char *data,size_t size,size_t count,void *ctx)
{
    DriveSizeJob *job=ctx;if(size&&count>SIZE_MAX/size)return 0;
    size_t n=size*count;if(n>=sizeof(job->body)-job->used)return 0;
    memcpy(job->body+job->used,data,n);job->used+=n;job->body[job->used]=0;return n;
}
static CloudSizeFetch size_page(void *ctx,const char *parent,const char *token,cJSON **doc)
{
    DriveSizeJob *job=ctx;*doc=NULL;
    if(size_user_stop(ctx))return CC_SIZE_FETCH_CANCELLED;
    if(size_timed_out(job)||!cloud_size_safe_id(parent))return CC_SIZE_FETCH_FAILED;
    CURL *curl=curl_easy_init();if(!curl)return CC_SIZE_FETCH_FAILED;
    char *encoded=*token?curl_easy_escape(curl,token,0):NULL;
    if(*token&&!encoded){curl_easy_cleanup(curl);return CC_SIZE_FETCH_FAILED;}
    char url[7000],auth[2250];
    int n=snprintf(url,sizeof(url),"https://www.googleapis.com/drive/v3/files"
        "?q=%%27%s%%27%%20in%%20parents%%20and%%20trashed%%3Dfalse"
        "&fields=nextPageToken%%2CincompleteSearch%%2Cfiles%%28id%%2CmimeType%%2Csize%%29"
        "&pageSize=100&spaces=drive&supportsAllDrives=true&includeItemsFromAllDrives=true%s%s",
        parent,encoded?"&pageToken=":"",encoded?encoded:"");
    curl_free(encoded);
    int a=snprintf(auth,sizeof(auth),"Authorization: Bearer %s",job->token);
    if(n<=0||(size_t)n>=sizeof(url)||a<=0||(size_t)a>=sizeof(auth)){curl_easy_cleanup(curl);return CC_SIZE_FETCH_FAILED;}
    struct curl_slist *headers=curl_slist_append(NULL,auth);
    struct curl_slist *json=headers?curl_slist_append(headers,"Accept: application/json"):NULL;
    if(!json){curl_slist_free_all(headers);curl_easy_cleanup(curl);return CC_SIZE_FETCH_FAILED;}
    job->used=0;job->body[0]=0;
    struct curl_blob trust={drive_ca_begin,(size_t)((uintptr_t)drive_ca_end-(uintptr_t)drive_ca_begin),CURL_BLOB_NOCOPY};
    if(curl_easy_setopt(curl,CURLOPT_CAINFO_BLOB,&trust)!=CURLE_OK){
        curl_slist_free_all(headers);curl_easy_cleanup(curl);return CC_SIZE_FETCH_FAILED;}
    curl_easy_setopt(curl,CURLOPT_URL,url);curl_easy_setopt(curl,CURLOPT_HTTPGET,1L);
    curl_easy_setopt(curl,CURLOPT_HTTPHEADER,headers);curl_easy_setopt(curl,CURLOPT_ACCEPT_ENCODING,"");
    curl_easy_setopt(curl,CURLOPT_NOSIGNAL,1L);curl_easy_setopt(curl,CURLOPT_CONNECTTIMEOUT_MS,2500L);
    curl_easy_setopt(curl,CURLOPT_TIMEOUT_MS,6500L);curl_easy_setopt(curl,CURLOPT_NOPROGRESS,0L);
    curl_easy_setopt(curl,CURLOPT_XFERINFOFUNCTION,size_progress);curl_easy_setopt(curl,CURLOPT_XFERINFODATA,job);
    curl_easy_setopt(curl,CURLOPT_WRITEFUNCTION,size_body);curl_easy_setopt(curl,CURLOPT_WRITEDATA,job);
    CURLcode code=curl_easy_perform(curl);long status=0;curl_easy_getinfo(curl,CURLINFO_RESPONSE_CODE,&status);
    curl_slist_free_all(headers);curl_easy_cleanup(curl);
    if(size_user_stop(ctx))return CC_SIZE_FETCH_CANCELLED;
    if(code!=CURLE_OK||status<200||status>=300||memchr(job->body,0,job->used))return CC_SIZE_FETCH_FAILED;
    *doc=cJSON_ParseWithLengthOpts(job->body,job->used+1,NULL,1);
    return *doc?CC_SIZE_FETCH_OK:CC_SIZE_FETCH_FAILED;
}
static void *drive_size_worker(void *unused)
{
    (void)unused;OSThread *worker=OSGetCurrentThread();OSSetThreadAffinity(worker,OS_THREAD_ATTRIB_AFFINITY_ANY);
    if(OSGetThreadPriority(worker)<24)OSSetThreadPriority(worker,24);
    size_job.result=cloud_size_walk(size_job.id,size_page,size_user_stop,&size_job);
    memset(size_job.token,0,sizeof(size_job.token));memset(size_job.body,0,sizeof(size_job.body));
    atomic_store(&size_done,true);return NULL;
}
static const DriveSizeCache *drive_size_known(const char *id,OSTime now)
{
    for(unsigned i=0;i<CLOUD_SIZE_CACHE_CAP;i++)
        if(size_cache[i].generation==size_generation&&now<size_cache[i].expires&&!strcmp(size_cache[i].id,id))return &size_cache[i];
    return NULL;
}
static bool drive_size_apply(size_t row,CloudSizeResult result)
{
    char value[25]="";
    if(result.state==CC_SIZE_KNOWN||result.state==CC_SIZE_PARTIAL)
        file_browser_size(value,sizeof(value),result.bytes);
    bool changed=view.size_state[row]!=result.state||strcmp(view.sizes[row],value);
    strcpy(view.sizes[row],value);view.size_state[row]=(unsigned char)result.state;
    view.listed_size[row]=result.state==CC_SIZE_KNOWN||result.state==CC_SIZE_PARTIAL;
    return changed;
}
static bool drive_size_folder(size_t i){return i<view.count&&view.size_directory[i];}
static bool drive_size_publish(OSTime now)
{
    if(!size_active||!atomic_load(&size_done))return false;
    pthread_join(size_thread,NULL);size_active=false;
    bool valid=size_job.generation==size_generation&&!size_job.result.cancelled&&!atomic_load(&size_cancel);
    if(valid){
        DriveSizeCache *slot=&size_cache[size_cache_next++%CLOUD_SIZE_CACHE_CAP];
        snprintf(slot->id,sizeof(slot->id),"%s",size_job.id);slot->result=size_job.result;
        slot->generation=size_generation;
        slot->expires=now+OSSecondsToTicks(slot->result.state==CC_SIZE_KNOWN?CLOUD_SIZE_TTL_SECONDS:CLOUD_SIZE_FAILED_TTL);
    }
    bool changed=false;
    if(view.page==DRIVE_CLOUD)for(size_t i=0;i<view.count;i++)
        if(drive_size_folder(i)&&!strcmp(file_ids[i],size_job.id)){
            if(valid)changed|=drive_size_apply(i,size_job.result);
            else if(view.size_state[i]==CC_SIZE_PENDING)changed|=drive_size_apply(i,(CloudSizeResult){0});
        }
    memset(&size_job,0,sizeof(size_job));return changed;
}
static bool drive_size_queue(OSTime now)
{
    if(!size_visible||size_active||active||!view.linked||view.pending||view.list_error||view.auth_error||view.page!=DRIVE_CLOUD||
       view.detail||view.slot_review||pending_page>=0||pending_library>=0||!view.count||
       now<size_after||!access_token[0]||(token_expires&&now+OSSecondsToTicks(20)>=token_expires))return false;
    /* Select first, then nearby rows, not hundreds of off-screen files.
       A complete result is reused until its per-account TTL or invalidation. */
    bool changed=false;
    size_t first=view.selected>3?view.selected-3:0,limit=first+8<view.count?first+8:view.count;
    for(size_t step=0;step<=limit-first;++step){
        size_t i=step?first+step-1:view.selected;if(!drive_size_folder(i)||!cloud_size_safe_id(file_ids[i]))continue;
        const DriveSizeCache *cached=drive_size_known(file_ids[i],now);
        if(cached){changed|=drive_size_apply(i,cached->result);continue;}
        memset(&size_job,0,sizeof(size_job));strcpy(size_job.id,file_ids[i]);strcpy(size_job.token,access_token);
        size_job.generation=size_generation;size_job.deadline=now+OSSecondsToTicks(18);
        atomic_store(&size_cancel,false);atomic_store(&size_done,false);
        size_active=pthread_create(&size_thread,NULL,drive_size_worker,NULL)==0;
        if(!size_active){
            memset(&size_job,0,sizeof(size_job));size_after=now+OSSecondsToTicks(5);return changed;
        }
        changed|=drive_size_apply(i,(CloudSizeResult){.state=CC_SIZE_PENDING});
        /* At most one new worker and one background request stream. */
        return changed;
    }
    return changed;
}
static void drive_size_shutdown(void)
{
    if(size_active){atomic_store(&size_cancel,true);pthread_join(size_thread,NULL);size_active=false;}
    memset(&size_job,0,sizeof(size_job));
}
