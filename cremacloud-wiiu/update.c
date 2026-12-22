#include "update.h"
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

extern unsigned char drive_ca_begin[],drive_ca_end[];
#define UPDATE_REPO "CubyCuboy/Cream-Cloud"
#define UPDATE_API "https://api.github.com/repos/" UPDATE_REPO "/releases?per_page=30"
#define UPDATE_ASSETS "https://github.com/" UPDATE_REPO "/releases/download/"
enum { UPDATE_MAX_METADATA=512*1024, UPDATE_MAX_ASSET=192*1024*1024, UPDATE_MIN_ASSET=64 };
typedef struct {
    char version[32],url[256],name[96];
    uint64_t bytes;
    unsigned char sha[32];
} UpdateOffer;
typedef struct { unsigned part[3]; } Version;
typedef enum { OFFER_BAD,OFFER_CURRENT,OFFER_AVAILABLE } OfferResult;
typedef struct { char *data; size_t length,capacity; bool overflow; } Metadata;
typedef struct { FILE *file; uint64_t bytes,limit; bool failed; } Download;

static UpdateView view,worker_view;
static UpdateOffer offer,worker_offer;
static char mount_path[256];
static bool active,install_job;
static pthread_t thread;
static atomic_bool canceled,finished,committing;
static atomic_uint worker_phase,worker_progress;

static bool parse_version(const char *text,Version *v)
{
    if(!text || !*text)return false;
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
    return !*text;
}

static int compare_version(Version a,Version b)
{
    for(unsigned i=0;i<3;++i)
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

static OfferResult read_offer(const cJSON *list,UpdateOffer *out,char *notes,size_t notes_capacity)
{
    Version current,best;
    if(!cJSON_IsArray(list) || !parse_version(CREAM_UPDATE_VERSION,&current))return OFFER_BAD;
    best=current;
    const cJSON *release,*selected=NULL;
    cJSON_ArrayForEach(release,list) {
        if(!cJSON_IsFalse(cJSON_GetObjectItemCaseSensitive(release,"draft")) ||
           !cJSON_IsFalse(cJSON_GetObjectItemCaseSensitive(release,"prerelease")))continue;
        const char *tag=json_text(release,"tag_name");
        Version version;
        if(strncmp(tag,"wiiu-v",6) || !parse_version(tag+6,&version) || compare_version(version,best)<=0)continue;
        selected=release;
        best=version;
    }
    if(!selected)return OFFER_CURRENT;
    const char *tag=json_text(selected,"tag_name");
    snprintf(out->version,sizeof(out->version),"%s",tag+6);
    snprintf(out->name,sizeof(out->name),"Cream-Cloud-WiiU-%s.wuhb",out->version);
    int url_size=snprintf(out->url,sizeof(out->url),UPDATE_ASSETS "%s/%s",tag,out->name);
    if(url_size<0 || (size_t)url_size>=sizeof(out->url))return OFFER_BAD;
    const cJSON *assets=cJSON_GetObjectItemCaseSensitive(selected,"assets"),*asset;
    if(!cJSON_IsArray(assets))return OFFER_BAD;
    bool found=false;
    cJSON_ArrayForEach(asset,assets) {
        if(strcmp(json_text(asset,"name"),out->name))continue;
        if(found || strcmp(json_text(asset,"browser_download_url"),out->url) ||
           !parse_digest(json_text(asset,"digest"),out->sha))return OFFER_BAD;
        const cJSON *size=cJSON_GetObjectItemCaseSensitive(asset,"size");
        if(!cJSON_IsNumber(size) || !(size->valuedouble>=UPDATE_MIN_ASSET && size->valuedouble<=UPDATE_MAX_ASSET))return OFFER_BAD;
        out->bytes=(uint64_t)size->valuedouble;
        if((double)out->bytes!=size->valuedouble)return OFFER_BAD;
        found=true;
    }
    if(!found)return OFFER_BAD;
    bounded_notes(notes,notes_capacity,json_text(selected,"body"));
    return OFFER_AVAILABLE;
}

static void fail(const char *status)
{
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

static void check_release(void)
{
    Metadata input={0};
    CURL *curl=update_connection(UPDATE_API,false);
    if(!curl){fail(cc_text(CC_TX_COULD_NOT_CONFIGURE_A_SECURE_CONNECTIO_0664));return;}
    struct curl_slist *headers=curl_slist_append(NULL,"Accept: application/vnd.github+json");
    CURLcode rc=CURLE_FAILED_INIT;
    long response=0;
    if(headers && curl_easy_setopt(curl,CURLOPT_HTTPHEADER,headers)==CURLE_OK &&
       curl_easy_setopt(curl,CURLOPT_WRITEFUNCTION,metadata_cb)==CURLE_OK &&
       curl_easy_setopt(curl,CURLOPT_WRITEDATA,&input)==CURLE_OK) {
        rc=curl_easy_perform(curl);
        curl_easy_getinfo(curl,CURLINFO_RESPONSE_CODE,&response);
    }
    curl_easy_cleanup(curl);curl_slist_free_all(headers);
    if(rc!=CURLE_OK || response!=200 || !input.length || memchr(input.data,0,input.length)) {
        free(input.data);
        fail(input.overflow?cc_text(CC_TX_GITHUB_RELEASE_LIST_EXCEEDS_THE_LIMIT_0542):
             (response==403 || response==429)?cc_text(CC_TX_GITHUB_RATE_LIMITED_REQUESTS_TRY_AGAIN_0473):
             cc_text(CC_TX_COULD_NOT_QUERY_GITHUB_OVER_HTTPS_0666));
        return;
    }
    /* cJSON decodes U+0000 into C strings; reject it before ID/name matching. */
    cJSON *doc=strstr(input.data,"\\u0000")?NULL:cJSON_ParseWithOpts(input.data,NULL,true);
    OfferResult result=read_offer(doc,&worker_offer,worker_view.notes,sizeof(worker_view.notes));
    cJSON_Delete(doc);free(input.data);
    if(result==OFFER_BAD) {
        fail(cc_text(CC_TX_WII_U_RELEASE_LACKS_A_PACKAGE_WITH_PUB_0554));
        return;
    }
    if(result==OFFER_CURRENT) {
        worker_view.phase=UPDATE_CURRENT;
        snprintf(worker_view.version,sizeof(worker_view.version),"%s",CREAM_UPDATE_VERSION);
        snprintf(worker_view.status,sizeof(worker_view.status),cc_text(CC_TX_NO_NEWER_STABLE_VERSION_0642));
        return;
    }
    worker_view.phase=UPDATE_AVAILABLE;
    snprintf(worker_view.version,sizeof(worker_view.version),"%s",worker_offer.version);
    snprintf(worker_view.filename,sizeof(worker_view.filename),"%s",worker_offer.name);
    snprintf(worker_view.status,sizeof(worker_view.status),cc_text(CC_TX_VERSION_S_AVAILABLE_U_MIB_1065),worker_offer.version,
        (unsigned)((worker_offer.bytes+1048575)/1048576));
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

static bool make_dir(const char *path)
{
    if(mkdir(path,0777)==0)return true;
    if(errno!=EEXIST)return false;
    struct stat st;
    return probe_path(path,&st)==0 && S_ISDIR(st.st_mode);
}

static bool update_paths(char folder[352],char final[448],const UpdateOffer *update)
{
    if(!*mount_path || snprintf(folder,352,"%s/wiiu",mount_path)>=352 || !make_dir(folder))return false;
    if(snprintf(folder,352,"%s/wiiu/apps",mount_path)>=352 || !make_dir(folder))return false;
    if(snprintf(folder,352,"%s/wiiu/apps/cremacloud",mount_path)>=352 || !make_dir(folder))return false;
    return snprintf(final,448,"%s/%s",folder,update->name)<448;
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
    atomic_store(&worker_progress,(unsigned)(d->bytes*98/d->limit));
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

static void install_release(void)
{
    char folder[352],final[448],temporary[448];
    if(!update_paths(folder,final,&worker_offer)) {
        fail(cc_text(CC_TX_NO_SD_AVAILABLE_OR_COULD_NOT_OPEN_THE_0641));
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
                worker_view.phase=UPDATE_READY;worker_view.progress=100;
                snprintf(worker_view.status,sizeof(worker_view.status),cc_text(CC_TX_THE_DOWNLOADED_VERSION_IS_ALREADY_VERI_0555));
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
                        worker_view.phase=UPDATE_READY;
                        worker_view.progress=100;
                        snprintf(worker_view.status,sizeof(worker_view.status),cc_text(CC_TX_INSTALLED_ALONGSIDE_THE_OLD_COPY_OPEN_0517),worker_offer.name);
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
    if(install_job)install_release();else check_release();
    if(atomic_load(&canceled) && worker_view.phase!=UPDATE_READY) {
        worker_view.phase=install_job?UPDATE_AVAILABLE:UPDATE_IDLE;
        worker_view.progress=0;
        snprintf(worker_view.status,sizeof(worker_view.status),cc_text(CC_TX_OPERATION_CANCELED_0726));
    }
    atomic_store(&finished,true);
    return NULL;
}

static bool launch(bool installing)
{
    if(active)return false;
    install_job=installing;
    atomic_store(&committing,false);atomic_store(&finished,false);atomic_store(&canceled,false);
    atomic_store(&worker_progress,0);
    atomic_store(&worker_phase,installing?UPDATE_DOWNLOADING:UPDATE_CHECKING);
    if(installing){worker_view=view;worker_offer=offer;}
    else{worker_view=(UpdateView){0};worker_offer=(UpdateOffer){0};view=(UpdateView){0};}
    view.phase=installing?UPDATE_DOWNLOADING:UPDATE_CHECKING;view.progress=0;view.status[0]=0;
    pthread_attr_t attrs;
    if(pthread_attr_init(&attrs)==0) {
        if(pthread_attr_setstacksize(&attrs,256*1024)==0)
            active=pthread_create(&thread,&attrs,run,NULL)==0;
        pthread_attr_destroy(&attrs);
    }
    if(!active) {
        view.phase=UPDATE_ERROR;
        snprintf(view.status,sizeof(view.status),cc_text(CC_TX_COULD_NOT_START_UPDATE_MANAGER_0681));
    }
    return active;
}

const UpdateView *update_view(void){return &view;}
bool update_check(void){return launch(false);}
bool update_install(void){return view.phase==UPDATE_AVAILABLE && launch(true);}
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
        active=false;view=worker_view;offer=worker_offer;
        return true;
    }
    UpdatePhase phase=(UpdatePhase)atomic_load(&worker_phase);
    unsigned percent=atomic_load(&worker_progress);
    bool changed=phase!=view.phase || percent!=view.progress;
    view.phase=phase;view.progress=percent;
    return changed;
}

void update_init(const char *mount)
{
    if(active)return;
    view=(UpdateView){0};offer=(UpdateOffer){0};mount_path[0]=0;
    if(mount && strlen(mount)<sizeof(mount_path))snprintf(mount_path,sizeof(mount_path),"%s",mount);
}

void update_shutdown(void)
{
    if(!active)return;
    if(!atomic_load(&committing))atomic_store(&canceled,true);
    pthread_join(thread,NULL);
    active=false;
}
