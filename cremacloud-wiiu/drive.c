#include "file_browser.h"
#include "home_menu.h"
#include "cream_paths.h"
#include "drive.h"
#include "debug_packet.h"
#include "activity_peer.h"
#include "localization.h"
#include "backup_history.h"
#include "cloud_mii.h"
#include "runtime_health.h"
#include "media.h"
#include "archive.h"
#include "saves.h"
#include "send_queue.h"
#include <coreinit/thread.h>
#include <mbedtls/sha256.h>
#include "third_party/cJSON.h"
#include "cloud_trash_policy.h"
#include "cloud_size.h"
#include "third_party/qrcodegen.h"
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>
#include <coreinit/time.h>
#include <curl/curl.h>
#include <dirent.h>
#include <errno.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <stdint.h>
#include <zlib.h>

enum { CODE, TOKEN, UPLOAD, REPLACE_SLOT, LIST, DOWNLOAD, RENAME, TRASH, OPEN_BACKUP, EXPORT, APPLY, RECOVER, RETRY, DISCARD, VERSION_HISTORY, VERSION_COMPARE, MII_LOOKUP, RESTORE_PREFLIGHT, SLOT_CHOICES, LOCAL_ACCOUNT_SCAN, LOCAL_ACCOUNT_APPLY, SCOPED_RECOVERY };
enum { DRIVE_DOWNLOAD_LIMIT = 0x7fffffff };
#define DRIVE_META_NAME ".creamcloud-meta-v1.txt"
#define DRIVE_META_KIND "cc_meta_v1"
#define DRIVE_AVATAR_NAME ".creamcloud-avatar-v3.json"
static DriveView view;
static pthread_t thread;
static atomic_bool done, cancel, transfer_pause_requested, transfer_paused, transfer_can_pause;
static OSTime transfer_started;
static uint64_t drive_elapsed_since(OSTime start){
    OSTime now=OSGetSystemTime();
    return start&&now>start?(uint64_t)OSTicksToMilliseconds(now-start):0;
}
static bool active;
static int action;
static bool setup_auth_owned,setup_auth_ready,setup_auth_discard;
static long http, interval = 5;
static OSTime next_poll, expires, token_expires;
static char refresh_token[2200];
/* Keep the trust store available even when launching the standalone RPX. */
extern unsigned char drive_ca_begin[], drive_ca_end[];
__asm__(".pushsection .rodata.drive_ca,\"a\",@progbits\n"
        ".global drive_ca_begin, drive_ca_end\n"
        "drive_ca_begin:\n"
        ".incbin \"" DRIVE_CA_FILE "\"\n"
        "drive_ca_end:\n"
        ".popsection\n");
static char file_ids[DRIVE_ENTRIES][160], selected_id[160], folder_id[160];
/* Bounded, ID-keyed records: worker writes pending; UI reads only after join. */
static CloudMii mii_cache[16],mii_pending;
static unsigned mii_cursor;
static char mii_job_id[160];
static void read_cloud_mii_record(const char *id,CloudMii *out);
static const CloudMii *known_mii(const char *id) {
    for(size_t i=0;i<sizeof(mii_cache)/sizeof(mii_cache[0]);++i)
        if(mii_cache[i].id[0]&&!strcmp(mii_cache[i].id,id))return &mii_cache[i];
    return NULL;
}

static char received_dir[254], received_media_dir[254], received_index[254];
typedef struct {
    char name[160], key[256], origin[104], channel[24];
    int64_t date;uint64_t elapsed_ms;
    unsigned kind;
} ReceivedEntry;
static ReceivedEntry received[DRIVE_ENTRIES];
static size_t received_count;
static struct {char key[320];int64_t finished;} session_keys[DRIVE_ENTRIES];
static size_t session_keys_n,session_key_next,session_rows[DRIVE_ENTRIES],session_rows_n;
static int64_t session_clock[DRIVE_ENTRIES];
static pthread_mutex_t session_rx_lock=PTHREAD_MUTEX_INITIALIZER;
void drive_note_session_receipt(const char *key,int64_t completed){
    if(!key||!*key||strlen(key)>=sizeof(session_keys[0].key))return;
    pthread_mutex_lock(&session_rx_lock);
    size_t i=0;for(;i<session_keys_n;i++)if(!strcmp(key,session_keys[i].key))break;
    if(i==session_keys_n){if(session_keys_n<DRIVE_ENTRIES)++session_keys_n;else i=session_key_next++%DRIVE_ENTRIES;}
    strcpy(session_keys[i].key,key);session_keys[i].finished=completed;
    pthread_mutex_unlock(&session_rx_lock);drive_invalidate_received();
}
size_t drive_activity_session_count(void){return session_rows_n;}
size_t drive_activity_session_index(size_t ordinal){return ordinal<session_rows_n?session_rows[ordinal]:DRIVE_ENTRIES;}
static bool received_loaded, received_media_open;
static atomic_uint received_revision;
static unsigned indexed_revision;
static char incident[150], remote_source[160], sources[DRIVE_ENTRIES][160];
static char opened_path[600], upload_path[600], slot_source_path[600];
static bool replace_slot_all;
static unsigned remote_kind;
static bool remote_account_online;
static bool trash_confirmed,trash_already,trash_expected_folder; /* Worker result, observed only after join. */
static CloudTrashError trash_preflight_error;
static CloudTrashDiagnostic trash_diagnostic;
static atomic_bool trash_patching;
static bool media_upload, media_ready;
static char completed_receipt[65];
static MediaItem media_batch[64];
static size_t media_total, media_cursor;
static MediaItem failed_media[64];
static size_t failed_media_total, failed_media_cursor;
typedef struct {
    SaveExport game;
    ArchiveProfile profiles[ARCHIVE_PROFILES];
    SaveExport *games;
    size_t count, game_count;
    bool account, all_accounts;
    AccountOnlineChoice account_online;
    const char *network;
} ConsoleUpload;
static ConsoleUpload console_upload;
static bool slot_active,slot_replacing,slot_result_more;
static char slot_scope[65],slot_library_id[160],slot_publish_parent[160];
static CloudSlotTarget slot_target,slot_result[CC_SLOT_LIMIT];
static size_t slot_result_count;
static bool slot_prepare_published;
static char prepare_error[125];
static BackupInfo upload_selection, slot_selection;
static atomic_uint job_percent, media_display_index, item_percent, item_index, item_count;
static atomic_uint job_bytes;
static uint64_t total_bytes, sent_bytes;
static bool file_payload;
static char item_name[104];
static pthread_mutex_t item_lock = PTHREAD_MUTEX_INITIALIZER;
static OSTime last_progress_update;

static void publish_upload(uint64_t current)
{
    if (total_bytes) {
        if (total_bytes <= UINT32_MAX) atomic_store(&job_bytes,(unsigned)total_bytes);
        uint64_t percent = (sent_bytes + current) * 100 / total_bytes;
        unsigned shown = percent >= 100 ? 99 : (unsigned)percent;
        if (shown > atomic_load(&job_percent)) atomic_store(&job_percent, shown);
    }
}

static void begin_item(const char *name)
{
    pthread_mutex_lock(&item_lock);
    snprintf(item_name, sizeof(item_name), "%s", name);
    atomic_store(&item_percent, 0);
    atomic_fetch_add(&item_index, 1);
    pthread_mutex_unlock(&item_lock);
}
static char file_parents[DRIVE_ENTRIES][160], selected_parent[160], new_name[160];
static char upload_slot_name[41], upload_slot_note[241];
static BackupInfo inspected;
static uint64_t inspect_game;
static unsigned history_generation;
static GameBackupScope history_scan_scope,history_open_scope;
static BackupVersion history_open_version;
static RestoreRecoveryReview history_recovery_scan,history_recovery_approved;
static RestoreIncident history_incident_scan;
static bool history_recovery_scan_ready;
static char history_open_digest[65];
bool drive_history_scoped(void){return view.page==DRIVE_HISTORY&&view.history_scope.title!=0;}
void drive_leave_game_history(void){
    if(!view.history_scope.title)return;
    ++history_generation;view.history_scope=(GameBackupScope){0};
    view.history_recovery_ready=view.history_recovery_review=false;view.history_game_name[0]=0;
    if(active&&(action==VERSION_HISTORY||action==OPEN_BACKUP))atomic_store(&cancel,true);
}
static bool history_restore_blocked(const char *mount,RestoreIncident *fresh){
    restore_inspect(mount,fresh);
    if(fresh->pending||fresh->can_retry)return true;
    char retry[420];struct stat st;
    int n=snprintf(retry,sizeof(retry),"%s/creamcloud-restauracion.reintento",mount);
    if(n<=0||(size_t)n>=sizeof(retry)||stat(retry,&st)==0||errno!=ENOENT){
        fresh->pending=true;return true;
    }
    return false;
}
static bool history_version_current(const BackupVersion *v){
    struct stat st;
    return v&&stat(v->path,&st)==0&&S_ISREG(st.st_mode)&&st.st_size>=0&&
        (uint64_t)st.st_size==v->bytes&&(int64_t)st.st_mtime==v->date;
}

static BackupVersion history_versions[DRIVE_ENTRIES];
static size_t history_count; /* private to worker until joined */
static bool history_truncated;
static unsigned history_walk_count;
static RestoreIncident restore_result;
/* Worker snapshots only; the UI's local_copy is updated after join. */
static LocalCopyView local_copy;
static LocalCopyAccount local_copy_scan[LOCAL_COPY_ACCOUNTS];
static SaveExport local_copy_game;
static size_t local_copy_count;
static LocalCopyPlan local_copy_plan;
static bool local_copy_ok;
const LocalCopyView *drive_local_copy_view(void){return &local_copy;}

static RestoreMap maps[BACKUP_PROFILES];
static size_t map_count;
static bool clone_all, manual_storage, restore_ok;
static unsigned comparison_same;
/* ACP/USB inspection runs on the worker; A cannot confirm before join. */
static struct {
    uint64_t title, free_bytes;
    bool usb, automatic, history;
    uint32_t missing;
    CcTextId error;
    RestorePreview previews[BACKUP_PROFILES];
    char source_date[11];
} preflight;
static void run_restore_preflight(void);
static int failed = -1;
static unsigned failure_sequence, failure_ticket, issue_ticket, retrying_ticket, resolved_ticket;
static struct {
    char name[160], id[160], parent[160], upload[600], source[600], rename[160], origin[160];
    char slot_name[41], note[241];
    BackupInfo upload_profiles, slot_profiles;
    ConsoleUpload console;
    unsigned kind;
    bool all, media, account_online;
} failed_request;
static cJSON *remote_entries;
static int cached_library=-1;
static char cached_folder_id[160];
static bool remote_more;
static struct { char id[160], name[160]; } folders[32];
static size_t folder_depth;
static char reselect_on_up[160];
static int pending_page = -1, pending_library = -1;
static bool pending_cloud_back;
static unsigned cloud_library;
unsigned drive_cloud_library(void) { return pending_library >= 0 ? (unsigned)pending_library : cloud_library; }
const uint8_t *drive_cloud_mii(size_t index,unsigned side) {
    if(view.page!=DRIVE_CLOUD||cloud_library!=DRIVE_LIB_ACCOUNTS||folder_depth||index>=view.count)
        return NULL;
    const CloudMii *entry=known_mii(file_ids[index]);
    return cloud_mii_picture(entry,side);
}
bool drive_cloud_account_pack(size_t index)
{
    if(view.page!=DRIVE_CLOUD||cloud_library!=DRIVE_LIB_ACCOUNTS||folder_depth||index>=view.count)return false;
    const CloudMii *entry=known_mii(file_ids[index]);
    return entry&&entry->all_with_saves;
}

bool drive_cloud_media(void) { return cloud_library == DRIVE_LIB_MEDIA; }
static const char *const library_names[] = {"Saves", "Multimedia", "Cuentas", "Debug"};
static char library_ids[DRIVE_LIB_COUNT][160];
static atomic_bool new_receipt;
static pthread_mutex_t receipt_lock = PTHREAD_MUTEX_INITIALIZER;
static size_t downloaded;
static char mount_path[192], client[180], secret[180], device[500], access_token[2200], filename[160];
static struct {
    char body[65536], location[2048];
    size_t size;
    bool truncated,date_valid;
    int64_t utc_date;
    /* Pointer to an allowlisted constant, not a captured header. */
    const char *auth_reason;
} response;
static CURLcode result;

#include "drive_timezone.inc"

const DriveView *drive_view(void) { return &view; }
bool drive_cloud_loading(void) { return active && (action == LIST || pending_library >= 0); }

static bool field(const char *json, const char *key, char *out, size_t cap)
{
    char pattern[48];
    snprintf(pattern,sizeof(pattern),"\"%s\"",key);
    const char *p = strstr(json, pattern);
    if (!p || !(p = strchr(p + strlen(pattern), ':'))) return false;
    do {++p;} while (*p == ' ' || *p == '\r' || *p == '\n' || *p == '\t');
    if (*p++ != '"') return false;
    size_t n = strcspn(p, "\"\\\r\n");
    if (!n || n >= cap || p[n] != '"') return false;
    memcpy(out,p,n);
    out[n]=0;
    return true;
}

static long number(const char *key, long fallback)
{
    const char *p=strstr(response.body,key);
    if (!p || !(p=strchr(p,':'))) return fallback;
    long n=strtol(p+1,NULL,10);
    return n>0 && n<=3600?n:fallback;
}

static size_t body(char *data,size_t size,size_t count,void *unused)
{
    (void)unused;
    size_t bytes=size*count;
    if (bytes >= sizeof(response.body)-response.size) {response.truncated=true;return 0;}
    memcpy(response.body+response.size,data,bytes);
    response.size+=bytes;
    response.body[response.size]=0;
    return bytes;
}

static size_t headers(char *data,size_t size,size_t count,void *unused)
{
    (void)unused;
    size_t n=size*count;
    if(n>=5&&!strncasecmp(data,"HTTP/",5))response.date_valid=false;
    else if(n>5&&!strncasecmp(data,"Date:",5)){
        size_t pos=5;while(pos<n&&(data[pos]==' '||data[pos]=='\t'))++pos;
        response.date_valid=cloud_http_date(data+pos,n-pos,&response.utc_date);
    }
    if(action==TRASH){
        /* Reset intermediate challenges on a fresh HTTP status line. */
        if(n>=5&&!strncasecmp(data,"HTTP/",5)){
            response.auth_reason=NULL;
            /* A proxy/auth handshake may precede the actual HTTP response.
               Do not concatenate earlier response bodies with the final JSON. */
            response.size=0;response.body[0]=0;response.truncated=false;
        }
        else if(n>17&&!strncasecmp(data,"WWW-Authenticate:",17)){
            const char *reason=cloud_trash_auth_reason(data+17,n-17);
            if(*reason)response.auth_reason=reason;
        }
    }
    if (n>10 && !strncasecmp(data,"Location:",9)) {
        size_t a=9,b=n;
        while(a<b && data[a]==' ') ++a;
        while(b>a && (data[b-1]=='\r'||data[b-1]=='\n'||data[b-1]==' ')) --b;
        if (b-a<sizeof(response.location)) {
            memcpy(response.location,data+a,b-a);
            response.location[b-a]=0;
        }
    }
    return n;
}

static int progress(void *unused,curl_off_t a,curl_off_t b,curl_off_t c,curl_off_t d)
{
    (void)unused;
    if (action == UPLOAD || action == REPLACE_SLOT || action == DOWNLOAD) {
        if (action == DOWNLOAD && a > 0) {
            if (a <= UINT32_MAX) atomic_store(&job_bytes,(unsigned)a);
            atomic_store(&job_percent,b >= a ? 99 : (unsigned)((uint64_t)b*100/a));
        } else if (file_payload && c > 0 && d >= 0) {
            uint64_t moved = d > c ? (uint64_t)c : (uint64_t)d;
            atomic_store(&item_percent, moved >= (uint64_t)c ? 99 : (unsigned)(moved*100/c));
            publish_upload(moved);
        }
    }
    return atomic_load(&cancel);
}

static CURL *connection(const char *url)
{
    memset(&response,0,sizeof(response));
    CURL *curl=curl_easy_init();
    if (!curl) return NULL;
    curl_easy_setopt(curl,CURLOPT_URL,url);
    struct curl_blob trust = {drive_ca_begin,
                              (size_t)((uintptr_t)drive_ca_end - (uintptr_t)drive_ca_begin),
                              CURL_BLOB_NOCOPY};
    if (curl_easy_setopt(curl,CURLOPT_CAINFO_BLOB,&trust) != CURLE_OK) {
        curl_easy_cleanup(curl);
        return NULL;
    }
    curl_easy_setopt(curl,CURLOPT_NOSIGNAL,1L);
    curl_easy_setopt(curl,CURLOPT_WRITEFUNCTION,body);
    curl_easy_setopt(curl,CURLOPT_HEADERFUNCTION,headers);
    if(action==TRASH){
        /* Ask libcurl to decode only supported encodings and preserve Drive's
           error body; no HTTP error should be converted into an empty reply. */
        curl_easy_setopt(curl,CURLOPT_ACCEPT_ENCODING,"");
        curl_easy_setopt(curl,CURLOPT_FAILONERROR,0L);
    }
    curl_easy_setopt(curl,CURLOPT_CONNECTTIMEOUT,12L);
    curl_easy_setopt(curl,CURLOPT_LOW_SPEED_LIMIT,64L);
    curl_easy_setopt(curl,CURLOPT_LOW_SPEED_TIME,30L);
    curl_easy_setopt(curl,CURLOPT_NOPROGRESS,0L);
    curl_easy_setopt(curl,CURLOPT_XFERINFOFUNCTION,progress);
    return curl;
}

static void perform(CURL *curl)
{
    http=0;
    /* Only file I/O requests can be paused; metadata and commit requests
       retain their original semantics. Curl handle stays on the worker. */
    const bool pausable=(file_payload&&(action==UPLOAD||action==REPLACE_SLOT))||action==DOWNLOAD;
    if(!pausable){
        result=curl_easy_perform(curl);curl_easy_getinfo(curl,CURLINFO_RESPONSE_CODE,&http);
        if(result==CURLE_OK&&http>=200&&http<=599&&response.date_valid)drive_clock_observe(response.utc_date);
        return;
    }
    result=CURLE_FAILED_INIT;
    CURLM *multi=curl_multi_init();
    if(multi && curl_multi_add_handle(multi,curl)==CURLM_OK){
        atomic_store(&transfer_can_pause,true);
        int running=1;
        while(running && !atomic_load(&cancel)){
            const bool want=atomic_load(&transfer_pause_requested);
            if(want!=atomic_load(&transfer_paused)){
                if(curl_easy_pause(curl,want?CURLPAUSE_ALL:CURLPAUSE_CONT)!=CURLE_OK)break;
                atomic_store(&transfer_paused,want);
            }
            if(want){OSSleepTicks(OSMillisecondsToTicks(32));continue;}
            if(curl_multi_perform(multi,&running)!=CURLM_OK)break;
            if(running){int ready=0;if(curl_multi_wait(multi,NULL,0,32,&ready)!=CURLM_OK)break;
                if(!ready)OSSleepTicks(OSMillisecondsToTicks(8));}
        }
        int left; CURLMsg *msg;
        while((msg=curl_multi_info_read(multi,&left)))
            if(msg->msg==CURLMSG_DONE)result=msg->data.result;
        if(atomic_load(&cancel)&&result!=CURLE_OK)result=CURLE_ABORTED_BY_CALLBACK;
        curl_multi_remove_handle(multi,curl);
    }
    if(multi)curl_multi_cleanup(multi);
    atomic_store(&transfer_can_pause,false);
    atomic_store(&transfer_paused,false);
    atomic_store(&transfer_pause_requested,false);
    curl_easy_getinfo(curl,CURLINFO_RESPONSE_CODE,&http);
    if(result==CURLE_OK&&http>=200&&http<=599&&response.date_valid)drive_clock_observe(response.utc_date);
}

static const char *string(const cJSON *object, const char *key)
{
    const cJSON *field = cJSON_GetObjectItemCaseSensitive(object, key);
    return cJSON_IsString(field) ? field->valuestring : "";
}

#include "drive_profile.inc"

static bool safe_id(const char *id)
{
    return *id && strspn(id, "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789_-") == strlen(id);
}

static bool zip_name(const char *name)
{
    size_t n = strlen(name);
    return *name != '.' && n > 4 && n < sizeof(view.files[0]) &&
           !strpbrk(name, "/\\:\r\n") && !strcasecmp(name+n-4, ".zip");
}

static struct curl_slist *authorization(void)
{
    char auth[2250];
    snprintf(auth, sizeof(auth), "Authorization: Bearer %s", access_token);
    return curl_slist_append(NULL, auth);
}

static bool ok(void) { return result == CURLE_OK && http >= 200 && http < 300; }

static bool request_method(const char *url, const char *data, const char *method)
{
    CURL *curl = connection(url);
    if (!curl) { result = CURLE_FAILED_INIT;http=0;return false; }
    struct curl_slist *list = authorization();
    if(!list){result=CURLE_OUT_OF_MEMORY;http=0;curl_easy_cleanup(curl);return false;}
    if(action==TRASH){
        struct curl_slist *json=curl_slist_append(list,"Accept: application/json");
        if(!json){result=CURLE_OUT_OF_MEMORY;goto unusable;}
        list=json;
    }
    if (data) {
        struct curl_slist *json=curl_slist_append(list,"Content-Type: application/json");
        if(!json){result=CURLE_OUT_OF_MEMORY;goto unusable;}
        list=json;
        if((result=curl_easy_setopt(curl,CURLOPT_POSTFIELDS,data))!=CURLE_OK||
           (result=curl_easy_setopt(curl,CURLOPT_POSTFIELDSIZE,(long)strlen(data)))!=CURLE_OK)goto unusable;
    } else if(action==TRASH) {
        if((result=curl_easy_setopt(curl,CURLOPT_HTTPGET,1L))!=CURLE_OK)goto unusable;
    }
    /* Fail closed: a failed method setter must not turn PATCH into a POST. */
    if(method&&(result=curl_easy_setopt(curl,CURLOPT_CUSTOMREQUEST,method))!=CURLE_OK)goto unusable;
    if((result=curl_easy_setopt(curl,CURLOPT_HTTPHEADER,list))!=CURLE_OK)goto unusable;
    perform(curl);
    curl_slist_free_all(list);curl_easy_cleanup(curl);return ok();
unusable:
    http=0;curl_slist_free_all(list);curl_easy_cleanup(curl);return false;
}

static bool request_json(const char *url, const char *data)
{
    return request_method(url, data, NULL);
}

#include "drive_cloud_size.inc"

static bool lookup_cloud_root(void)
{
    if (*folder_id) return true;
    if (!request_json("https://www.googleapis.com/drive/v3/files"
        "?q=%27root%27%20in%20parents%20and%20trashed%3Dfalse%20and%20"
        "name%3D%27CreamCloud%27%20and%20mimeType%3D%27application%2Fvnd.google-apps.folder%27"
        "&fields=files(id)&orderBy=createdTime&pageSize=1", NULL)) return false;
    cJSON *root = cJSON_Parse(response.body);
    if (!root) { result = CURLE_WEIRD_SERVER_REPLY; return false; }
    const cJSON *files=cJSON_GetObjectItemCaseSensitive(root,"files");
    bool valid=cJSON_IsArray(files);
    const char *id=string(cJSON_GetArrayItem(files,0),"id");
    if(safe_id(id) && strlen(id)<sizeof(folder_id))strcpy(folder_id,id);
    cJSON_Delete(root);
    if(!valid)result=CURLE_WEIRD_SERVER_REPLY;
    return valid;
}

static bool find_folder(void)
{
    if(!lookup_cloud_root())return false;
    if(*folder_id)return true;
    if (!request_json("https://www.googleapis.com/drive/v3/files?fields=id",
        "{\"name\":\"CreamCloud\",\"mimeType\":\"application/vnd.google-apps.folder\"}")) return false;
    cJSON *root=cJSON_Parse(response.body);
    const char *id=string(root,"id");
    if (safe_id(id) && strlen(id) < sizeof(folder_id)) strcpy(folder_id, id);
    cJSON_Delete(root);
    if (!*folder_id) result = CURLE_WEIRD_SERVER_REPLY;
    return *folder_id != 0;
}

static cJSON *children(const char *parent, bool folders);

static bool ensure_folder(const char *parent, const char *name, char id[160]);

static bool lookup_cloud_library(char id[160])
{
    if(*id)return true;
    if(!lookup_cloud_root())return false;
    if(!*folder_id)return true;
    /* Fetch only the requested child; unrelated folders cannot push Cuentas
       off the response page (or make the listing exceed the fixed buffer). */
    char url[600];
    snprintf(url,sizeof(url),"https://www.googleapis.com/drive/v3/files"
        "?q=%%27%s%%27%%20in%%20parents%%20and%%20trashed%%3Dfalse%%20and%%20"
        "name%%3D%%27%s%%27%%20and%%20mimeType%%3D%%27application%%2Fvnd.google-apps.folder%%27"
        "&fields=files(id)&orderBy=createdTime&pageSize=1",folder_id,library_names[cloud_library]);
    if(!request_json(url,NULL))return false;
    cJSON *doc=cJSON_Parse(response.body);
    const cJSON *files=cJSON_GetObjectItemCaseSensitive(doc,"files");
    const bool valid=cJSON_IsArray(files);
    const char *value=string(cJSON_GetArrayItem(files,0),"id");
    if(safe_id(value) && strlen(value)<160)strcpy(id,value);
    cJSON_Delete(doc);
    if(!valid)result=CURLE_WEIRD_SERVER_REPLY;
    return valid; /* A missing folder is an empty library, not a write. */
}

static void list_drive(void)
{
    cJSON_Delete(remote_entries);
    remote_entries = cJSON_CreateArray();
    remote_more = false;
    if (!remote_entries) { result = CURLE_OUT_OF_MEMORY; return; }
    char *library = library_ids[cloud_library];
    if(!folder_depth && (!lookup_cloud_library(library) || !*library))return;
    const char *parent = folder_depth ? folders[folder_depth - 1].id : library;
    char token[2048] = "";
    do {
        char *encoded = *token ? curl_easy_escape(NULL, token, 0) : NULL;
        if (*token && !encoded) { result = CURLE_OUT_OF_MEMORY; return; }
        char url[7000];
        snprintf(url, sizeof(url), "https://www.googleapis.com/drive/v3/files"
            "?q=%%27%s%%27%%20in%%20parents%%20and%%20trashed%%3Dfalse"
            "&fields=nextPageToken,files(id,name,size,mimeType,parents,createdTime,modifiedTime,description,appProperties)"
            "&orderBy=folder,name_natural&pageSize=64%s%s", parent,
            encoded ? "&pageToken=" : "", encoded ? encoded : "");
        curl_free(encoded);
        request_json(url, NULL);
        if (!ok()) {
            if (http == 404 && !folder_depth) library[0] = 0;
            return;
        }
        cJSON *root = cJSON_Parse(response.body);
        cJSON *files = cJSON_GetObjectItemCaseSensitive(root, "files");
        const char *next = string(root, "nextPageToken");
        if (!cJSON_IsArray(files) || strlen(next) >= sizeof(token) || (*token && !strcmp(token, next))) {
            cJSON_Delete(root);
            result = CURLE_WEIRD_SERVER_REPLY;
            return;
        }
        strcpy(token, next);
        int used = cJSON_GetArraySize(remote_entries);
        while (files->child && used < DRIVE_ENTRIES) {
            cJSON_AddItemToArray(remote_entries, cJSON_DetachItemViaPointer(files, files->child));
            ++used;
        }
        remote_more = files->child || (*token && used == DRIVE_ENTRIES);
        cJSON_Delete(root);
    } while (*token && !remote_more && !atomic_load(&cancel));

}

static void set_download_space_limit(CURL *curl)
{
    uint64_t free_bytes;
    if (sd_free_space(mount_path, &free_bytes)) {
        curl_off_t budget = free_bytes > 65536 ? (curl_off_t)(free_bytes-65536) : 1;
        curl_easy_setopt(curl, CURLOPT_MAXFILESIZE_LARGE, budget);
    }
}

static size_t write_download(char *data, size_t size, size_t count, void *target)
{
    size_t bytes = size * count;
    if (bytes > DRIVE_DOWNLOAD_LIMIT - downloaded) return 0;
    size_t written = fwrite(data, 1, bytes, target);
    downloaded += written;
    return written;
}

static bool digest_zip(const char *path, char digest[65])
{
    FILE *file = fopen(path, "rb");
    if (!file) return false;
    mbedtls_sha256_context state;
    mbedtls_sha256_init(&state);
    unsigned char bytes[4096], hash[32];
    size_t n;
    bool ok = mbedtls_sha256_starts_ret(&state, 0) == 0;
    while (ok && (n = fread(bytes, 1, sizeof(bytes), file)))
        ok = !atomic_load(&cancel) && mbedtls_sha256_update_ret(&state, bytes, n) == 0;
    ok = ok && !ferror(file) && mbedtls_sha256_finish_ret(&state, hash) == 0;
    fclose(file);
    mbedtls_sha256_free(&state);
    if (ok) for (size_t i = 0; i < sizeof(hash); ++i) snprintf(digest + i*2, 3, "%02x", hash[i]);
    return ok;
}

static bool save_receipt(const char *path, const char *name, const char *digest, const char *source,uint64_t elapsed_ms)
{
    char folder[360], target[540], meta[400];
    snprintf(folder, sizeof(folder), "%s/%s", received_dir, digest);
    struct stat transfer_stat;uint64_t bytes=stat(path,&transfer_stat)==0 && transfer_stat.st_size>0?(uint64_t)transfer_stat.st_size:0;
    pthread_mutex_lock(&receipt_lock);
    mkdir(folder, 0777);
    DIR *dir = opendir(folder);
    bool ok = dir != NULL, exists = false;
    if (dir) {
        struct dirent *item;
        while ((item = readdir(dir))) exists |= zip_name(item->d_name);
        closedir(dir);
    }
    if (exists) remove(path);
    else if (ok) {
        snprintf(meta, sizeof(meta), "%s/origen.txt", folder);
        FILE *receipt = fopen(meta, "w");
        ok = receipt && fprintf(receipt,"%.*s\nelapsed_ms=%llu\n",(int)strcspn(source,"\r\n"),source,(unsigned long long)elapsed_ms)>=0;
        if (receipt && fclose(receipt) != 0) ok = false;
        snprintf(target, sizeof(target), "%s/%s", folder, name);
        if (ok) {
            drive_invalidate_received();
            ok = rename(path, target) == 0;
            drive_invalidate_received();
        }
    }
    pthread_mutex_unlock(&receipt_lock);
    if(ok){drive_note_session_receipt(digest,(int64_t)time(NULL));
        media_record_received_backup(name,source,strstr(source,"Red local")?"LAN":"Google Drive",bytes,elapsed_ms);}
    return ok;
}

static void download(void)
{
    if (!safe_id(selected_id) || !zip_name(filename) || !*received_dir) {
        result = CURLE_BAD_FUNCTION_ARGUMENT;
        return;
    }
    char temporary[520], url[300];
    mkdir(received_dir, 0777);
    snprintf(temporary, sizeof(temporary), "%s/.download.part", received_dir);
    FILE *file = fopen(temporary, "wb");
    if (!file) { result = CURLE_WRITE_ERROR; return; }
    snprintf(url, sizeof(url), "https://www.googleapis.com/drive/v3/files/%s?alt=media", selected_id);
    CURL *curl = connection(url);
    if (curl) {
        struct curl_slist *list = authorization();
        downloaded = 0;
        curl_easy_setopt(curl, CURLOPT_HTTPHEADER, list);
        set_download_space_limit(curl);
        curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, write_download);
        curl_easy_setopt(curl, CURLOPT_WRITEDATA, file);
        perform(curl);
        curl_slist_free_all(list);
        curl_easy_cleanup(curl);
    }
    if (fclose(file) != 0 && ok()) result = CURLE_WRITE_ERROR;
    if (ok()) {
        char digest[65], origin[100];
        BackupInfo verified;
        bool valid = backup_read(temporary,&verified,NULL,NULL);
        snprintf(origin,sizeof(origin),"%.60s · Google Drive%s",
                 remote_source[0] ? remote_source : "Cuenta de Drive",
                 valid ? "" : " · ZIP sin validar");
        if (!downloaded || !digest_zip(temporary,digest)) result = CURLE_WEIRD_SERVER_REPLY;
        else if (!save_receipt(temporary,filename,digest,origin,drive_elapsed_since(transfer_started))) result = CURLE_WRITE_ERROR;
        else if(valid) {
            char stored[600];
            int n=snprintf(stored,sizeof(stored),"%s/%s/%s",received_dir,digest,filename);
            if(n>0 && (size_t)n<sizeof(stored))media_publish_received_backup(stored,filename,origin,"Google Drive");
        }
    }
    if (!ok()) remove(temporary);
}

static cJSON *children(const char *parent, bool folders)
{
    if (!safe_id(parent)) return NULL;
    char url[580];
    snprintf(url, sizeof(url), "https://www.googleapis.com/drive/v3/files"
             "?q=%%27%s%%27%%20in%%20parents%%20and%%20trashed%%3Dfalse%s"
             "&fields=files(id,name,mimeType,size),nextPageToken&pageSize=1000", parent,
             folders ? "%20and%20mimeType%3D%27application%2Fvnd.google-apps.folder%27" : "");
    if (!request_json(url, NULL)) return NULL;
    cJSON *doc = cJSON_Parse(response.body);
    if (!cJSON_IsArray(cJSON_GetObjectItemCaseSensitive(doc, "files")) || *string(doc, "nextPageToken")) {
        result = CURLE_WEIRD_SERVER_REPLY;
        cJSON_Delete(doc);
        return NULL;
    }
    return doc;
}

static bool same_name(const char *a, const char *b)
{
    while (*a == ' ') ++a;
    while (*b == ' ') ++b;
    size_t m = strlen(a), n = strlen(b);
    while (m && a[m-1] == ' ') --m;
    while (n && b[n-1] == ' ') --n;
    return m == n && !strncasecmp(a,b,m);
}

static bool taken(const cJSON *doc, const char *name, const char *except)
{
    const cJSON *entry;
    cJSON_ArrayForEach(entry, cJSON_GetObjectItemCaseSensitive(doc, "files")) {
        if (strcmp(string(entry, "id"),except) && same_name(string(entry,"name"),name)) return true;
    }
    return false;
}

static bool default_slot(const char *parent, char name[160])
{
    cJSON *doc = children(parent, false);
    if (!doc) return false;
    for (unsigned i = 1; i <= 1001; ++i) {
        snprintf(name, 160, "Slot %u.zip", i);
        char folder_name[160];
        snprintf(folder_name, sizeof(folder_name), "Slot %u", i);
        if (!taken(doc, name, "") && !taken(doc, folder_name, "")) { cJSON_Delete(doc); return true; }
    }
    cJSON_Delete(doc);
    result = CURLE_REMOTE_FILE_EXISTS;
    return false;
}

/* Read only the selected item in its verified parent, after explicit confirmation.
 * Never escalate OAuth scopes or change sharing. A blocked capability means
 * no PATCH is sent, and an ambiguous PATCH is never retried. */
static void trash_capture(CloudTrashStage stage)
{
    trash_diagnostic=cloud_trash_diagnostic(stage,http,response.body,response.size,
                                            response.truncated,response.auth_reason);
}

static cJSON *trash_parse_response(void)
{
    if(response.truncated||memchr(response.body,0,response.size))return NULL;
    return cJSON_ParseWithLengthOpts(response.body,response.size+1,NULL,1);
}

static void trash_file(void)
{
    trash_diagnostic=(CloudTrashDiagnostic){.stage=CLOUD_TRASH_STAGE_METADATA};
    if(!safe_id(selected_id)||!safe_id(selected_parent)){
        result=CURLE_BAD_FUNCTION_ARGUMENT;http=0;trash_preflight_error=CLOUD_TRASH_ERROR_CHANGED;return;
    }
    char url[560];
    snprintf(url,sizeof(url),"https://www.googleapis.com/drive/v3/files/%s"
        "?supportsAllDrives=true&fields=id%%2Cparents%%2CmimeType%%2Ctrashed%%2CownedByMe%%2CdriveId%%2CisAppAuthorized%%2Ccapabilities%%28canTrash%%29",selected_id);
    http=0; /* A failed curl initialization must not inherit token-refresh status. */
    const bool checked=request_method(url,NULL,NULL);
    trash_capture(CLOUD_TRASH_STAGE_METADATA);
    if(!checked)return;
    cJSON *item=trash_parse_response();
    trash_preflight_error=cloud_trash_preflight(item,selected_id,selected_parent,trash_expected_folder,&trash_already);
    cJSON_Delete(item);
    if(trash_preflight_error!=CLOUD_TRASH_ERROR_NONE)return;
    if(trash_already){trash_confirmed=true;return;}
    if(atomic_load(&cancel)){result=CURLE_ABORTED_BY_CALLBACK;return;}
    snprintf(url,sizeof(url),"https://www.googleapis.com/drive/v3/files/%s"
        "?supportsAllDrives=true&fields=id%%2Ctrashed",selected_id);
    atomic_store(&trash_patching,true);
    http=0; /* Do not mistake the GET receipt for a PATCH response. */
    const bool accepted=request_method(url,"{\"trashed\":true}","PATCH");
    trash_capture(CLOUD_TRASH_STAGE_PATCH);
    if(accepted){
        item=trash_parse_response();
        trash_confirmed=cloud_trash_receipt(item,selected_id);
        cJSON_Delete(item);
    }
    if(trash_confirmed)return;
    if(http<200||http>=300)return; /* Includes 403: never retry/override a refusal. */
    /* A 2xx with an incomplete/absent receipt may have changed the state.
     * Re-read precisely this ID once; this is not a second mutation. */
    trash_preflight_error=CLOUD_TRASH_ERROR_UNCONFIRMED;
    if(atomic_load(&cancel))return;
    http=0;
    const bool verified=request_method(url,NULL,NULL);
    trash_capture(CLOUD_TRASH_STAGE_RECEIPT);
    if(verified){
        item=trash_parse_response();
        trash_confirmed=cloud_trash_receipt(item,selected_id);
        cJSON_Delete(item);
        if(trash_confirmed)trash_preflight_error=CLOUD_TRASH_ERROR_NONE;
    }
}

static void mutate_file(void)
{
    if(action==TRASH){trash_file();return;}
    if (!safe_id(selected_id)) { result = CURLE_BAD_FUNCTION_ARGUMENT; return; }
    if (action == RENAME) {
        cJSON *entries = children(selected_parent, false);
        if (!entries) return;
        bool duplicate = taken(entries, new_name, selected_id);
        cJSON_Delete(entries);
        if (duplicate) { result = CURLE_REMOTE_FILE_EXISTS; return; }
    }
    cJSON *data = cJSON_CreateObject();
    bool built=data&&cJSON_AddStringToObject(data,"name",new_name)!=NULL;
    char *body=built?cJSON_PrintUnformatted(data):NULL;
    cJSON_Delete(data);
    if(!body){result=CURLE_OUT_OF_MEMORY;http=0;return;}
    char url[330];
    snprintf(url,sizeof(url),"https://www.googleapis.com/drive/v3/files/%s?fields=id",selected_id);
    request_method(url,body,"PATCH");
    cJSON_free(body);
}

static bool upload_session(const char *url)
{
    const char *hosts[] = {"https://www.googleapis.com/", "https://upload.googleapis.com/"};
    for (size_t i = 0; i < sizeof(hosts)/sizeof(hosts[0]); ++i)
        if (!strncmp(url, hosts[i], strlen(hosts[i]))) return true;
    return false;
}

static void cloud_iso_now(char label[28]);

static void upload_blob(const char *path, const char *display, const char *parent, const char *id, const char *mime)
{
    FILE *file=fopen(path,"rb");
    if (!file) {result=CURLE_READ_ERROR;return;}
    if (fseek(file,0,SEEK_END)!=0) {fclose(file);result=CURLE_READ_ERROR;return;}
    long size=ftell(file);
    if (size<0 || fseek(file,0,SEEK_SET)!=0) {fclose(file);result=CURLE_READ_ERROR;return;}
    begin_item(((!strcmp(display,DRIVE_META_NAME)||!strcmp(display,DRIVE_AVATAR_NAME)) && !strcmp(mime,"text/plain")) ?
               "Guardando detalles" : (display[0] ? display : filename));
    if (!atomic_load(&item_count)) {
        atomic_store(&item_count, 1);
        total_bytes = (uint64_t)size;
    }
    char endpoint[320];
    snprintf(endpoint,sizeof(endpoint),"https://www.googleapis.com/upload/drive/v3/files%s%s?uploadType=resumable&fields=id%s",
             id ? "/" : "",id ? id : "",slot_active?",size":"");
    CURL *curl=connection(endpoint);
    if(!curl) {fclose(file);result=CURLE_FAILED_INIT;return;}
    char auth[2250], length[80], content_range[90], metadata[1300], content_type[120], upload_type[120];
    snprintf(auth,sizeof(auth),"Authorization: Bearer %s",access_token);
    snprintf(length,sizeof(length),"X-Upload-Content-Length: %ld",size);
    snprintf(content_range,sizeof(content_range),"Content-Range: bytes 0-%ld/%ld",size-1,size);
    snprintf(content_type,sizeof(content_type),"Content-Type: %s",mime);
    snprintf(upload_type,sizeof(upload_type),"X-Upload-Content-Type: %s",mime);
    size_t n=0;
    memcpy(metadata,"{\"name\":\"",9); n=9;
    for(const unsigned char *p=(const unsigned char *)display;*p && n+4<sizeof(metadata);++p) {
        if(*p<32) continue;
        if(*p=='"' || *p=='\\') metadata[n++]='\\';
        metadata[n++]=*p;
    }
    char properties[280],stamp[28];cloud_iso_now(stamp);
    if(!strcasecmp(display,DRIVE_META_NAME) && !strcmp(mime,"text/plain"))
        snprintf(properties,sizeof(properties),"{\"kind\":\"" DRIVE_META_KIND "\"}");
    else if(id)snprintf(properties,sizeof(properties),
        "{\"updatedFrom\":\"Wii U\",\"updatedAt\":\"%s\",\"sizeBytes\":\"%ld\"}",stamp,size);
    else snprintf(properties,sizeof(properties),
        "{\"uploadedFrom\":\"Wii U\",\"uploadedAt\":\"%s\",\"sizeBytes\":\"%ld\"}",stamp,size);
    snprintf(metadata+n, sizeof(metadata)-n,
             "\",\"mimeType\":\"%s\",\"parents\":[\"%s\"],"
             "\"appProperties\":%s}",mime,parent,properties);
    if (size == 0 && !id) {
        curl_easy_cleanup(curl);
        fclose(file);
        cJSON *object = cJSON_Parse(metadata);
        if (!object) { result = CURLE_WEIRD_SERVER_REPLY; return; }
        cJSON_DeleteItemFromObject(object,"mimeType");
        char *json = cJSON_PrintUnformatted(object);
        cJSON_Delete(object);
        if (!json) { result = CURLE_OUT_OF_MEMORY; return; }
        char body[1500];
        int bytes = snprintf(body,sizeof(body),"--CreamCloudEmpty\r\nContent-Type: application/json; charset=UTF-8\r\n\r\n%s"
                             "\r\n--CreamCloudEmpty\r\nContent-Type: %s\r\n\r\n\r\n--CreamCloudEmpty--\r\n",json,mime);
        cJSON_free(json);
        if (bytes < 0 || (size_t)bytes >= sizeof(body)) { result = CURLE_BAD_FUNCTION_ARGUMENT; return; }
        curl = connection(slot_active?"https://www.googleapis.com/upload/drive/v3/files?uploadType=multipart&fields=id,size":"https://www.googleapis.com/upload/drive/v3/files?uploadType=multipart&fields=id");
        if (!curl) { result = CURLE_FAILED_INIT; return; }
        struct curl_slist *headers = authorization();
        headers = curl_slist_append(headers, "Content-Type: multipart/related; boundary=CreamCloudEmpty");
        curl_easy_setopt(curl,CURLOPT_HTTPHEADER,headers);
        curl_easy_setopt(curl,CURLOPT_POSTFIELDS,body);
        curl_easy_setopt(curl,CURLOPT_POSTFIELDSIZE,(long)bytes);
        perform(curl);
        curl_slist_free_all(headers);
        curl_easy_cleanup(curl);
        if(ok()&&slot_active){cJSON *receipt=cJSON_Parse(response.body);bool valid=cc_slot_upload_receipt(receipt,0);cJSON_Delete(receipt);if(!valid)result=CURLE_WEIRD_SERVER_REPLY;}
        if (ok()) atomic_store(&item_percent, 100);
        return;
    }
    struct curl_slist *list=NULL;
    list=curl_slist_append(list,auth);
    list=curl_slist_append(list,"Content-Type: application/json");
    list=curl_slist_append(list,upload_type);
    list=curl_slist_append(list,length);
    curl_easy_setopt(curl,CURLOPT_HTTPHEADER,list);
    if (id) {
        curl_easy_setopt(curl,CURLOPT_CUSTOMREQUEST,"PATCH");
        curl_easy_setopt(curl,CURLOPT_POSTFIELDS,"{}");
    } else curl_easy_setopt(curl,CURLOPT_POSTFIELDS,metadata);
    perform(curl);
    char session[2048];
    snprintf(session,sizeof(session),"%s",response.location);
    curl_slist_free_all(list);curl_easy_cleanup(curl);
    if(result==CURLE_OK && http>=200 && http<300 &&
       upload_session(session)) {
        curl=connection(session);
        if(curl) {
            list=NULL;
            list=curl_slist_append(list,auth);
            list=curl_slist_append(list,content_type);
            if (size) list=curl_slist_append(list,content_range);
            curl_easy_setopt(curl,CURLOPT_HTTPHEADER,list);
            curl_easy_setopt(curl,CURLOPT_UPLOAD,1L);
            curl_easy_setopt(curl,CURLOPT_READDATA,file);
            curl_easy_setopt(curl,CURLOPT_INFILESIZE_LARGE,(curl_off_t)size);
            file_payload = true;
            perform(curl);
            file_payload = false;
            if(ok()&&slot_active){cJSON *receipt=cJSON_Parse(response.body);bool valid=cc_slot_upload_receipt(receipt,(uint64_t)size);cJSON_Delete(receipt);if(!valid)result=CURLE_WEIRD_SERVER_REPLY;}
            if (ok()) {
                sent_bytes += (uint64_t)size;
                publish_upload(0);
                atomic_store(&item_percent, 100);
            }
            curl_slist_free_all(list);curl_easy_cleanup(curl);
        } else result=CURLE_FAILED_INIT;
    } else if(result==CURLE_OK && http>=200 && http<300) result=CURLE_URL_MALFORMAT;
    fclose(file);
}

static void upload_zip(const char *path, const char *display, const char *parent, const char *id)
{
    upload_blob(path, display, parent, id, "application/zip");
}

/* Legacy in-place replacement is not an eligible scope proof. A new console
 * chooser publishes versions as UPLOAD; never mutate an old unverified slot. */
static void update_slot(void){result=CURLE_BAD_FUNCTION_ARGUMENT;http=0;snprintf(prepare_error,sizeof(prepare_error),"%s",cc_text(CC_TX_SLOT_STALE));}

static bool drive_running(void) { return !atomic_load(&cancel); }

static bool folder_create(const char *parent, const char *name, const char *kind,
                          const BackupInfo *info, char id[160])
{
    cJSON *metadata = cJSON_CreateObject();
    if (!metadata) { result = CURLE_OUT_OF_MEMORY; return false; }
    cJSON_AddStringToObject(metadata, "name", name);
    cJSON_AddStringToObject(metadata, "mimeType", "application/vnd.google-apps.folder");
    cJSON_AddItemToObject(metadata, "parents", cJSON_CreateStringArray(&parent, 1));
    if (kind) {
        cJSON *props = cJSON_AddObjectToObject(metadata, "appProperties");
        cJSON_AddStringToObject(props, "kind", kind);
        cJSON_AddStringToObject(props, "uploadedFrom", "Wii U");
        if (info) {
            char title_id[20];
            snprintf(title_id, sizeof(title_id), "%016llx", (unsigned long long)info->title_id);
            cJSON_AddStringToObject(props, "titleId", title_id);
        }
    }
    char *body = cJSON_PrintUnformatted(metadata);
    cJSON_Delete(metadata);
    bool sent = body && request_json("https://www.googleapis.com/drive/v3/files?fields=id", body);
    cJSON_free(body);
    if (!sent) return false;
    metadata = cJSON_Parse(response.body);
    const char *remote = string(metadata, "id");
    bool valid = safe_id(remote) && strlen(remote) < 160;
    if (valid) strcpy(id, remote);
    else result = CURLE_WEIRD_SERVER_REPLY;
    cJSON_Delete(metadata);
    return valid;
}

static bool internal_metadata(const cJSON *file)
{
    /* The name is reserved even if another OAuth client cannot see appProperties. */
    return !strcasecmp(string(file,"name"),DRIVE_META_NAME)||!strcasecmp(string(file,"name"),DRIVE_AVATAR_NAME);
}
static bool pending_cloud_folder(const cJSON *file)
{
    return !strncmp(string(file,"name"),".Subiendo-",10) &&
        !strcmp(string(file,"mimeType"),"application/vnd.google-apps.folder");
}
static void cloud_iso_now(char label[28])
{
    int64_t now;label[0]=0;
    /* The console wall clock may be local; do not serialize it as UTC.
       Drive supplies authoritative createdTime/modifiedTime if its HTTPS
       UTC clock has not been sampled yet. */
    if(drive_verified_utc(&now))cloud_utc_text(now,label,true);
}
static bool cloud_record_text_valid(const char *text,size_t size)
{
    if(!size || size>8192 || memchr(text,0,size))return false;
    int depth=0;
    bool quote=false,escape=false;
    for(size_t i=0;i<size;++i) {
        const unsigned char c=(unsigned char)text[i];
        if(quote) {
            if(escape)escape=false;
            else if(c=='\\')escape=true;
            else if(c=='"')quote=false;
        } else if(c=='"')quote=true;
        else if(c=='{'||c=='[') {if(++depth>6)return false;}
        else if(c=='}'||c==']') {if(--depth<0)return false;}
    }
    return depth==0 && !quote;
}

static bool cloud_mii_hash(const uint8_t *rgba,size_t bytes,char hex[65]) {
    unsigned char hash[32];
    mbedtls_sha256_context state;
    mbedtls_sha256_init(&state);
    bool good=mbedtls_sha256_starts_ret(&state,0)==0 &&
              mbedtls_sha256_update_ret(&state,rgba,bytes)==0 &&
              mbedtls_sha256_finish_ret(&state,hash)==0;
    mbedtls_sha256_free(&state);
    if(good)for(unsigned i=0;i<32;++i)snprintf(hex+i*2,3,"%02x",hash[i]);
    return good;
}
 #include "drive_slot.inc"

/* Optional v2 is attached to the SAME hidden v1 marker, never to account
 * credentials or an extra file. Compressed content is bounded and integrity-checked
 * by its own digest plus the validated v1 avatar's exact profile/digest. */
static bool cloud_mii_high_read(const cJSON *hi,const char *profile,const char *legacy,CloudMiiRaster *out)
{
    if(!cJSON_IsObject(hi)||strcmp(string(hi,"format"),CLOUD_MII_HIGH_FORMAT)||
       strcmp(string(hi,"profile"),profile)||strcmp(string(hi,"legacySha256"),legacy))return false;
    const cJSON *side=cJSON_GetObjectItemCaseSensitive(hi,"side"),
        *length=cJSON_GetObjectItemCaseSensitive(hi,"bytes");
    if(!cJSON_IsNumber(side)||side->valueint<CLOUD_MII_MIN_HIGH||side->valueint>CLOUD_MII_HIGH_SIDE||
       side->valuedouble!=side->valueint||!cJSON_IsNumber(length)||
       length->valueint<=0||length->valueint>CLOUD_MII_PACK_LIMIT||length->valuedouble!=length->valueint)return false;
    unsigned n=(unsigned)length->valueint,edge=(unsigned)side->valueint;
    const char *data=string(hi,"data");
    if(strlen(data)!=cloud_mii_encoded_size(n))return false;
    uint8_t *packed=malloc(n);
    if(!packed)return false;
    uLong consumed=n,raw=(uLong)edge*edge*4;
    const uLong expected=raw;
    char digest[65];
    bool good=cloud_mii_decode_bytes(data,packed,n)&&
        uncompress2(out->rgba,&raw,packed,&consumed)==Z_OK&&raw==expected&&consumed==n&&
        cloud_mii_visible(out->rgba,raw)&&cloud_mii_hash(out->rgba,raw,digest)&&
        !strcmp(string(hi,"sha256"),digest);
    free(packed);
    if(good)out->side=edge;
    return good;
}

static cJSON *cloud_mii_high_write(const CloudMiiRaster *raster,const char *profile,const char *legacy)
{
    if(raster->side<CLOUD_MII_MIN_HIGH||raster->side>CLOUD_MII_HIGH_SIDE)return NULL;
    uint8_t *packed=malloc(CLOUD_MII_PACK_LIMIT),*smaller=malloc(CLOUD_MII_HIGH_BYTES);
    if(!packed||!smaller){free(packed);free(smaller);return NULL;}
    unsigned side=raster->side;
    const uint8_t *raw=raster->rgba;
    uLongf bytes=CLOUD_MII_PACK_LIMIT;
    while(compress2(packed,&bytes,raw,(uLong)side*side*4,Z_BEST_COMPRESSION)!=Z_OK){
        /* Keep at least 64 real samples when available, with an upper bound
         * well below the response buffer. Never enlarge a low-res original. */
        if(side<=64){free(packed);free(smaller);return NULL;}
        side=side>80?80:64;
        cloud_mii_resample(raster->rgba,raster->side,raster->side,smaller,side,side);
        raw=smaller;bytes=CLOUD_MII_PACK_LIMIT;
    }
    char digest[65],*encoded=malloc(cloud_mii_encoded_size(bytes)+1);
    cJSON *obj=NULL;
    if(encoded&&cloud_mii_hash(raw,(size_t)side*side*4,digest)){
        cloud_mii_encode_bytes(packed,bytes,encoded);
        obj=cJSON_CreateObject();
        if(obj&&(!cJSON_AddStringToObject(obj,"format",CLOUD_MII_HIGH_FORMAT)||
            !cJSON_AddStringToObject(obj,"profile",profile)||!cJSON_AddStringToObject(obj,"legacySha256",legacy)||
            !cJSON_AddNumberToObject(obj,"side",side)||!cJSON_AddNumberToObject(obj,"bytes",bytes)||
            !cJSON_AddStringToObject(obj,"sha256",digest)||!cJSON_AddStringToObject(obj,"data",encoded))){
            cJSON_Delete(obj);obj=NULL;
        }
    }
    free(encoded);free(packed);free(smaller);
    return obj;
}
/* Separate, bounded full-resolution marker. Avoid relying on a later
 * description PATCH (which may be denied), and do not reduce noisy images merely
 * to fit the v1 metadata envelope. The marker contains only portrait pixels. */
static cJSON *cloud_mii_full_write(const CloudMiiRaster *r,const char *profile,const char *legacy)
{
    if(!r||r->side<CLOUD_MII_MIN_HIGH||r->side>CLOUD_MII_HIGH_SIDE)return NULL;
    size_t bytes=(size_t)r->side*r->side*4;char digest[65];
    if(!cloud_mii_visible(r->rgba,bytes)||!cloud_mii_hash(r->rgba,bytes,digest))return NULL;
    char *encoded=malloc(cloud_mii_encoded_size(bytes)+1);if(!encoded)return NULL;
    cloud_mii_encode_bytes(r->rgba,bytes,encoded);cJSON *doc=cJSON_CreateObject();
    if(doc&&(!cJSON_AddStringToObject(doc,"format","rgba-full-v3")||!cJSON_AddStringToObject(doc,"profile",profile)||
       !cJSON_AddStringToObject(doc,"legacySha256",legacy)||!cJSON_AddNumberToObject(doc,"side",r->side)||
       !cJSON_AddStringToObject(doc,"sha256",digest)||!cJSON_AddStringToObject(doc,"data",encoded))){cJSON_Delete(doc);doc=NULL;}
    free(encoded);return doc;
}
static bool cloud_mii_full_read(const cJSON *doc,const char *profile,const char *legacy,CloudMiiRaster *out)
{
    const cJSON *side=cJSON_GetObjectItemCaseSensitive(doc,"side");
    if(!cJSON_IsObject(doc)||strcmp(string(doc,"format"),"rgba-full-v3")||strcmp(string(doc,"profile"),profile)||
       strcmp(string(doc,"legacySha256"),legacy)||!cJSON_IsNumber(side)||side->valueint<CLOUD_MII_MIN_HIGH||
       side->valueint>CLOUD_MII_HIGH_SIDE||side->valuedouble!=side->valueint)return false;
    unsigned edge=(unsigned)side->valueint;size_t bytes=(size_t)edge*edge*4;char digest[65];
    if(!cloud_mii_decode_bytes(string(doc,"data"),out->rgba,bytes)||!cloud_mii_visible(out->rgba,bytes)||
       !cloud_mii_hash(out->rgba,bytes,digest)||strcmp(digest,string(doc,"sha256")))return false;
    /* Bind actual reduction, not just a supplied legacy hash string. */
    uint8_t low[CLOUD_MII_BYTES];cloud_mii_resample(out->rgba,edge,edge,low,CLOUD_MII_SIDE,CLOUD_MII_SIDE);
    if(!cloud_mii_hash(low,sizeof(low),digest)||strcmp(digest,legacy))return false;
    out->side=edge;return true;
}
static bool cloud_mii_full_fetch(const char *folder,const char *profile,const char *legacy,CloudMiiRaster *out)
{
    if(atomic_load(&cancel)||!safe_id(folder))return false;
    char url[650],file[160]="";size_t bytes=0;
    snprintf(url,sizeof(url),"https://www.googleapis.com/drive/v3/files?q=%%27%s%%27%%20in%%20parents%%20and%%20trashed%%3Dfalse%%20and%%20name%%3D%%27" DRIVE_AVATAR_NAME "%%27&fields=nextPageToken,files(id,name,mimeType,size)&pageSize=2",folder);
    if(!request_json(url,NULL))return false;
    cJSON *doc=cJSON_Parse(response.body);const cJSON *files=cJSON_GetObjectItemCaseSensitive(doc,"files"),*entry=cJSON_GetArrayItem(files,0);
    const char *id=string(entry,"id"),*size=string(entry,"size");char *end=NULL;unsigned long n=strtoul(size,&end,10);
    if(cJSON_IsArray(files)&&cJSON_GetArraySize(files)==1&&!*string(doc,"nextPageToken")&&safe_id(id)&&strlen(id)<sizeof(file)&&
       !strcmp(string(entry,"name"),DRIVE_AVATAR_NAME)&&!strcmp(string(entry,"mimeType"),"text/plain")&&*size&&end&&!*end&&n>0&&n<=CLOUD_MII_FULL_LIMIT){strcpy(file,id);bytes=n;}
    cJSON_Delete(doc);if(!*file||atomic_load(&cancel))return false;
    snprintf(url,sizeof(url),"https://www.googleapis.com/drive/v3/files/%s?alt=media",file);
    if(!request_json(url,NULL)||response.size!=bytes||memchr(response.body,0,bytes))return false;
    doc=cJSON_ParseWithLengthOpts(response.body,bytes+1,NULL,1);bool ok=cloud_mii_full_read(doc,profile,legacy,out);cJSON_Delete(doc);return ok;
}
static bool cloud_mii_desc_valid(const char *text)
{
    const size_t n=strlen(text);
    if(!n||n>CLOUD_MII_DESC_LIMIT||text[0]!='{'||text[n-1]!='}')return false;
    /* v2 is a flat object of bounded Base64, numbers and simple strings. */
    bool quote=false;
    for(size_t i=1;i+1<n;++i){
        unsigned char c=(unsigned char)text[i];
        if(c<32||c=='\\')return false;
        if(c=='"')quote=!quote;
        else if(!quote&&(c=='{'||c=='}'||c=='['||c==']'))return false;
    }
    return !quote;
}
static void read_cloud_mii_record(const char *id,CloudMii *out) {
    memset(out,0,sizeof(*out));
    if(!safe_id(id)||strlen(id)>=sizeof(out->id))return;
    strcpy(out->id,id);
    char url[650],record_id[160]="",*description=NULL;
    unsigned long bytes=0;
    snprintf(url,sizeof(url),"https://www.googleapis.com/drive/v3/files"
        "?q=%%27%s%%27%%20in%%20parents%%20and%%20trashed%%3Dfalse%%20and%%20name%%3D%%27"
        DRIVE_META_NAME "%%27&fields=nextPageToken,files(id,name,mimeType,size,description)&pageSize=2",id);
    if(request_json(url,NULL)) {
        cJSON *doc=cJSON_Parse(response.body);
        const cJSON *files=cJSON_GetObjectItemCaseSensitive(doc,"files");
        const cJSON *entry=cJSON_GetArrayItem(files,0);
        const char *remote=string(entry,"id"),*size=string(entry,"size");
        char *end=NULL;bytes=strtoul(size,&end,10);
        if(cJSON_IsArray(files)&&cJSON_GetArraySize(files)==1&&!*string(doc,"nextPageToken")&&
           !strcmp(string(entry,"name"),DRIVE_META_NAME)&&!strcmp(string(entry,"mimeType"),"text/plain")&&
           *size&&end&&!*end&&bytes>0&&bytes<=8192&&safe_id(remote)&&strlen(remote)<sizeof(record_id)){
            strcpy(record_id,remote);
            const char *desc=string(entry,"description");
            if(cloud_mii_desc_valid(desc)){
                description=malloc(strlen(desc)+1);
                if(description)strcpy(description,desc);
            }
        }
        cJSON_Delete(doc);
    }
    if(!*record_id||atomic_load(&cancel)){free(description);return;}
    snprintf(url,sizeof(url),"https://www.googleapis.com/drive/v3/files/%s?alt=media",record_id);
    if(request_json(url,NULL)&&response.size==bytes&&cloud_record_text_valid(response.body,response.size)) {
        cJSON *doc=cJSON_Parse(response.body);
        const cJSON *schema=cJSON_GetObjectItemCaseSensitive(doc,"schema");
        const cJSON *details=cJSON_GetObjectItemCaseSensitive(doc,"details");
        const char *profile=string(details,"miiAvatarProfile"),*digest=string(details,"miiAvatarSha256");
        char expected[65];
        if(cJSON_IsNumber(schema)&&schema->valuedouble==1&&cJSON_IsObject(details)&&
           !strcmp(string(details,"kind"),"account")){
            out->all_with_saves=!strcmp(string(details,"accountBundle"),"all-with-saves");
            if(!strcmp(string(details,"miiAvatarFormat"),CLOUD_MII_FORMAT)&&cloud_mii_profile(profile)&&
               cloud_mii_decode(string(details,"miiAvatarData"),out->rgba)&&
               cloud_mii_hash(out->rgba,CLOUD_MII_BYTES,expected)&&!strcmp(digest,expected)) {
                strcpy(out->profile,profile);out->valid=true;
                CloudMiiRaster *high=malloc(sizeof(*high));
                if(high){
                    bool valid=cloud_mii_full_fetch(id,profile,digest,high);
                    if(!valid)valid=cloud_mii_high_read(cJSON_GetObjectItemCaseSensitive(details,"miiAvatarHigh"),profile,digest,high);
                    if(!valid&&description){
                        cJSON *extra=cJSON_Parse(description);
                        valid=cloud_mii_high_read(extra,profile,digest,high);
                        cJSON_Delete(extra);
                    }
                    /* Prefer the genuine higher-resolution local source even if the
                       remote compact extension fit only at a smaller size. */
                    if((!valid||high->side<CLOUD_MII_HIGH_SIDE)&&!atomic_load(&cancel)){
                        CloudMiiRaster *local=valid?malloc(sizeof(*local)):high;
                        if(local&&saves_cloud_avatar_for_preview((uint32_t)strtoul(profile,NULL,16),local,out->rgba)&&
                           local->side>(valid?high->side:CLOUD_MII_SIDE)){
                            if(local!=high)*high=*local;
                            valid=true;
                        }
                        if(local!=high)free(local);
                    }
                    if(valid)cloud_mii_prepare(out,high->rgba,high->side);
                    else cloud_mii_prepare(out,out->rgba,CLOUD_MII_SIDE);
                    free(high);
                }else cloud_mii_prepare(out,out->rgba,CLOUD_MII_SIDE);
            }
        }
        cJSON_Delete(doc);
    }
    free(description);
}

static void restore_origin_from_record(const char *id,cJSON *metadata)
{
    if(!safe_id(id) || !metadata)return;
    cJSON *props=cJSON_GetObjectItemCaseSensitive(metadata,"appProperties");
    if(*string(props,"uploadedFrom") && *string(props,"uploadedAt"))return;
    const CURLcode previous=result;
    const long previous_http=http;
    char url[650],record_id[160]="";
    snprintf(url,sizeof(url),"https://www.googleapis.com/drive/v3/files"
        "?q=%%27%s%%27%%20in%%20parents%%20and%%20trashed%%3Dfalse%%20and%%20name%%3D%%27"
        DRIVE_META_NAME "%%27&fields=nextPageToken,files(id,name,mimeType,size)&pageSize=2",id);
    if(request_json(url,NULL)) {
        cJSON *doc=cJSON_Parse(response.body);
        const cJSON *files=cJSON_GetObjectItemCaseSensitive(doc,"files");
        const cJSON *entry=cJSON_GetArrayItem(files,0);
        const char *remote=string(entry,"id"),*size=string(entry,"size");
        char *end=NULL;unsigned long bytes=strtoul(size,&end,10);
        if(cJSON_IsArray(files)&&cJSON_GetArraySize(files)==1 && !*string(doc,"nextPageToken") &&
           !strcmp(string(entry,"name"),DRIVE_META_NAME) && !strcmp(string(entry,"mimeType"),"text/plain") &&
           *size && end && !*end && bytes>0 && bytes<=8192 && safe_id(remote) && strlen(remote)<sizeof(record_id))
            strcpy(record_id,remote);
        cJSON_Delete(doc);
    }
    if(*record_id) {
        snprintf(url,sizeof(url),"https://www.googleapis.com/drive/v3/files/%s?alt=media",record_id);
        if(request_json(url,NULL) && cloud_record_text_valid(response.body,response.size)) {
            cJSON *doc=cJSON_Parse(response.body);
            const cJSON *schema=cJSON_GetObjectItemCaseSensitive(doc,"schema");
            const cJSON *details=cJSON_GetObjectItemCaseSensitive(doc,"details");
            if(cJSON_IsNumber(schema) && schema->valuedouble==1 && cJSON_IsObject(details)) {
                if(!cJSON_IsObject(props)) {
                    cJSON_DeleteItemFromObjectCaseSensitive(metadata,"appProperties");
                    props=cJSON_AddObjectToObject(metadata,"appProperties");
                }
                const char *keys[]={"uploadedFrom","uploadedAt"};
                for(unsigned i=0;props && i<2;++i) {
                    const char *value=string(details,keys[i]);
                    if(*string(props,keys[i]) || !*value || strlen(value)>128)continue;
                    bool clean=true;for(const unsigned char *c=(const unsigned char *)value;*c;++c)if(*c<32){clean=false;break;}
                    if(!clean)continue;
                    cJSON_DeleteItemFromObjectCaseSensitive(props,keys[i]);
                    cJSON_AddStringToObject(props,keys[i],value);
                }
            }
            cJSON_Delete(doc);
        }
    }
    result=previous;http=previous_http;
}

static bool write_folder_metadata(const char *parent,const char *kind,const char *original,
                                  const char *created,const char *updated,const char *size,const char *title_id)
{
    char stage[256],path[310];cJSON *doc=cJSON_CreateObject();
    if(!doc){result=CURLE_OUT_OF_MEMORY;return false;}
    cJSON_AddNumberToObject(doc,"schema",1);
    cJSON *details=cJSON_AddObjectToObject(doc,"details");
    if(!details){cJSON_Delete(doc);result=CURLE_OUT_OF_MEMORY;return false;}
    cJSON_AddStringToObject(details,"kind",kind);
    if(*original)cJSON_AddStringToObject(details,"uploadedFrom",original);
    if(*created)cJSON_AddStringToObject(details,"uploadedAt",created);
    if(*updated){
        cJSON_AddStringToObject(details,"updatedAt",updated);
        cJSON_AddStringToObject(details,"updatedFrom","Wii U");
    }
    if(*size)cJSON_AddStringToObject(details,"sizeBytes",size);
    if(title_id && *title_id)cJSON_AddStringToObject(details,"titleId",title_id);
    cJSON *high=NULL,*full=NULL;
    if(!strcmp(kind,"account")&&console_upload.account){
        if(console_upload.all_accounts&&console_upload.game_count)
            cJSON_AddStringToObject(details,"accountBundle","all-with-saves");
        if(console_upload.count==1){
            CloudMiiRaster *raster=malloc(sizeof(*raster));
            uint8_t rgba[CLOUD_MII_BYTES];
            char digest[65],profile[9],*encoded=malloc(CLOUD_MII_BASE64+1);
            snprintf(profile,sizeof(profile),"%08x",(unsigned)console_upload.profiles[0].id);
            if(raster&&encoded&&cloud_mii_profile(profile)&&saves_cloud_avatar(console_upload.profiles[0].id,raster)){
                cloud_mii_resample(raster->rgba,raster->side,raster->side,rgba,CLOUD_MII_SIDE,CLOUD_MII_SIDE);
                if(cloud_mii_opaque(rgba)&&cloud_mii_hash(rgba,CLOUD_MII_BYTES,digest)){
                    cloud_mii_base64(rgba,encoded);
                    if(cJSON_AddStringToObject(details,"miiAvatarFormat",CLOUD_MII_FORMAT)&&
                       cJSON_AddStringToObject(details,"miiAvatarProfile",profile)&&
                       cJSON_AddStringToObject(details,"miiAvatarData",encoded)&&
                       cJSON_AddStringToObject(details,"miiAvatarSha256",digest))
                        {high=cloud_mii_high_write(raster,profile,digest);full=cloud_mii_full_write(raster,profile,digest);}
                }
            }
            free(encoded);free(raster);
        }
    }
    char *body=cJSON_PrintUnformatted(doc),*description=NULL;
    if(high&&body){
        /* Use v1 optional data only when the EXISTING 8192-byte reader limit
         * remains satisfied, including the JSON syntax. Otherwise store it as
         * the description on that hidden marker, preserving older readers. */
        description=cJSON_PrintUnformatted(high);
        if(description&&strlen(description)<=CLOUD_MII_DESC_LIMIT){
            if(strlen(description)+strlen(body)+20<8192&&cJSON_AddItemToObject(details,"miiAvatarHigh",high)){
                high=NULL;
                char *extended=cJSON_PrintUnformatted(doc);
                if(extended&&strlen(extended)<=8192){
                    cJSON_free(body);body=extended;
                    cJSON_free(description);description=NULL;
                }else cJSON_free(extended);
            }
        }else{cJSON_free(description);description=NULL;}
    }
    cJSON_Delete(high);cJSON_Delete(doc);
    if(!body){cJSON_free(description);cJSON_Delete(full);result=CURLE_OUT_OF_MEMORY;return false;}
    if(strlen(body)>8192){cJSON_free(body);cJSON_free(description);cJSON_Delete(full);result=CURLE_WRITE_ERROR;return false;}
    snprintf(stage,sizeof(stage),"%s" CREAM_TEMP_DIR,mount_path);mkdir(stage,0777);
    snprintf(path,sizeof(path),"%s/drive-system-metadata.part",stage);
    FILE *f=fopen(path,"wb");bool good=f && fputs(body,f)>=0;
    if(f && fclose(f))good=false;
    cJSON_free(body);
    if(good)upload_blob(path,DRIVE_META_NAME,parent,NULL,"text/plain");
    else result=CURLE_WRITE_ERROR;
    remove(path);
    good=good&&ok();
    /* The successful v1 upload is definitive. Polish is best-effort: a
     * refusal never retries file creation or prevents the account backup.
     * Cancel remains effective and the enclosing operation rolls back. */
    if(good&&description&&!atomic_load(&cancel)){
        cJSON *uploaded=cJSON_Parse(response.body);
        const char *remote=string(uploaded,"id");
        if(safe_id(remote)&&strlen(remote)<160){
            char url[350];snprintf(url,sizeof(url),"https://www.googleapis.com/drive/v3/files/%s?fields=id",remote);
            cJSON *patch=cJSON_CreateObject();
            if(patch&&cJSON_AddStringToObject(patch,"description",description)){
                char *json=cJSON_PrintUnformatted(patch);
                if(json){const CURLcode previous=result;const long previous_http=http;
                    request_method(url,json,"PATCH");result=previous;http=previous_http;cJSON_free(json);}
            }
            cJSON_Delete(patch);
        }
        cJSON_Delete(uploaded);
    }
    cJSON_free(description);
    if(good&&full&&!atomic_load(&cancel)){
        char *json=cJSON_PrintUnformatted(full);const CURLcode previous=result;const long previous_http=http;
        if(json&&strlen(json)<=CLOUD_MII_FULL_LIMIT){
            FILE *avatar=fopen(path,"wb");bool written=avatar&&fputs(json,avatar)>=0;
            if(avatar&&fclose(avatar))written=false;
            if(written)upload_blob(path,DRIVE_AVATAR_NAME,parent,NULL,"text/plain");
            remove(path);
        }cJSON_free(json);result=previous;http=previous_http;
    }cJSON_Delete(full);
    if(atomic_load(&cancel)){result=CURLE_ABORTED_BY_CALLBACK;return false;}
    return good;
}

static bool ensure_folder(const char *parent, const char *name, char id[160])
{
    cJSON *doc = children(parent, true);
    if (!doc) return false;
    const cJSON *entry;
    cJSON_ArrayForEach(entry, cJSON_GetObjectItemCaseSensitive(doc, "files")) {
        const char *remote = string(entry,"id");
        if (!strcmp(string(entry,"name"), name) && safe_id(remote) && strlen(remote) < 160) {
            strcpy(id, remote);
            cJSON_Delete(doc);
            return true;
        }
    }
    cJSON_Delete(doc);
    if(!folder_create(parent,name,"folder",NULL,id))return false;
    char now[28];cloud_iso_now(now);
    return write_folder_metadata(id,"folder","Wii U",now,"","",NULL);
}

static bool set_folder_status(const char *id, const char *name, const BackupInfo *info, bool discard)
{
    char url[350];
    snprintf(url, sizeof(url), "https://www.googleapis.com/drive/v3/files/%s?fields=id", id);
    cJSON *data = cJSON_CreateObject();
    if (!data) return false;
    if (discard) cJSON_AddBoolToObject(data, "trashed", true);
    else {
        cJSON_AddStringToObject(data, "name", name);
        if (upload_slot_note[0]) cJSON_AddStringToObject(data, "description", upload_slot_note);
        cJSON *props = cJSON_AddObjectToObject(data, "appProperties");
        cJSON_AddStringToObject(props, "kind", info ? "save" : "account");
        cJSON_AddStringToObject(props, "uploadedFrom", "Wii U");
        char now[28],size[24];
        cloud_iso_now(now);
        if(*now)cJSON_AddStringToObject(props,"uploadedAt",now);
        snprintf(size,sizeof(size),"%llu",(unsigned long long)total_bytes);
        cJSON_AddStringToObject(props,"sizeBytes",size);
        char title[20]="";
        if (info) {
            snprintf(title,sizeof(title),"%016llx",(unsigned long long)info->title_id);
            cJSON_AddStringToObject(props,"titleId",title);
        }
        if(!slot_publish_properties(props,id,name)){cJSON_Delete(data);result=CURLE_BAD_FUNCTION_ARGUMENT;return false;}
        if(!write_folder_metadata(id,info?"save":"account","Wii U",now,"",size,title)) {
            cJSON_Delete(data);
            return false;
        }
    }
    char *body = cJSON_PrintUnformatted(data);
    cJSON_Delete(data);
    if(!discard&&slot_active&&slot_replacing&&!slot_revalidate()){
        cJSON_free(body);result=CURLE_BAD_FUNCTION_ARGUMENT;snprintf(prepare_error,sizeof(prepare_error),"%s",cc_text(CC_TX_SLOT_STALE));return false;}
    if(body&&!discard&&slot_active)slot_prepare_published=true;
    bool sent = body && request_method(url, body, "PATCH");
    cJSON_free(body);
    return sent&&(!slot_active||discard||slot_confirm_publication(id,name));
}

typedef struct {
    const char *archive;
    char root[160], part[350];
    size_t count;
    BackupInfo info;
    struct { char parent[160], name[256], id[160]; } folders[384];
} CloudTree;

static bool tree_folder(CloudTree *tree, const char *parent, const char *name, char id[160])
{
    for (size_t i = 0; i < tree->count; ++i)
        if (!strcmp(tree->folders[i].parent, parent) && !strcmp(tree->folders[i].name, name)) {
            strcpy(id, tree->folders[i].id);
            return true;
        }
    if (!ensure_folder(parent, name, id)) return false;
    if (tree->count < sizeof(tree->folders) / sizeof(tree->folders[0]) && strlen(name) < sizeof(tree->folders[0].name)) {
        size_t i = tree->count++;
        strcpy(tree->folders[i].parent, parent);
        strcpy(tree->folders[i].name, name);
        strcpy(tree->folders[i].id, id);
    }
    return true;
}

static bool upload_includes(uint64_t title, uint32_t id)
{
    if (!upload_selection.count) return true;
    if (title != upload_selection.title_id) return false;
    for (size_t i = 0; i < upload_selection.count; ++i)
        if (id == upload_selection.profiles[i].id) return true;
    return false;
}

static bool upload_measure(void *context, uint64_t title, uint32_t id, const char *relative,
                           bool directory, FILE *in, uint16_t method, uint32_t packed,
                           uint32_t size, uint32_t crc)
{
    (void)relative; (void)in; (void)method; (void)packed; (void)crc;
    if (!directory && upload_includes(title, id)) {
        total_bytes += size;
        ++*(unsigned *)context;
    }
    return drive_running();
}

static bool tree_upload(void *context, uint64_t title, uint32_t id, const char *relative, bool directory,
                        FILE *in, uint16_t method, uint32_t packed, uint32_t size, uint32_t crc)
{
    CloudTree *tree = context;
    if (!drive_running()) return false;
    if (!upload_includes(title, id)) return true;
    if (tree->info.title_id != title && !backup_read_game(tree->archive, title, &tree->info)) return false;
    const char *profile = "Datos compartidos";
    for (size_t i = 0; i < tree->info.count; ++i)
        if (tree->info.profiles[i].id == id) profile = tree->info.profiles[i].name;
    char user[12], safe_game[160], safe_profile[96], path[1280];
    if (id) snprintf(user,sizeof(user),"%08x",(unsigned)id);
    else strcpy(user,"common");
    archive_component(safe_game,sizeof(safe_game),tree->info.title);
    archive_component(safe_profile,sizeof(safe_profile),profile);
    int len = snprintf(path, sizeof(path), "%s/%s/mlc01/usr/save/%08x/%08x/user/%s%s%s",
        safe_game, safe_profile, (unsigned)(title >> 32), (unsigned)title, user, *relative ? "/" : "", relative);
    if (len < 0 || (size_t)len >= sizeof(path)) return false;
    char parent[160];
    strcpy(parent, tree->root);
    char *leaf = path, *slash;
    while ((slash = strchr(leaf, '/'))) {
        *slash = 0;
        char next[160];
        if (!tree_folder(tree, parent, leaf, next)) return false;
        strcpy(parent, next);
        leaf = slash + 1;
    }
    if (directory) {
        char unused[160];
        return tree_folder(tree, parent, leaf, unused);
    }
    FILE *part = fopen(tree->part,"wb");
    if (!part) { result = CURLE_WRITE_ERROR; return false; }
    bool complete = backup_unpack_entry(in, part, method, packed, size, crc, drive_running);
    if (fclose(part) != 0) complete = false;
    if (complete) upload_blob(tree->part, leaf, parent, NULL, "application/octet-stream");
    else result = CURLE_READ_ERROR;
    remove(tree->part);
    return complete && ok();
}

static bool fetch_blob(const char *id, const char *path)
{
    if (!safe_id(id)) return false;
    char url[350];
    snprintf(url, sizeof(url), "https://www.googleapis.com/drive/v3/files/%s?alt=media", id);
    CURL *curl = connection(url);
    if (!curl) { result = CURLE_FAILED_INIT; return false; }
    FILE *file = fopen(path, "wb");
    if (!file) { curl_easy_cleanup(curl); result = CURLE_WRITE_ERROR; return false; }
    struct curl_slist *headers = authorization();
    downloaded = 0;
    curl_easy_setopt(curl, CURLOPT_HTTPHEADER, headers);
    set_download_space_limit(curl);
    curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, write_download);
    curl_easy_setopt(curl, CURLOPT_WRITEDATA, file);
    perform(curl);
    curl_slist_free_all(headers);
    curl_easy_cleanup(curl);
    if (fclose(file) && ok()) result = CURLE_WRITE_ERROR;
    return ok();
}

static bool tree_download(const char *parent, const char *prefix, RawBackup *backup, const char *part, unsigned depth)
{
    if (depth > 32 || !drive_running()) return false;
    cJSON *doc = children(parent, false);
    if (!doc) return false;
    const cJSON *entry;
    bool complete = true;
    cJSON_ArrayForEach(entry, cJSON_GetObjectItemCaseSensitive(doc, "files")) {
        const char *name = string(entry,"name"), *id = string(entry,"id");
        if (internal_metadata(entry)) continue;
        if (!*name || strcmp(name,".") == 0 || strcmp(name,"..") == 0 || strpbrk(name,"/\\:\r\n") || !safe_id(id)) {
            complete = false;
            break;
        }
        bool folder = !strcmp(string(entry,"mimeType"),"application/vnd.google-apps.folder");
        char path[1024];
        int n = snprintf(path, sizeof(path), "%s%s%s", prefix, name, folder ? "/" : "");
        if (n < 0 || (size_t)n >= sizeof(path)) { complete = false; break; }
        if (folder) complete = backup_add_raw(backup,path,true,NULL) && tree_download(id,path,backup,part,depth+1);
        else if (fetch_blob(id,part)) {
            FILE *file = fopen(part,"rb");
            const char *size = string(entry,"size");
            complete = file && (!*size || downloaded == strtoull(size,NULL,10)) &&
                       backup_add_raw(backup,path,false,file);
            if (file) fclose(file);
        } else complete = false;
        if (!complete) break;
    }
    cJSON_Delete(doc);
    return complete;
}

static void download_tree(void)
{
    char path[350], part[350], digest[65], name[160], source[100];
    snprintf(path, sizeof(path), "%s" CREAM_TEMP_DIR "/.drive-folder.zip", mount_path);
    snprintf(part, sizeof(part), "%s" CREAM_TEMP_DIR "/.drive-file.part", mount_path);
    snprintf(name, sizeof(name), "%.155s.zip", filename);
    archive_component(name, sizeof(name), name);
    snprintf(source, sizeof(source), "%.70s · Google Drive", remote_source[0] ? remote_source : "Wii U");
    RawBackup *backup = backup_begin_raw(path);
    bool restored = backup && backup_finish_raw(backup, tree_download(selected_id,"",backup,part,0));
    remove(part);
    BackupInfo info;
    mkdir(received_dir, 0777);
    if (restored && backup_read(path,&info,NULL,NULL) && digest_zip(path,digest) && save_receipt(path,name,digest,source,drive_elapsed_since(transfer_started))) {
        strcpy(completed_receipt,digest);
        result = CURLE_OK;
        http = 200;
    } else if (ok()) result = CURLE_READ_ERROR;
    remove(path);
}

static void upload(void)
{
    char parent[160];
    char debug_day[11]="";const bool debug=media_upload&&media_total==1&&cc_dbg_packet(media_batch[0].path,media_batch[0].name,debug_day);
    if(slot_active&&slot_replacing&&!media_upload){snprintf(parent,sizeof(parent),"%s",slot_library_id);if(!*parent||!slot_revalidate()){result=CURLE_BAD_FUNCTION_ARGUMENT;return;}}
    else if (!find_folder() || !ensure_folder(folder_id, debug?"Debug":media_upload ? "Multimedia" : "Saves", parent)) return;
    if(debug){char group[160];if(!ensure_folder(parent,debug_day,group))return;strcpy(parent,group);}
    if (media_upload) {
        for (size_t i = 0; i < media_total; ++i) {
            struct stat info;
            if (stat(media_batch[i].path, &info) != 0 || info.st_size < 0) {
                result = CURLE_READ_ERROR;
                return;
            }
            total_bytes += (uint64_t)info.st_size;
            if (i < media_cursor) sent_bytes += (uint64_t)info.st_size;
        }
        atomic_store(&item_count, (unsigned)media_total);
        atomic_store(&item_index, (unsigned)media_cursor);
        publish_upload(0);
        for (; media_cursor < media_total && drive_running(); ++media_cursor) {
            atomic_store(&media_display_index,(unsigned)media_cursor);
            const MediaItem *item = &media_batch[media_cursor];
            OSTime item_started=OSGetSystemTime();
            upload_blob(item->path,item->name,parent,NULL,debug?"text/plain":media_mime(item->name));
            if (!ok()) return;
            media_record_send_measured(item->path,item->name,"Google Drive",debug?"CreamCloud/Debug":"CreamCloud/Multimedia",false,item->bytes,drive_elapsed_since(item_started),"drive",NULL);
        }
        if (!drive_running()) result = CURLE_ABORTED_BY_CALLBACK;
        return;
    }
    struct stat archive_size;
    if (stat(upload_path,&archive_size)==0 && archive_size.st_size>SAVE_ARCHIVE_LIMIT) {
        result=CURLE_READ_ERROR;
        snprintf(prepare_error,sizeof(prepare_error),"El ZIP supera el tamaño admitido por Wii U.");
        return;
    }
    BackupInfo info;
    if (!backup_read_game(upload_path,upload_selection.title_id,&info)) {
        result = CURLE_READ_ERROR;
        snprintf(prepare_error,sizeof(prepare_error),"La copia en SD no pasó la validación del respaldo.");
        return;
    }
    if(slot_active&&*slot_scope&&!console_upload.account&&!console_upload.game_count){
        bool matched=!info.multiple_games&&info.title_id==console_upload.game.title_id&&info.count==console_upload.count;
        for(size_t i=0;matched&&i<console_upload.count;i++){
            bool found=false;for(size_t j=0;j<info.count;j++)found|=info.profiles[j].id==console_upload.profiles[i].id;
            if(!found)matched=false;}
        if(!matched){result=CURLE_BAD_FUNCTION_ARGUMENT;snprintf(prepare_error,sizeof(prepare_error),"%s",cc_text(CC_TX_SLOT_STALE));return;}
    }
    if (info.multiple_games && !upload_selection.count)
        snprintf(info.title, sizeof(info.title), "Respaldo múltiple");
    unsigned files = 0;
    if (!backup_read(upload_path,NULL,upload_measure,&files)) {
        result = drive_running() ? CURLE_READ_ERROR : CURLE_ABORTED_BY_CALLBACK;
        return;
    }
    atomic_store(&item_count, files);
    char games[160], label[160], tmp[120];
    if(slot_active&&slot_replacing){
        snprintf(games,sizeof(games),"%s",slot_target.parent);
        if(!slot_revision_label(games,label))return;
    }else if(!ensure_folder(parent,info.title,games))return;
    if (slot_active&&slot_replacing) { /* label above is a distinct sibling revision */ }
    else if (upload_slot_name[0]) {
        snprintf(label, sizeof(label), "%s", upload_slot_name);
        if (zip_name(label)) label[strlen(label)-4] = 0;
        cJSON *entries = children(games, false);
        if (!entries) return;
        char legacy[160];
        snprintf(legacy, sizeof(legacy), "%.155s.zip", label);
        bool duplicate = taken(entries, label, "") || taken(entries, legacy, "");
        cJSON_Delete(entries);
        if (duplicate) { result = CURLE_REMOTE_FILE_EXISTS; return; }
    } else {
        if (!default_slot(games, label)) return;
        label[strlen(label)-4] = 0;
    }
    if(slot_active)snprintf(slot_publish_parent,sizeof(slot_publish_parent),"%s",games);
    snprintf(tmp,sizeof(tmp),".Subiendo-%llx",(unsigned long long)OSGetTime());
    CloudTree *tree = calloc(1, sizeof(*tree));
    if (!tree) { result = CURLE_OUT_OF_MEMORY; return; }
    tree->archive = upload_path;
    char stage[240];
    snprintf(stage,sizeof(stage),"%s" CREAM_TEMP_DIR,mount_path);
    mkdir(stage,0777);
    snprintf(tree->part,sizeof(tree->part),"%s/drive-tree.part",stage);
    if (folder_create(games,tmp,"pending",&info,tree->root)) {
        bool complete = backup_read(upload_path,NULL,tree_upload,tree) && drive_running();
        if (!complete || !drive_running() || !set_folder_status(tree->root,label,&info,false)) {
            CURLcode failure = result == CURLE_OK ? CURLE_READ_ERROR : result;
            long code = http;
            bool cancelled = atomic_exchange(&cancel,false);
            if(!slot_active)set_folder_status(tree->root,NULL,NULL,true);
            if(slot_active&&!prepare_error[0])snprintf(prepare_error,sizeof(prepare_error),"%s",cc_text(slot_prepare_published?CC_TX_SLOT_UNCONFIRMED:CC_TX_SLOT_PENDING));
            if (cancelled) atomic_store(&cancel,true);
            result = failure;
            http = code;
        } else media_record_send_measured(NULL,info.title,"Google Drive","CreamCloud/Saves",false,total_bytes,drive_elapsed_since(transfer_started),"drive",NULL);
    }
    free(tree);
}

static void clear_console_upload(ConsoleUpload *upload)
{
    free(upload->games);
    memset(upload,0,sizeof(*upload));
}

static bool prepare_running(void)
{
    return !atomic_load(&cancel);
}

static bool measure_account_part(const char *path)
{
    struct stat info;
    if (stat(path, &info) != 0 || info.st_size <= 0 || info.st_size > DRIVE_DOWNLOAD_LIMIT) return false;
    total_bytes += (uint64_t)info.st_size;
    return true;
}

static void upload_account(void)
{
    char online[640], parent[160], pending[160], label[160], part_name[80], detail[180];
    unsigned long long stamp = (unsigned long long)OSGetTime();
    snprintf(online, sizeof(online), "%s.online", upload_path);
    const char *error = "No se pudo preparar la copia de la cuenta en la SD.";
    uint64_t free_bytes;
    if (sd_free_space(mount_path, &free_bytes) && free_bytes < 65536) {
        result = CURLE_WRITE_ERROR;
        snprintf(prepare_error, sizeof(prepare_error), "La SD no tiene espacio para preparar la cuenta.");
        return;
    }
    FILE *file = fopen(online, "w+b");
    bool prepared = file && archive_account(file, mount_path, console_upload.profiles, console_upload.count,
        console_upload.network,console_upload.account_online, prepare_running, true, &error, detail, sizeof(detail));
    if (file && fclose(file) != 0) prepared = false;
    bool saving_games = prepared && console_upload.game_count;
    if (saving_games) {
        error = "No se pudo preparar el ZIP de partidas.";
        file = fopen(upload_path, "wb");
        prepared = file && archive_save_many(file, console_upload.games, console_upload.game_count,
            console_upload.all_accounts ? NULL : console_upload.profiles, prepare_running, true, &error, detail, sizeof(detail));
        if (file && fclose(file) != 0) prepared = false;
    }
    if (!prepared) {
        result = prepare_running() ? CURLE_READ_ERROR : CURLE_ABORTED_BY_CALLBACK;
        snprintf(prepare_error, sizeof(prepare_error), "%s · %.100s", saving_games ? "Partidas" : "Cuenta online",
                 error ? error : "No se pudo cerrar el ZIP en la SD.");
    } else if (!measure_account_part(online) || (console_upload.game_count && !measure_account_part(upload_path))) {
        result = CURLE_READ_ERROR;
        snprintf(prepare_error, sizeof(prepare_error), "No se pudo leer el respaldo o supera el tamaño admitido por Wii U.");
    } else if (find_folder() && ensure_folder(folder_id, library_names[DRIVE_LIB_ACCOUNTS], parent)) {
        if(slot_active){
            if(slot_replacing){snprintf(parent,sizeof(parent),"%s",slot_target.parent);if(!slot_revision_label(parent,label))goto account_done;}
            else if(*upload_slot_name){snprintf(label,sizeof(label),"%s",upload_slot_name);cJSON *siblings=children(parent,false);if(!siblings)goto account_done;
                bool duplicate=taken(siblings,label,"");cJSON_Delete(siblings);if(duplicate){result=CURLE_REMOTE_FILE_EXISTS;goto account_done;}}
            else {if(!default_slot(parent,label))goto account_done;label[strlen(label)-4]=0;}
        }else snprintf(label,sizeof(label),"%.100s · %llx",upload_slot_name[0]?upload_slot_name:filename,stamp);
        if(slot_active)snprintf(slot_publish_parent,sizeof(slot_publish_parent),"%s",parent);
        snprintf(part_name, sizeof(part_name), ".Subiendo-%llx", stamp);
        atomic_store(&item_count, console_upload.game_count ? 2 : 1);
        if (folder_create(parent, part_name, "pending", NULL, pending)) {
            upload_zip(online, console_upload.account_online==ACCOUNT_ONLINE_INCLUDE?"Online.zip":"Profile.zip", pending, NULL);
            if (ok() && console_upload.game_count && drive_running())
                upload_zip(upload_path, "Partidas.zip", pending, NULL);
            if (!ok() || !drive_running() || !set_folder_status(pending, label, NULL, false)) {
                CURLcode failure = result == CURLE_OK ? CURLE_READ_ERROR : result;
                long code = http;
                if(!prepare_error[0]){
                    if(slot_active)snprintf(prepare_error,sizeof(prepare_error),"%s",cc_text(slot_prepare_published?CC_TX_SLOT_UNCONFIRMED:CC_TX_SLOT_PENDING));
                    else if(code==403)snprintf(prepare_error,sizeof(prepare_error),"Drive HTTP 403");
                }
                bool cancelled=atomic_exchange(&cancel,false);
                if(!slot_active)set_folder_status(pending,NULL,NULL,true);
                if (cancelled) atomic_store(&cancel, true);
                result = failure;
                http = code;
            } else media_record_send_measured(NULL,label,"Google Drive","CreamCloud/Cuentas",false,total_bytes,drive_elapsed_since(transfer_started),"drive",NULL);
        }
    }
account_done:
    remove(online);
    remove(upload_path);
}

static void upload_from_console(void)
{
    char archive_detail[180];
    const char *error = "No se pudo preparar el respaldo en la SD.";
    FILE *zip = fopen(upload_path, "wb");
    bool packed = zip && (console_upload.game_count ?
        archive_save_many(zip, console_upload.games, console_upload.game_count,
                          console_upload.count ? console_upload.profiles : NULL, prepare_running, false, &error, archive_detail, sizeof(archive_detail)) :
        archive_save(zip, &console_upload.game, console_upload.profiles,
                     console_upload.count, prepare_running, false, &error, archive_detail, sizeof(archive_detail)));
    if (zip && fclose(zip) != 0) packed = false;
    if (packed && prepare_running()) upload();
    else {
        result = prepare_running() ? CURLE_READ_ERROR : CURLE_ABORTED_BY_CALLBACK;
        snprintf(prepare_error, sizeof(prepare_error), "%s",
                 prepare_running() ? error : "Se canceló la preparación del respaldo.");
    }
    remove(upload_path);
}

static bool export_zip(void)
{
    char path[420], part[420], component[116], label[160];
    snprintf(label,sizeof(label),"%s",filename);
    char *extension = strrchr(label,'.');
    if (extension) *extension = 0;
    archive_component(component,sizeof(component),label);
    snprintf(path,sizeof(path),"%s" CREAM_BACKUP_DIR "/%s-%llx.zip",mount_path,component,(unsigned long long)OSGetTime());
    snprintf(part,sizeof(part),"%s" CREAM_TEMP_DIR "/.creamcloud-exportando.part",mount_path);
    bool ok = false;
    if (upload_selection.count) ok = backup_repack(NULL,opened_path,part,&upload_selection);
    else {
        FILE *input = fopen(opened_path,"rb");
        FILE *output = input ? fopen(part,"wb") : NULL;
        if (output) {
            unsigned char buffer[8192];
            size_t n;
            ok = true;
            while ((n = fread(buffer,1,sizeof(buffer),input))) {
                if (atomic_load(&cancel) || fwrite(buffer,1,n,output)!=n) { ok = false; break; }
            }
            if (fclose(output) != 0 || ferror(input)) ok = false;
        }
        if (input) fclose(input);
    }
    ok = ok && !atomic_load(&cancel) && rename(part,path)==0;
    if (!ok) remove(part);
    return ok;
}

static void session_path(char path[360], const char *suffix)
{
    snprintf(path,360,"%s" CREAM_CONFIG_DIR "/drive-session%s",mount_path,suffix);
}

static bool save_session(void)
{
    char path[360], pending[360];
    if (!*mount_path || !*refresh_token) return false;
    session_path(path,"");
    session_path(pending,".part");
    FILE *file = fopen(pending,"wb");
    if (!file) return false;
    bool written = fprintf(file,"%s\n%s\n",client,refresh_token) > 0;
    if (fclose(file) != 0) written = false;
    if (written && rename(pending,path) == 0) return true;
    remove(pending);
    return false;
}

static bool restore_session(void)
{
    char path[360], saved_client[sizeof(client)+2], saved_token[sizeof(refresh_token)+2];
    session_path(path,"");
    FILE *file = fopen(path,"rb");
    if (!file) return false;
    bool read = fgets(saved_client,sizeof(saved_client),file) &&
                fgets(saved_token,sizeof(saved_token),file) && fgetc(file) == EOF;
    fclose(file);
    if (!read || !strchr(saved_token,'\n')) return false;
    saved_client[strcspn(saved_client,"\r\n")] = 0;
    saved_token[strcspn(saved_token,"\r\n")] = 0;
    if (strcmp(saved_client,client) || !*saved_token ||
        strlen(saved_token) >= sizeof(refresh_token)) return false;
    strcpy(refresh_token,saved_token);
    token_expires = OSGetSystemTime();
    return true;
}

static bool refresh_access_token(void)
{
    if (*access_token && (!token_expires || OSGetSystemTime() < token_expires)) return true;
    if (!*refresh_token) { http = 401; result = CURLE_OK; return false; }
    CURL *curl = connection("https://oauth2.googleapis.com/token");
    if (!curl) return false;
    char *escaped = curl_easy_escape(curl,refresh_token,0);
    char *escaped_client=curl_easy_escape(curl,client,0),*escaped_secret=curl_easy_escape(curl,secret,0);
    char form[8192];
    if (!escaped||!escaped_client||!escaped_secret) {
        curl_free(escaped);curl_free(escaped_client);curl_free(escaped_secret);
        curl_easy_cleanup(curl); result = CURLE_OUT_OF_MEMORY; return false;
    }
    int n = snprintf(form,sizeof(form),"client_id=%s&client_secret=%s&refresh_token=%s&grant_type=refresh_token",
                     escaped_client,escaped_secret,escaped);
    curl_free(escaped);curl_free(escaped_client);curl_free(escaped_secret);
    if (n < 0 || (size_t)n >= sizeof(form)) { curl_easy_cleanup(curl); return false; }
    struct curl_slist *list=NULL;
    if(action==TRASH){
        list=curl_slist_append(NULL,"Accept: application/json");
        struct curl_slist *form_header=list?curl_slist_append(list,"Content-Type: application/x-www-form-urlencoded"):NULL;
        if(!form_header){curl_slist_free_all(list);curl_easy_cleanup(curl);result=CURLE_OUT_OF_MEMORY;return false;}
        list=form_header;curl_easy_setopt(curl,CURLOPT_HTTPHEADER,list);
    }
    curl_easy_setopt(curl,CURLOPT_POSTFIELDS,form);
    curl_easy_setopt(curl,CURLOPT_POSTFIELDSIZE,(long)n);
    perform(curl);
    curl_slist_free_all(list);
    curl_easy_cleanup(curl);
    if (!ok() || !field(response.body,"access_token",access_token,sizeof(access_token))) {
        token_expires = OSGetSystemTime();
        if (ok()) result = CURLE_WEIRD_SERVER_REPLY;
        return false;
    }
    if(action==TRASH){
        cJSON *token=trash_parse_response();
        const bool valid=cJSON_IsObject(token);
        const bool granted=valid&&cloud_trash_granted_scope(token);
        cJSON_Delete(token);
        if(!valid||!granted){
            /* Never dispatch a mutation with an explicitly read-only grant,
               or reuse a malformed token receipt. No scope is broadened. */
            *access_token=0;
            token_expires=OSGetSystemTime();
            result=valid?CURLE_LOGIN_DENIED:CURLE_WEIRD_SERVER_REPLY;
            trash_preflight_error=valid?CLOUD_TRASH_ERROR_APP:CLOUD_TRASH_ERROR_UNCONFIRMED;
            return false;
        }
    }
    long seconds = number("\"expires_in\"",3600);
    token_expires = OSGetSystemTime()+OSSecondsToTicks(seconds > 15 ? seconds-10 : seconds);
    return true;
}

static bool trash_prepare_session(void)
{
    /* The refresh path may fail locally without opening curl. Do not report
       a preceding operation's receipt as this trash attempt. */
    memset(&response,0,sizeof(response));
    trash_diagnostic=(CloudTrashDiagnostic){.stage=CLOUD_TRASH_STAGE_SESSION};
    if(!refresh_access_token()){trash_capture(CLOUD_TRASH_STAGE_SESSION);return false;}
    return true;
}

/* Scan only the app's local backups and received ZIP directories, and old
 * pre-restore ZIPs in the SD root. No cloud request or live save access. */
static bool scan_history_directory(const char *dirpath,int location,bool nested)
{
    DIR *dir=opendir(dirpath);
    if(!dir)return errno==ENOENT;
    bool success=true;
    struct dirent *item;
    while(drive_running() && (item=readdir(dir))) {
        if(++history_walk_count>8192){history_truncated=true;break;}
        if((history_walk_count&7)==0)OSSleepTicks(OSMillisecondsToTicks(cc_runtime_pressure()?4:1));
        const char *name=item->d_name;
        if(!*name || name[0]=='.' || strpbrk(name,"/\\:") || strlen(name)>=160)continue;
        char path[600];
        int len=snprintf(path,sizeof(path),"%s/%s",dirpath,name);
        if(len<0 || (size_t)len>=sizeof(path))continue;
        struct stat st;
        if(stat(path,&st)!=0){success=false;continue;}
        if(location==2 && !nested && S_ISDIR(st.st_mode) && safe_id(name) && strlen(name)==64) {
            if(!scan_history_directory(path,location,true))success=false;
            continue;
        }
        if(!S_ISREG(st.st_mode) || !zip_name(name) ||
           (location==0 && strncmp(name,"Antes de restaurar-",19)))continue;
        BackupInfo info;
        if(!backup_read_game(path,history_scan_scope.title,&info))continue;
        const unsigned origin_kind=location==2?BACKUP_ORIGIN_RECEIVED:backup_safety_origin(name,info.title_id);
        /* Root entries must be genuine pre-restore naming and exact ZIP title.
           Unknown-origin received/SD backups remain eligible; known safety
           copies from the other physical save location do not. */
        if((location==0&&origin_kind==BACKUP_ORIGIN_UNKNOWN)||!backup_scope_match(&history_scan_scope,info.title_id,origin_kind))continue;
        BackupVersion v={.game=info.title_id,.date=st.st_mtime,.bytes=st.st_size>0?(uint64_t)st.st_size:0,.origin=origin_kind};
        snprintf(v.path,sizeof(v.path),"%s",path);
        snprintf(v.name,sizeof(v.name),"%s",name);
        char origin[76];snprintf(origin,sizeof(origin),"%s",cc_text(CC_TX_GAME_BACKUP_BACKUP_ORIGIN));
        if(origin_kind==BACKUP_ORIGIN_SAFETY_USB||origin_kind==BACKUP_ORIGIN_SAFETY_MLC) {
            snprintf(origin,sizeof(origin),"%s",cc_text(origin_kind==BACKUP_ORIGIN_SAFETY_USB?CC_TX_GAME_BACKUP_SAFETY_USB:CC_TX_GAME_BACKUP_SAFETY_MLC));
        } else if(location==2 && nested) {
            char receipt[620];
            int n=snprintf(receipt,sizeof(receipt),"%s/origen.txt",dirpath);
            FILE *f=n>0&&(size_t)n<sizeof(receipt)?fopen(receipt,"r"):NULL;
            if(f) {
                if(fgets(origin,sizeof(origin),f))origin[strcspn(origin,"\r\n")]=0;
                fclose(f);
            }
        }
        time_t date=st.st_mtime;struct tm local;char date_text[24]="Sin fecha";
        if(date>0&&localtime_r(&date,&local)){
            strftime(date_text,sizeof(date_text),"%d/%m/%Y %H:%M",&local);
            strftime(v.day,sizeof(v.day),"%d/%m/%Y",&local);
            strftime(v.time,sizeof(v.time),"%H:%M",&local);
        }
        /* Preserve genuine ZIP metadata separately for the visual timeline.
         * The first account is an example when several are present, never
         * used to pick the restore target. */
        snprintf(v.title,sizeof(v.title),"%s",info.title);
        v.profiles=(unsigned)info.count;
        if(info.count){
            v.account_id=info.profiles[0].id;
            snprintf(v.account,sizeof(v.account),"%s",info.profiles[0].name);
        }
        char size_text[25];file_browser_size(size_text,sizeof(size_text),v.bytes);
        snprintf(v.summary,sizeof(v.summary),"%s · %s · %.47s · %.30s%s",date_text,size_text,origin,
                 info.profiles[0].name,info.count>1 ? " + perfiles":"");
        if(history_count==DRIVE_ENTRIES)history_truncated=true;
        backup_version_insert(history_versions,&history_count,DRIVE_ENTRIES,&v);
    }
    closedir(dir);
    return success && drive_running();
}

static bool scan_version_history(void)
{
    history_count=history_walk_count=0;history_truncated=false;
    if(history_scan_scope.title)(void)history_restore_blocked(mount_path,&history_incident_scan);
    history_recovery_scan_ready=history_scan_scope.title&&restore_recovery_review(mount_path,history_scan_scope.title,history_scan_scope.usb,&history_recovery_scan);
    char dir[420];
    int n=snprintf(dir,sizeof(dir),"%s" CREAM_BACKUP_DIR,mount_path);
    if(n<0||(size_t)n>=sizeof(dir))return false;
    bool ok=scan_history_directory(mount_path,0,false);
    if(drive_running())ok=scan_history_directory(dir,1,false)&&ok;
    if(drive_running())ok=scan_history_directory(received_dir,2,false)&&ok;
    return ok;
}

static void *run(void *unused)
{
    (void)unused;
    OSThread *background_thread=OSGetCurrentThread();
    OSSetThreadAffinity(background_thread,OS_THREAD_ATTRIB_AFFINITY_ANY);
    /* Bulk I/O and packing must not preempt audio or the interactive UI. */
    if(OSGetThreadPriority(background_thread)<23)OSSetThreadPriority(background_thread,23);
    result=CURLE_FAILED_INIT;
    http=0;
    prepare_error[0] = 0;
    if (action==TRASH?!trash_prepare_session():
        (((action >= UPLOAD && action < TRASH)||action==MII_LOOKUP||action==SLOT_CHOICES) && !refresh_access_token())) {
        atomic_store(&done,true);
        return NULL;
    }
    if(action==UPLOAD) {
        if (console_upload.account) upload_account();
        else if (console_upload.count || console_upload.game_count) upload_from_console();
        else upload();
    }
    else if(action==REPLACE_SLOT) update_slot();
    else if(action==LIST) list_drive();
    else if(action==SLOT_CHOICES) slot_discover();
    else if(action==MII_LOOKUP) read_cloud_mii_record(mii_job_id,&mii_pending);
    else if(action==DOWNLOAD) {
        completed_receipt[0] = 0;
        if (remote_account_online) {
            char output[320], path[380], part[390];
            bool offline=!strcmp(filename,"Profile.zip");
            snprintf(output,sizeof(output),"%s" CREAM_CONFIG_DIR "/%s",mount_path,offline?"Profiles":"Online");
            mkdir(output, 0777);
            snprintf(path,sizeof(path),"%s/%s-%llx.zip",output,offline?"Profile":"Online",(unsigned long long)OSGetTime());
            snprintf(part,sizeof(part),"%s.part",path);
            if (fetch_blob(selected_id,part) && rename(part,path) != 0) result = CURLE_WRITE_ERROR;
            remove(part);
        } else if (remote_kind == DRIVE_SAVE_FOLDER) download_tree();
        else if (remote_kind == DRIVE_MEDIA) {
            char path[350], digest[65];
            snprintf(path,sizeof(path),"%s" CREAM_TEMP_DIR "/.drive-media.part",mount_path);
            if (fetch_blob(selected_id,path) && (!digest_zip(path,digest) || !media_store(path,filename,digest,remote_source,"Google Drive",drive_elapsed_since(transfer_started))))
                result = CURLE_WRITE_ERROR;
            remove(path);
        } else download();
    }
    else if(action==RENAME || action==TRASH) mutate_file();
    else if(action==OPEN_BACKUP) {
        bool valid=backup_read_game(opened_path,inspect_game,&inspected);
        if(history_open_scope.title){
            valid=valid&&history_version_current(&history_open_version)&&inspected.title_id==history_open_scope.title&&
                backup_scope_match(&history_open_scope,inspected.title_id,history_open_version.origin)&&
                digest_zip(opened_path,history_open_digest)&&history_version_current(&history_open_version);
        }
        result=valid?CURLE_OK:CURLE_READ_ERROR;
    } else if (action == EXPORT) result = export_zip() ? CURLE_OK : CURLE_WRITE_ERROR;
    else if(action==VERSION_HISTORY) result=scan_version_history()?CURLE_OK:CURLE_READ_ERROR;
    else if(action==RESTORE_PREFLIGHT) {
        run_restore_preflight();
        if(!preflight.error&&history_open_scope.title){
            char digest[65];RestoreIncident fresh={0};
            if(history_restore_blocked(mount_path,&fresh))preflight.error=CC_TX_GAME_BACKUP_RECOVERY_OTHER;
            else if(!history_version_current(&history_open_version)||!digest_zip(opened_path,digest)||
                strcmp(digest,history_open_digest)||!history_version_current(&history_open_version))
                preflight.error=CC_TX_GAME_BACKUP_CHANGED;
        }
        if(!preflight.error &&
           !restore_describe(opened_path,preflight.title,preflight.usb,maps,map_count,preflight.previews,preflight.source_date))
            preflight.error=CC_TX_RESTORE_PREVIEW_FAILED;
    }
    else if(action==LOCAL_ACCOUNT_SCAN){
        for(size_t i=0;i<local_copy_count&&!atomic_load(&cancel);i++)
            restore_local_account(&local_copy_game,&local_copy_scan[i]);
    }
    else if(action==LOCAL_ACCOUNT_APPLY)
        local_copy_ok=restore_local_copy(mount_path,&local_copy_plan,&restore_result);
    else if(action==SCOPED_RECOVERY)
        restore_ok=restore_recovery_apply(mount_path,&history_recovery_approved,&restore_result);
    else if(action==VERSION_COMPARE) result=restore_compare(opened_path,view.backup.title_id,view.usb,maps,map_count,
                                                            &comparison_same)?CURLE_OK:CURLE_READ_ERROR;
    else if(action>=APPLY && action<=DISCARD) {
        if (action == APPLY) {
            char digest[65];RestoreIncident fresh={0};
            const bool blocked=history_open_scope.title&&history_restore_blocked(mount_path,&fresh);
            bool unchanged=!history_open_scope.title||
                (!blocked&&view.backup.title_id==history_open_scope.title&&view.usb==history_open_scope.usb&&map_count==1&&
                 history_version_current(&history_open_version)&&digest_zip(opened_path,digest)&&
                 !strcmp(digest,history_open_digest)&&history_version_current(&history_open_version));
            if(unchanged)restore_ok=restore_apply(mount_path,opened_path,view.backup.title_id,view.usb,maps,map_count,&restore_result);
            else{restore_ok=false;if(fresh.pending||fresh.can_retry)restore_result=fresh;
                 snprintf(restore_result.message,sizeof(restore_result.message),"%s",cc_text(fresh.pending||fresh.can_retry?CC_TX_GAME_BACKUP_RECOVERY_OTHER:CC_TX_GAME_BACKUP_CHANGED));}
        }
        else if (action == RECOVER) restore_recover(mount_path, &restore_result);
        else if (action == RETRY) restore_ok=restore_retry(mount_path, &restore_result);
        else restore_discard(mount_path, &restore_result);
    } else {
        CURL *curl=connection(action==CODE?"https://oauth2.googleapis.com/device/code":"https://oauth2.googleapis.com/token");
        if(curl) {
            char form[1500];
            char *escaped=curl_easy_escape(curl,device,0);
            if(action==CODE) snprintf(form,sizeof(form),"client_id=%s&scope=https%%3A%%2F%%2Fwww.googleapis.com%%2Fauth%%2Fdrive.file",client);
            else snprintf(form,sizeof(form),"client_id=%s&client_secret=%s&device_code=%s&grant_type=urn%%3Aietf%%3Aparams%%3Aoauth%%3Agrant-type%%3Adevice_code",client,secret,escaped?escaped:"");
            curl_free(escaped);
            curl_easy_setopt(curl,CURLOPT_POSTFIELDS,form);
            perform(curl);
            curl_easy_cleanup(curl);
        }
    }
    atomic_store(&done,true);
    return NULL;
}

static bool start(int job)
{
    if(active || (local_copy.phase!=LOCAL_COPY_CLOSED&&job!=LOCAL_ACCOUNT_SCAN&&job!=LOCAL_ACCOUNT_APPLY)) return false;
    drive_size_interrupt();
    home_menu_protect();
    action=job;
    if(job==TRASH){trash_confirmed=false;trash_already=false;trash_preflight_error=CLOUD_TRASH_ERROR_NONE;
        trash_diagnostic=(CloudTrashDiagnostic){0};view.trash_stage=CLOUD_TRASH_STAGE_NONE;view.trash_reply=CLOUD_TRASH_REPLY_NONE;
        atomic_store(&trash_patching,false);view.trash_checking=true;view.trash_already=false;
        view.trash_reason[0]=view.trash_status[0]=0;view.trash_message=CLOUD_TRASH_MSG_NONE;view.trash_error=CLOUD_TRASH_ERROR_NONE;view.trash_http=0;view.trash_transport=0;++view.trash_serial;}
    if(job==OPEN_BACKUP&&!drive_history_scoped())history_open_scope=(GameBackupScope){0};
    if(job==APPLY)view.restore_title_id=view.backup.title_id;
    else if(job==SCOPED_RECOVERY){view.restore_title_id=history_recovery_approved.title;view.usb=history_recovery_approved.usb;}
    else if(job==RETRY){
        view.restore_title_id=restore_result.title_id;view.usb=restore_result.usb;
    }
    if(job==APPLY || job==RETRY || job==OPEN_BACKUP || job==RESTORE_PREFLIGHT||job==SCOPED_RECOVERY)view.restore_finished=false;
    if(job==MII_LOOKUP) {memset(&mii_pending,0,sizeof(mii_pending));strcpy(mii_pending.id,mii_job_id);}
    if (job == APPLY || job == RETRY || job==VERSION_COMPARE || job==RESTORE_PREFLIGHT||
        job==LOCAL_ACCOUNT_SCAN||job==LOCAL_ACCOUNT_APPLY||job==SCOPED_RECOVERY) restore_clear_cancel();
    atomic_store(&done,false);atomic_store(&cancel,false);
    atomic_store(&transfer_pause_requested,false);atomic_store(&transfer_paused,false);atomic_store(&transfer_can_pause,false);
    view.transfer_paused=view.transfer_pause_requested=view.transfer_can_pause=false;
    if(job==UPLOAD||job==REPLACE_SLOT||job==DOWNLOAD)view.transfer_cancelling=false;
    view.transfer_elapsed_ms=0;transfer_started=OSGetSystemTime();
    atomic_store(&job_percent,0);
    atomic_store(&job_bytes,0);
    view.transfer_bytes = 0;
    atomic_store(&item_percent,0);
    atomic_store(&item_index,0);
    atomic_store(&item_count,0);
    total_bytes = sent_bytes = 0;
    last_progress_update = 0;
    item_name[0] = view.item_name[0] = 0;
    if (job == CODE) view.auth_error = false;
    view.percent = view.item_percent = view.item_index = view.item_count = 0;
    atomic_store(&media_display_index,(unsigned)media_cursor);
    active=pthread_create(&thread,NULL,run,NULL)==0;
    view.busy=active;
    view.restoring = active && (job == APPLY || job == RETRY || job==SCOPED_RECOVERY);
    if (job == UPLOAD || job == REPLACE_SLOT || job == DOWNLOAD) view.downloading = job == DOWNLOAD;
    view.transfer=active && (job == UPLOAD || job == REPLACE_SLOT || job == DOWNLOAD);
    if (job == DOWNLOAD || job == UPLOAD || job == REPLACE_SLOT) {
        view.transfer_outcome=active?1:3;
        snprintf(view.transfer_result,sizeof(view.transfer_result),"%s",active ? "" : "Error al iniciar la transferencia.");
        snprintf(view.transfer_label,sizeof(view.transfer_label),"%s · %.100s",
        job == DOWNLOAD ? "Descargando" : job == UPLOAD ? "Subiendo" : "Actualizando slot", filename);
    }
    if(job==TRASH){
        view.trash_state=active?CLOUD_TRASH_RUNNING:CLOUD_TRASH_FAILED;
        if(!active)view.trash_error=CLOUD_TRASH_ERROR_START;
        else snprintf(view.status,sizeof(view.status),"%s",cc_text(CC_TX_CLOUD_TRASH_ACTIVE));
    }
    if(!active) snprintf(view.status,sizeof(view.status),"No se pudo iniciar el trabajo de Drive.");
    return active;
}

static bool local_copy_focus_valid(size_t i){return local_copy_eligible(&local_copy,i);}
void drive_local_copy_move(int direction){
    if(!local_copy.count||!direction||(local_copy.phase!=LOCAL_COPY_SOURCE&&local_copy.phase!=LOCAL_COPY_TARGET))return;
    for(size_t i=0;i<local_copy.count;i++){
        local_copy.focus=(local_copy.focus+local_copy.count+(direction>0?1:local_copy.count-1))%local_copy.count;
        if(local_copy_focus_valid(local_copy.focus))break;
    }
}
void drive_local_copy_page(int direction){
    if(!direction||!local_copy.count||(local_copy.phase!=LOCAL_COPY_SOURCE&&local_copy.phase!=LOCAL_COPY_TARGET))return;
    size_t start=local_copy.focus/4*4;
    if(direction<0){if(!start)return;start-=4;}
    else{if(start+4>=local_copy.count)return;start+=4;}
    local_copy.focus=start;
    for(size_t i=start;i<start+4&&i<local_copy.count;i++)
        if(local_copy_focus_valid(i)){local_copy.focus=i;break;}
}
static void local_copy_first(void){local_copy.focus=local_copy.count?local_copy.count-1:0;drive_local_copy_move(1);}
void drive_local_copy_unavailable(const SaveExport *game){
    if(game&&local_copy.phase==LOCAL_COPY_CLOSED)local_copy=(LocalCopyView){.game=*game,.phase=LOCAL_COPY_RESULT,.error=CC_TX_LOCAL_COPY_BUSY};
}
bool drive_local_copy_begin(const SaveExport *game){
    if(!game||active||!mount_path[0]||view.restore.pending||view.restore.can_retry||
        (uint32_t)(game->title_id>>32)!=0x00050000)return false;
    local_copy=(LocalCopyView){.game=*game,.phase=LOCAL_COPY_SCAN,.source=LOCAL_COPY_ACCOUNTS,.target=LOCAL_COPY_ACCOUNTS};
    uint32_t ids[12];char names[12][64];size_t count=saves_accounts(ids,names);
    memset(local_copy_scan,0,sizeof(local_copy_scan));local_copy_count=0;
    for(size_t i=0;i<count&&i<LOCAL_COPY_ACCOUNTS;i++)if(ids[i]){
        bool duplicate=false;for(size_t j=0;j<local_copy_count;j++)duplicate|=local_copy_scan[j].id==ids[i];
        if(duplicate)continue;
        local_copy_scan[local_copy_count].id=ids[i];
        snprintf(local_copy_scan[local_copy_count].name,sizeof(local_copy_scan[0].name),"%s",names[i]);
        local_copy_count++;
    }
    local_copy_game=*game;
    if(local_copy_count<2||!start(LOCAL_ACCOUNT_SCAN)){
        local_copy.phase=LOCAL_COPY_RESULT;local_copy.error=local_copy_count<2?CC_TX_LOCAL_COPY_TWO:CC_TX_LOCAL_COPY_START_ERROR;
    }
    return true;
}
bool drive_local_copy_choose(size_t row){
    if(active||!local_copy_focus_valid(row))return false;
    if(local_copy.phase==LOCAL_COPY_SOURCE){
        local_copy.source=row;local_copy.target=LOCAL_COPY_ACCOUNTS;local_copy.phase=LOCAL_COPY_TARGET;local_copy_first();
    }else if(local_copy.phase==LOCAL_COPY_TARGET){
        local_copy.target=row;local_copy.phase=LOCAL_COPY_REVIEW;
    }else return false;
    return true;
}
bool drive_local_copy_confirm(void){
    if(active||view.restore.pending||view.restore.can_retry||!local_copy_make_plan(&local_copy,&local_copy_plan))return false;
    local_copy.phase=LOCAL_COPY_RUNNING;local_copy.stage=1;local_copy.progress=0;local_copy.cancel_requested=false;
    restore_result=(RestoreIncident){0};local_copy_ok=false;
    if(!start(LOCAL_ACCOUNT_APPLY)){local_copy.phase=LOCAL_COPY_RESULT;local_copy.error=CC_TX_LOCAL_COPY_START_ERROR;return false;}
    return true;
}
bool drive_local_copy_back(void){
    if(local_copy.phase==LOCAL_COPY_SCAN||local_copy.phase==LOCAL_COPY_RUNNING){
        if(!local_copy.cancel_requested){local_copy.cancel_requested=true;atomic_store(&cancel,true);restore_request_cancel();}
        return false;
    }
    if(local_copy.phase==LOCAL_COPY_TARGET){local_copy.phase=LOCAL_COPY_SOURCE;local_copy.focus=local_copy.source;local_copy.target=LOCAL_COPY_ACCOUNTS;return false;}
    if(local_copy.phase==LOCAL_COPY_REVIEW){local_copy.phase=LOCAL_COPY_TARGET;local_copy.focus=local_copy.target;local_copy.target=LOCAL_COPY_ACCOUNTS;return false;}
    local_copy=(LocalCopyView){0};return true;
}

static void cloud_copy_text(char *out,size_t capacity,const char *text);
static void slot_clear(void){slot_active=slot_replacing=slot_prepare_published=false;slot_scope[0]=slot_library_id[0]=slot_publish_parent[0]=0;memset(&slot_target,0,sizeof(slot_target));}
static bool prompt_scoped_upload(void);
static bool prompt_upload(void){return prompt_scoped_upload();}
static bool prompt_scoped_upload(void)
{
    if(active||view.upload_prompt||view.slot_chooser)return false;
    slot_clear();slot_active=true;view.slot_chooser=true;view.slot_loading=true;view.slot_confirm=false;
    view.slot_choices_error=view.slot_choices_more=false;view.slot_choice=view.slot_choice_count=0;
    slot_result_count=0;slot_result_more=false;view.page=DRIVE_CLOUD;view.detail=view.review=view.slot_source=view.slot_review=false;
    view.count=view.selected=0;folder_depth=0;view.folder[0]=0;
    cloud_library=console_upload.account?DRIVE_LIB_ACCOUNTS:DRIVE_LIB_SAVES;
    if(!start(SLOT_CHOICES)){view.slot_loading=false;view.slot_choices_error=true;}
    return true;
}
void drive_slot_move(int direction){if(view.slot_chooser&&!view.slot_loading&&!view.slot_confirm){size_t n=view.slot_choice_count+1;view.slot_choice=(view.slot_choice+n+(direction<0?n-1:1))%n;}}
void drive_slot_choose(size_t index){if(view.slot_chooser&&!view.slot_loading&&!view.slot_confirm&&index<=view.slot_choice_count)view.slot_choice=index;}
bool drive_slot_replacing(void){return slot_active&&slot_replacing;}
const char *drive_slot_previous_note(void){return drive_slot_replacing()?slot_target.note:"";}
bool drive_slot_accept(void){
    if(!view.slot_chooser||view.slot_loading)return false;
    if(view.slot_choice){if(!view.slot_confirm){view.slot_confirm=true;return true;}
        if(view.slot_choice>slot_result_count)return false;slot_target=slot_result[view.slot_choice-1];slot_replacing=true;}
    else slot_replacing=false;
    view.slot_chooser=view.slot_confirm=false;view.upload_prompt=true;return true;
}
bool drive_slot_back(void){
    if(!view.slot_chooser)return false;if(view.slot_confirm){view.slot_confirm=false;return true;}
    view.slot_chooser=view.slot_loading=false;
    if(active&&action==SLOT_CHOICES)atomic_store(&cancel,true);else{clear_console_upload(&console_upload);slot_clear();}
    return true;
}
void drive_cancel_upload_prompt(void)
{
    if(view.slot_chooser){view.slot_confirm=false;drive_slot_back();return;}
    if (!view.upload_prompt) return;
    view.upload_prompt = false;clear_console_upload(&console_upload);slot_clear();
}
void drive_confirm_upload(const char *name, const char *note)
{
    if (!view.upload_prompt) return;
    view.upload_prompt = false;
    snprintf(upload_slot_name, sizeof(upload_slot_name), "%s", slot_replacing?slot_target.label:name);
    size_t len = strlen(upload_slot_name);
    while (len && upload_slot_name[len - 1] == ' ') upload_slot_name[--len] = 0;
    size_t leading = strspn(upload_slot_name, " ");
    if (leading) memmove(upload_slot_name, upload_slot_name + leading, strlen(upload_slot_name + leading) + 1);
    if (*upload_slot_name&&!cc_slot_label_valid(upload_slot_name)){
        clear_console_upload(&console_upload);slot_clear();snprintf(view.status,sizeof(view.status),"%s",cc_text(CC_TX_SLOT_INVALID));return;
    }
    cc_slot_text(upload_slot_note,sizeof(upload_slot_note),note);
    if(console_upload.account){cloud_library=DRIVE_LIB_ACCOUNTS;view.page=DRIVE_CLOUD;view.folder[0]=0;folder_depth=view.selected=view.count=0;}
    if(!start(UPLOAD)){clear_console_upload(&console_upload);slot_clear();}
    else snprintf(view.status,sizeof(view.status),"Preparando la subida a Google Drive.");
}

void drive_invalidate_received(void)
{
    if (!received_index[0]) return;
    remove(received_index);
    atomic_fetch_add(&received_revision, 1);
    atomic_store(&new_receipt, true);
}

static bool received_basename(const char *name)
{
    return name[0] && name[0] != '.' && !strpbrk(name, "/\\:");
}

static bool received_entry_valid(const ReceivedEntry *entry)
{
    if (!memchr(entry->name, 0, sizeof(entry->name)) ||
        !memchr(entry->key, 0, sizeof(entry->key)) ||
        !memchr(entry->origin, 0, sizeof(entry->origin)) ||
        !memchr(entry->channel, 0, sizeof(entry->channel))) return false;
    return entry->kind == DRIVE_MEDIA ? received_basename(entry->key) :
           entry->kind == DRIVE_ZIP && zip_name(entry->name) && (!entry->key[0] || safe_id(entry->key));
}

static int newest_receipt(const void *left, const void *right)
{
    const ReceivedEntry *a = left, *b = right;
    if (a->date != b->date) return a->date > b->date ? -1 : 1;
    return strcmp(a->key, b->key);
}

static void add_received(const ReceivedEntry *entry)
{
    if (received_count < DRIVE_ENTRIES) {
        received[received_count++] = *entry;
        return;
    }
    size_t oldest = 0;
    for (size_t i = 1; i < received_count; ++i)
        if (newest_receipt(&received[i], &received[oldest]) > 0) oldest = i;
    if (newest_receipt(entry, &received[oldest]) < 0) received[oldest] = *entry;
}

static bool scan_received_dir(const char *directory, const char *parent, bool media)
{
    DIR *dir = opendir(directory);
    if (!dir) return errno == ENOENT;
    bool complete = true;
    struct dirent *item;
    while ((item = readdir(dir))) {
        const char *key = item->d_name;
        if (!received_basename(key) || strlen(key) >= sizeof(received[0].key)) continue;
        char path[600];
        snprintf(path, sizeof(path), "%s/%s", directory, key);
        struct stat info;
        if (stat(path, &info) != 0) { complete = false; continue; }
        if (!media && !parent) {
            if (S_ISDIR(info.st_mode)) {
                if (safe_id(key) && strlen(key) < sizeof(file_ids[0]))
                    complete = scan_received_dir(path, key, false) && complete;
                continue;
            }
        }
        if (!S_ISREG(info.st_mode) || (!media && !zip_name(key))) continue;
        ReceivedEntry entry = {.date = info.st_mtime, .kind = media ? DRIVE_MEDIA : DRIVE_ZIP};
        const char *name = key;
        if (media) {
            size_t prefix = strspn(key, "0123456789abcdef");
            if ((prefix == 16 || prefix == 64) && key[prefix] == '_') name += prefix + 1;
            snprintf(path, sizeof(path), "%s/.receipts/%s", directory, key);
        } else if (parent) snprintf(path, sizeof(path), "%s/origen.txt", directory);
        snprintf(entry.name, sizeof(entry.name), "%.159s", name);
        snprintf(entry.key, sizeof(entry.key), "%s", media ? key : parent ? parent : "");
        if (!media && !parent) {
            snprintf(entry.origin, sizeof(entry.origin), "Tarjeta SD");
            snprintf(entry.channel, sizeof(entry.channel), "ZIP");
        }
        FILE *receipt = (media || parent) ? fopen(path, "r") : NULL;
        if (receipt) {
            if (media && fgets(entry.channel, sizeof(entry.channel), receipt))
                entry.channel[strcspn(entry.channel, "\r\n")] = 0;
            if (fgets(entry.origin, sizeof(entry.origin), receipt))
                entry.origin[strcspn(entry.origin, "\r\n")] = 0;
            char timing[64];unsigned long long ms;
            if(fgets(timing,sizeof(timing),receipt)&&sscanf(timing,"elapsed_ms=%llu",&ms)==1)
                entry.elapsed_ms=(uint64_t)ms;
            fclose(receipt);
        }
        add_received(&entry);
    }
    closedir(dir);
    return complete;
}

typedef struct {
    uint32_t version, count;
    int64_t saves_modified, media_modified;
} ReceivedIndex;

static int64_t directory_modified(const char *path)
{
    struct stat info;
    return stat(path, &info) == 0 ? info.st_mtime : -1;
}

static bool load_received_index(const ReceivedIndex *expected)
{
    FILE *file = fopen(received_index, "rb");
    if (!file) return false;
    ReceivedIndex stored;
    bool valid = fread(&stored, sizeof(stored), 1, file) == 1 &&
        stored.version == expected->version && stored.count <= DRIVE_ENTRIES &&
        stored.saves_modified == expected->saves_modified && stored.media_modified == expected->media_modified &&
        fread(received, sizeof(*received), stored.count, file) == stored.count &&
        fgetc(file) == EOF && !ferror(file);
    fclose(file);
    if (!valid) return false;
    for (size_t i = 0; i < stored.count; ++i)
        if (!received_entry_valid(&received[i])) return false;
    received_count = stored.count;
    return true;
}

static void read_received(void)
{
    if (!received_index[0]) return;
    const unsigned revision = atomic_load(&received_revision);
    if (received_loaded && indexed_revision == revision) return;
    const ReceivedIndex expected = {3, 0, directory_modified(received_dir), directory_modified(received_media_dir)};
    if (!received_loaded && revision == 0 && load_received_index(&expected)) {
        received_loaded = true;
        return;
    }
    received_count = 0;
    bool saves_ok = scan_received_dir(received_dir, NULL, false);
    bool media_ok = scan_received_dir(received_media_dir, NULL, true);
    qsort(received, received_count, sizeof(*received), newest_receipt);
    indexed_revision = revision;
    received_loaded = saves_ok && media_ok;
    if (!received_loaded || revision != atomic_load(&received_revision)) return;

    char part[300];
    snprintf(part, sizeof(part), "%s.part", received_index);
    FILE *file = fopen(part, "wb");
    if (!file) return;
    ReceivedIndex saved = expected;
    saved.count = received_count;
    bool written = fwrite(&saved, sizeof(saved), 1, file) == 1 &&
                   fwrite(received, sizeof(*received), received_count, file) == received_count;
    if (fclose(file) == 0 && written && revision == atomic_load(&received_revision)) {
        if (rename(part, received_index) == 0) {
            if (revision != atomic_load(&received_revision)) remove(received_index);
            return;
        }
    }
    remove(part);
}

bool drive_activity_receipt(size_t ordinal,ActivityReceipt *r){
    if(!r||view.page!=DRIVE_RECEIVED||ordinal>=received_count)return false;
    const ReceivedEntry *e=&received[ordinal];
    *r=(ActivityReceipt){e->origin,e->key,e->channel,session_clock[ordinal]?session_clock[ordinal]:e->date,e->elapsed_ms};return true;
}
static void show_received(void)
{
    read_received();
    for (size_t i = 0; i < received_count; ++i) {
        const ReceivedEntry *entry = &received[i];
        strcpy(view.files[i], entry->name);
        view.kinds[i] = entry->kind;
        char hidden_host[16];activity_peer_name(entry->origin,view.uploaded_from[i],sizeof(view.uploaded_from[i]),hidden_host);
        view.sizes[i][0]=0;
        /* Read actual file size from the validated receipt path, never the archive payload. */
        char path[600];
        if(entry->kind==DRIVE_MEDIA)
            snprintf(path,sizeof(path),"%s/%s",received_media_dir,entry->key);
        else if(entry->key[0])
            snprintf(path,sizeof(path),"%s/%s/%s",received_dir,entry->key,entry->name);
        else snprintf(path,sizeof(path),"%s/%s",received_dir,entry->name);
        struct stat st;
        if(stat(path,&st)==0 && S_ISREG(st.st_mode) && st.st_size>=0)
            file_browser_size(view.sizes[i],sizeof(view.sizes[i]),(uint64_t)st.st_size);
        snprintf(file_ids[i], sizeof(file_ids[i]), "%.159s", entry->key);
        time_t time = entry->date;
        struct tm local;
        char date[32] = "";
        if (localtime_r(&time, &local)) strftime(date, sizeof(date), "%d/%m/%Y %H:%M", &local);
        snprintf(view.details[i], sizeof(view.details[i]), "%.75s%s%.20s · %s",
                 view.uploaded_from[i][0] ? view.uploaded_from[i] : (hidden_host[0] ? cc_text(CC_TX_LAN_DEVICE_0423) : "En la SD"),
                 entry->channel[0] ? " · " : "", entry->channel, date);
    }
    /* Resolve the bounded index once per refreshed catalog, not every frame. */
    pthread_mutex_lock(&session_rx_lock);session_rows_n=0;memset(session_clock,0,sizeof(session_clock));
    for(size_t i=0;i<received_count;++i)for(size_t k=0;k<session_keys_n;++k)
        if(!strcmp(received[i].key,session_keys[k].key)){session_rows[session_rows_n++]=i;session_clock[i]=session_keys[k].finished;break;}
    pthread_mutex_unlock(&session_rx_lock);
    view.count = received_count;
}

bool drive_take_received_media(void)
{
    bool opened = received_media_open;
    received_media_open = false;
    return opened;
}

static bool cloud_parse_bytes(const char *value,uint64_t *amount)
{
    return cloud_size_parse(value,amount);
}

static bool cloud_display_date(char out[21],const char *date)
{
    return cloud_normalize_utc(date,out);
}

static void cloud_copy_text(char *out,size_t capacity,const char *text)
{
    size_t n=strlen(text);
    if(n>=capacity) {
        n=capacity-1;
        while(n && ((unsigned char)text[n]&0xc0)==0x80)--n;
    }
    for(size_t i=0;i<n;++i)out[i]=(unsigned char)text[i]<32?' ':text[i];
    out[n]=0;
}

static bool cloud_entry_bytes(const cJSON *entry,uint64_t *bytes)
{
    /* Never substitute the app's upload-time estimate for actual file size. */
    return cloud_parse_bytes(string(entry,"size"),bytes);
}

const char *drive_cloud_size_caption(size_t row,bool full)
{
    if(row>=view.count)return cc_text(CC_TX_SIZE_1011);
    if(view.size_state[row]==CC_SIZE_PARTIAL)return cc_text(full?CC_TX_CLOUD_SIZE_MIN_FULL:CC_TX_CLOUD_SIZE_MIN_SHORT);
    if(full&&view.size_directory[row]&&view.size_state[row]==CC_SIZE_KNOWN)
        return cc_text(CC_TX_CLOUD_SIZE_AGGREGATE);
    return cc_text(CC_TX_SIZE_1011);
}
const char *drive_cloud_size_value(size_t row)
{
    if(row>=view.count)return cc_text(CC_TX_UNAVAILABLE_0629);
    if(view.size_state[row]==CC_SIZE_PENDING)return cc_text(CC_TX_CLOUD_SIZE_CALCULATING);
    return view.sizes[row][0]?view.sizes[row]:cc_text(CC_TX_UNAVAILABLE_0629);
}

typedef struct {
    char id[160];
    unsigned count,slots;
    bool count_known;
} FolderMetadata;
static FolderMetadata listed_folders[12];
static unsigned next_listed_folder;
static void invalidate_listed_metadata(void)
{
    memset(listed_folders,0,sizeof(listed_folders));next_listed_folder=0;
    if(view.page==DRIVE_CLOUD)for(size_t i=0;i<view.count;i++){
        view.listed_contents[i]=false;view.contents_count[i]=view.slot_count[i]=0;
    }
}

static const FolderMetadata *known_folder(const char *id)
{
    if(*id)for(size_t i=0;i<sizeof(listed_folders)/sizeof(listed_folders[0]);++i)
        if(!strcmp(listed_folders[i].id,id))return &listed_folders[i];
    return NULL;
}

static void remember_listed_folder(const char *id)
{
    if(!*id)return;
    const FolderMetadata *old=known_folder(id);
    FolderMetadata *cached=old?&listed_folders[old-listed_folders]:
       &listed_folders[next_listed_folder++%(sizeof(listed_folders)/sizeof(listed_folders[0]))];
    FolderMetadata observed={0};
    snprintf(observed.id,sizeof(observed.id),"%s",id);
    observed.count_known=!remote_more;
    const cJSON *entry;
    cJSON_ArrayForEach(entry,remote_entries) {
        const char *kind=string(cJSON_GetObjectItemCaseSensitive(entry,"appProperties"),"kind");
        if(internal_metadata(entry)||pending_cloud_folder(entry)||!strcmp(kind,"pending"))continue;
        ++observed.count;
        if(!strcmp(kind,"save")||zip_name(string(entry,"name")))++observed.slots;
    }
    *cached=observed;
}

static void update_list(void)
{
    view.count = view.selected = 0;
    view.more_files = remote_more;
    cached_library=(int)cloud_library;
    snprintf(cached_folder_id,sizeof(cached_folder_id),"%s",folder_depth?folders[folder_depth-1].id:"");
    remember_listed_folder(cached_folder_id);
    const cJSON *entry;
    cJSON_ArrayForEach(entry, remote_entries) {
        const char *name = string(entry, "name"), *id = string(entry, "id");
        if (internal_metadata(entry) || pending_cloud_folder(entry) || !*name || !safe_id(id) || strlen(id) >= sizeof(file_ids[0])) continue;
        size_t i = view.count++;
        cloud_copy_text(view.files[i],sizeof(view.files[i]),name);
        strcpy(file_ids[i], id);
        cc_slot_text(view.slot_notes[i],sizeof(view.slot_notes[i]),string(entry,"description"));
        const cJSON *parent = cJSON_GetArrayItem(cJSON_GetObjectItemCaseSensitive(entry,"parents"),0);
        snprintf(file_parents[i],sizeof(file_parents[i]),"%s",
                 cJSON_IsString(parent) ? parent->valuestring : "root");
        const char *mime = string(entry, "mimeType");
        const cJSON *props = cJSON_GetObjectItemCaseSensitive(entry, "appProperties");
        cloud_copy_text(sources[i],sizeof(sources[i]),string(props,"uploadedFrom"));
        cloud_copy_text(view.uploaded_from[i],sizeof(view.uploaded_from[i]),sources[i]);
        cloud_copy_text(view.updated_from[i],sizeof(view.updated_from[i]),string(props,"updatedFrom"));
        view.drive_created[i]=!cloud_display_date(view.uploaded_utc[i],string(props,"uploadedAt")) &&
            cloud_display_date(view.uploaded_utc[i],string(entry,"createdTime"));
        cloud_display_date(view.modified_utc[i],string(entry,"modifiedTime"));
        cloud_display_date(view.updated_utc[i],string(props,"updatedAt"));
        const FolderMetadata *previous=known_folder(id);
        view.sizes[i][0]=0;
        view.listed_size[i]=false;
        view.size_directory[i]=!strcmp(mime,"application/vnd.google-apps.folder");
        view.size_state[i]=CC_SIZE_UNKNOWN;
        view.listed_contents[i]=previous && previous->count_known;
        view.contents_count[i]=previous?(unsigned short)previous->count:0;
        view.slot_count[i]=previous?(unsigned short)previous->slots:0;
        uint64_t bytes;
        if(view.size_directory[i]){
            const DriveSizeCache *cached=drive_size_known(id,OSGetSystemTime());
            if(cached)drive_size_apply(i,cached->result);
            else if(size_active&&!atomic_load(&size_cancel)&&size_job.generation==size_generation&&!strcmp(size_job.id,id))
                view.size_state[i]=CC_SIZE_PENDING;
        }else if(cloud_entry_bytes(entry,&bytes)){
            file_browser_size(view.sizes[i],sizeof(view.sizes[i]),bytes);
            view.size_state[i]=CC_SIZE_KNOWN;
        }
        const char *kind = string(props,"kind");
        if (!strcmp(kind,"pending")) { --view.count; continue; }
        view.title_ids[i] = strtoull(string(props,"titleId"),NULL,16);
        view.kinds[i] = !strcmp(kind,"save") ? DRIVE_SAVE_FOLDER :
                        !strcmp(mime, "application/vnd.google-apps.folder") ? DRIVE_FOLDER :
                        zip_name(name) ? DRIVE_ZIP : !strncmp(mime,"application/vnd.google-apps.",28) ? DRIVE_FILE : DRIVE_MEDIA;
        if (drive_cloud_media()) {
            if (view.kinds[i] == DRIVE_FOLDER) {
                snprintf(view.details[i],sizeof(view.details[i]),"Carpeta");
                continue;
            }
            if (view.kinds[i] != DRIVE_MEDIA) { --view.count; continue; }
            snprintf(view.details[i],sizeof(view.details[i]),"%.38s · %.45s",mime,
                     sources[i][0] ? sources[i] : "Drive");
            continue;
        }
        snprintf(view.details[i], sizeof(view.details[i]), "%s",
                 view.kinds[i] == DRIVE_FOLDER ? "Carpeta" : (view.kinds[i] == DRIVE_ZIP || view.kinds[i] == DRIVE_SAVE_FOLDER || view.kinds[i] == DRIVE_MEDIA) ?
                 (sources[i][0] ? sources[i] : "Respaldo ZIP") : "Archivo");
        if (view.kinds[i] == DRIVE_SAVE_FOLDER) {
            const char *description = string(entry, "description");
            const char *summary = description[0] ? description : string(entry,"slotSummary");
            snprintf(view.details[i],sizeof(view.details[i]),"%.95s · %.25s",
                     *summary ? summary : view.folder, sources[i][0] ? sources[i] : "Drive");
        }
    }
    if(reselect_on_up[0]) {
        for(size_t i=0;i<view.count;++i)
            if(!strcmp(file_ids[i],reselect_on_up)){view.selected=i;break;}
        reselect_on_up[0]=0;
    }
    cJSON_Delete(remote_entries);
    remote_entries = NULL;
}

void drive_refresh(void)
{
    if(view.slot_chooser||view.upload_prompt)return;
    if (active) return;
    if (view.page == DRIVE_CLOUD) {
        const char *requested=folder_depth?folders[folder_depth-1].id:"";
        /* Explicit reload of the current folder also refreshes its aggregates;
           entering or leaving a different directory retains the account cache. */
        if(cached_library==(int)cloud_library&&!strcmp(cached_folder_id,requested))drive_size_invalidate();
        if (cached_library!=(int)cloud_library || strcmp(cached_folder_id,requested))
            view.count=view.selected=0;
        snprintf(view.folder, sizeof(view.folder), "%s", folder_depth ? folders[folder_depth - 1].name : "");
        if (view.linked && start(LIST)) snprintf(view.status, sizeof(view.status), "Cargando carpeta…");
        return;
    }
    cached_library=-1;
    view.count = view.selected = 0;
    memset(view.details, 0, sizeof(view.details));
    if (view.page == DRIVE_RECEIVED) { view.folder[0] = 0; show_received(); return; }
    if(view.page==DRIVE_HISTORY) {
        view.folder[0]=0;view.more_files=false;view.history_recovery_ready=view.history_recovery_review=false;
        history_scan_scope=view.history_scope;
        if(start(VERSION_HISTORY))snprintf(view.status,sizeof(view.status),"%s",cc_text(CC_TX_GAME_BACKUP_SEARCH));
        else snprintf(view.status,sizeof(view.status),"%s",cc_text(CC_TX_GAME_BACKUP_CHANGED));
        return;
    }
    if (view.page == DRIVE_INCIDENTS) {
        if (view.restore.message[0]) {
            strcpy(view.files[view.count], "Restauración de guardados");
            snprintf(view.details[view.count++], sizeof(view.details[0]), "%.159s",
                     *view.restore.details ? view.restore.details : view.restore.message);
        }
        if (*incident) {
            strcpy(view.files[view.count], "Última incidencia de Drive");
            snprintf(view.details[view.count++], sizeof(view.details[0]), "%.149s", incident);
        }
        return;
    }
    if(!mount_path[0]) return;
    DIR *dir=opendir(mount_path);
    if(!dir) return;
    struct dirent *d;
    while(view.count<64 && (d=readdir(dir))) {
        const char *n=d->d_name;
        size_t len=strlen(n);
        if(*n=='.' || len<5 || len>=sizeof(view.files[0]) || strcasecmp(n+len-4,".zip")) continue;
        memcpy(view.files[view.count++],n,len+1);
    }
    closedir(dir);
}

static bool read_oauth_config(const char *path)
{
    char json[8192];
    FILE *file=fopen(path,"rb");
    if (!file) return false;
    size_t length=fread(json,1,sizeof(json)-1,file);
    bool complete=length>0 && fgetc(file)==EOF && !ferror(file);
    fclose(file);
    if (!complete) return false;
    json[length]=0;
    cJSON *document=cJSON_ParseWithOpts(json,NULL,true);
    const cJSON *credentials=cJSON_GetObjectItemCaseSensitive(document,"installed");
    if (!cJSON_IsObject(credentials)) credentials=document;
    const char *id=string(credentials,"client_id"), *key=string(credentials,"client_secret");
    const char *safe="ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789._-";
    size_t id_length=strspn(id,safe), key_length=strspn(key,safe);
    bool valid=id_length && id_length<sizeof(client) && !id[id_length] &&
               key_length && key_length<sizeof(secret) && !key[key_length];
    if (valid) {
        memcpy(client,id,id_length+1);
        memcpy(secret,key,key_length+1);
    }
    cJSON_Delete(document);
    return valid;
}

static void load_app_oauth(const char *executable)
{
    char configured[360];
    int size = snprintf(configured, sizeof(configured), "%s" CREAM_CONFIG_DIR "/creamcloud-wiiu-oauth.json", mount_path);
    if (size > 0 && (size_t)size < sizeof(configured) && read_oauth_config(configured)) return;
    const char *app_path=executable ? strstr(executable,"/wiiu/apps/") : NULL;
    const char *filename=app_path ? strrchr(app_path,'/') : NULL;
    const char *extension=filename ? strrchr(filename,'.') : NULL;
    char path[360];
    int length;
    if (filename && extension && !strstr(app_path,"/../") &&
        (!strcasecmp(extension,".wuhb") || !strcasecmp(extension,".rpx"))) {
        length=snprintf(path,sizeof(path),"%s%.*s/creamcloud-wiiu-oauth.json",
                        mount_path,(int)(filename-app_path),app_path);
    } else {
        length=snprintf(path,sizeof(path),"%s/wiiu/apps/Crema Cloud/creamcloud-wiiu-oauth.json",mount_path);
    }
    if (length > 0 && (size_t)length < sizeof(path) && read_oauth_config(path)) return;
    length = snprintf(path, sizeof(path), "%s" CREAM_APP_DIR "/creamcloud-wiiu-oauth.json", mount_path);
    if (length > 0 && (size_t)length < sizeof(path)) read_oauth_config(path);
}

void drive_init(const char *mount, const char *executable)
{
    snprintf(view.status,sizeof(view.status),"A  Vincular Google Drive");
    if(!mount) return;
    snprintf(mount_path,sizeof(mount_path),"%s",mount);
    drive_zone_init();
    snprintf(received_dir,sizeof(received_dir),"%s" CREAM_RECEIVED_DIR,mount);
    snprintf(received_media_dir,sizeof(received_media_dir),"%s" CREAM_MEDIA_DIR,mount);
    snprintf(received_index,sizeof(received_index),"%s" CREAM_SD_DIR "/.recibidos-v1",mount);
    load_app_oauth(executable);
    if (*client && restore_session()) {
        view.linked = true;
        view.page = DRIVE_CLOUD;
        snprintf(view.status,sizeof(view.status),"Sesión de Google Drive guardada.");
    }
    restore_inspect(mount_path,&view.restore);
    if (view.restore.pending || view.restore.can_retry) {
        view.page = DRIVE_INCIDENTS;
        drive_refresh();
    }
}

bool drive_can_browse_save(void)
{
    return !active && !view.detail && !view.pending && view.page == DRIVE_CLOUD &&
        view.selected < view.count && view.kinds[view.selected] == DRIVE_SAVE_FOLDER;
}

bool drive_open_cloud_folder(void)
{
    if(active || view.list_error || view.detail || view.pending || view.page!=DRIVE_CLOUD ||
       view.selected>=view.count)return false;
    const unsigned kind=view.kinds[view.selected];
    if(kind!=DRIVE_FOLDER && kind!=DRIVE_SAVE_FOLDER)return false;
    if(folder_depth==sizeof(folders)/sizeof(folders[0])) {
        snprintf(view.status,sizeof(view.status),"Se alcanzó el límite de carpetas anidadas.");
        return false;
    }
    reselect_on_up[0]=0;
    strcpy(folders[folder_depth].id,file_ids[view.selected]);
    strcpy(folders[folder_depth++].name,view.files[view.selected]);
    drive_refresh();
    return true;
}

void drive_browse_save(void)
{
    if(drive_can_browse_save())drive_open_cloud_folder();
}

void drive_action(void)
{
    if(active || view.pending) return;
    if (view.page == DRIVE_INCIDENTS) { drive_retry(); return; }
    if (view.page == DRIVE_CLOUD && view.selected < view.count) {
        if(view.list_error)return;
        if (view.kinds[view.selected] == DRIVE_FOLDER) {
            drive_open_cloud_folder();
            return;
        }
        if (view.kinds[view.selected] == DRIVE_FILE || (view.slot_source && view.kinds[view.selected] != DRIVE_ZIP && view.kinds[view.selected] != DRIVE_SAVE_FOLDER)) {
            snprintf(view.status, sizeof(view.status), "Selecciona un respaldo ZIP para descargar a Recibidos.");
            return;
        }
    }
    if(view.slot_source && view.page==DRIVE_CLOUD){drive_replace_slot();return;}
    if (view.page == DRIVE_RECEIVED || view.page==DRIVE_HISTORY) {
        if (view.detail && view.review) {
            if(drive_history_scoped()&&(history_open_scope.generation!=view.history_scope.generation||
                view.backup.title_id!=view.history_scope.title||view.usb!=view.history_scope.usb||
                map_count!=1||view.restore_destinations!=1||maps[0].source!=view.review_rows[0].source||
                maps[0].target!=view.review_rows[0].target)){
                view.review=false;snprintf(view.status,sizeof(view.status),"%s",cc_text(CC_TX_GAME_BACKUP_CHANGED));return;}
            if (!clone_all && !drive_history_scoped()) {
                map_count = 0;
                for (size_t i = 0; i < view.backup.count; ++i)
                    if (view.include[i]) maps[map_count++] = (RestoreMap){view.backup.profiles[i].id, view.targets[i]};
            }
            view.review = clone_all = false;
            restore_result = view.restore;
            if (start(APPLY)) snprintf(view.status, sizeof(view.status), "Preparando respaldo de todos los destinos…");
        } else if (!view.detail && view.selected < view.count) {
            view.sd_source=false;
            if(view.page==DRIVE_HISTORY) {
                const BackupVersion *v=&history_versions[view.selected];
                if(view.selected>=history_count||!history_version_current(v)||
                    !backup_scope_match(&view.history_scope,v->game,v->origin)||view.title_ids[view.selected]!=v->game){
                    drive_refresh();snprintf(view.status,sizeof(view.status),"%s",cc_text(CC_TX_GAME_BACKUP_CHANGED));return;}
                history_open_scope=view.history_scope;history_open_version=*v;history_open_digest[0]=0;
                snprintf(opened_path,sizeof(opened_path),"%s",v->path);
                inspect_game=v->game;
                if(start(OPEN_BACKUP))snprintf(view.status,sizeof(view.status),"Leyendo perfiles de la versión.");
                return;
            }
            const ReceivedEntry *entry = &received[view.selected];
            if (entry->kind == DRIVE_MEDIA) {
                MediaItem item = {.date = entry->date};
                snprintf(item.path, sizeof(item.path), "%s/%s", received_media_dir, entry->key);
                snprintf(item.name, sizeof(item.name), "%s", entry->name);
                snprintf(item.origin, sizeof(item.origin), "%s", entry->origin);
                snprintf(item.channel, sizeof(item.channel), "%.19s", entry->channel);
                received_media_open = media_open_received(&item);
                if (!received_media_open) {
                    drive_invalidate_received();
                    drive_refresh();
                    snprintf(view.status, sizeof(view.status), "El archivo ya no está en la SD.");
                }
                return;
            }
            if (entry->key[0])
                snprintf(opened_path, sizeof(opened_path), "%s/%s/%s", received_dir,
                         entry->key, entry->name);
            else
                snprintf(opened_path, sizeof(opened_path), "%s/%s", received_dir, entry->name);
            inspect_game = 0;
            if (start(OPEN_BACKUP)) snprintf(view.status, sizeof(view.status), "Leyendo juegos y perfiles del ZIP…");
        }
        return;
    }
    if(!view.linked) {
        if(!client[0] || !secret[0]) {
            snprintf(view.status,sizeof(view.status),"Guarda creamcloud-wiiu-oauth.json en wiiu/apps/Cream_Cloud/confi.");
            return;
        }
        if(start(CODE)) snprintf(view.status,sizeof(view.status),"Solicitando código a Google…");
    } else if(view.selected<view.count) {
        snprintf(filename,sizeof(filename),"%s",view.files[view.selected]);
        if (view.page == DRIVE_CLOUD) {
            strcpy(selected_id, file_ids[view.selected]);
            strcpy(remote_source, sources[view.selected]);
            remote_kind = view.kinds[view.selected];
            remote_account_online = remote_kind == DRIVE_ZIP && cloud_library == DRIVE_LIB_ACCOUNTS &&
                                    (!strcmp(filename, "Online.zip")||!strcmp(filename,"Profile.zip"));
            if (start(DOWNLOAD)) snprintf(view.status, sizeof(view.status), remote_kind == DRIVE_MEDIA ? "Descargando multimedia a la SD…" : "Descargando respaldo a Recibidos…");
        } else {
            snprintf(upload_path,sizeof(upload_path),"%s/%s",mount_path,filename);
            memset(&upload_selection,0,sizeof(upload_selection));
            clear_console_upload(&console_upload);
            media_upload = false;
            prompt_upload();
        }
    }
}

static int upload_feedback;
static struct { unsigned direction; char title[95], message[160]; } issue_event;

unsigned drive_take_issue(char *title, size_t title_cap, char *error, size_t error_cap)
{
    unsigned direction = issue_event.direction;
    if (!direction) return 0;
    snprintf(title,title_cap,"%s",issue_event.title);
    snprintf(error,error_cap,"%s",issue_event.message);
    issue_event.direction = 0;
    return direction;
}

int drive_take_upload_result(void)
{
    int value = upload_feedback;
    upload_feedback = 0;
    return value;
}

bool drive_tick(void)
{
    OSTime now=OSGetSystemTime();
    if(drive_size_publish(now))return true;
    if(dp_tick(now))return true;
    if (!active && atomic_exchange(&new_receipt, false)) {
        if (view.page == DRIVE_RECEIVED && !view.detail) drive_refresh();
        return true;
    }
    if(active && atomic_load(&done)) {
        pthread_join(thread,NULL);
        if(action==LOCAL_ACCOUNT_SCAN||action==LOCAL_ACCOUNT_APPLY){
            active=view.busy=false;
            if(action==LOCAL_ACCOUNT_SCAN){
                local_copy.count=local_copy_count;
                memcpy(local_copy.accounts,local_copy_scan,local_copy_count*sizeof(local_copy_scan[0]));
                if(atomic_load(&cancel)||local_copy_ready_count(&local_copy)<2){
                    local_copy.phase=LOCAL_COPY_RESULT;
                    local_copy.error=atomic_load(&cancel)?CC_TX_LOCAL_COPY_CANCELLED:CC_TX_LOCAL_COPY_TWO;
                }else{local_copy.phase=LOCAL_COPY_SOURCE;local_copy_first();}
            }else{
                view.restore=restore_result;local_copy.success=local_copy_ok;
                local_copy.phase=LOCAL_COPY_RESULT;local_copy.progress=local_copy_ok?100:restore_progress();
                if(!local_copy_ok && !restore_result.message[0])local_copy.error=CC_TX_LOCAL_COPY_FAILED;
                snprintf(local_copy.result,sizeof(local_copy.result),"%s",restore_result.message);
                snprintf(local_copy.backup,sizeof(local_copy.backup),"%s",restore_result.backup);
            }
            return true;
        }
        if(action==SLOT_CHOICES){
            active=view.busy=false;view.slot_loading=false;
            if(!view.slot_chooser){clear_console_upload(&console_upload);slot_clear();
                if(pending_library>=0){unsigned next=(unsigned)pending_library;pending_library=pending_page=-1;drive_library(next);}
                else if(pending_page>=0){unsigned next=(unsigned)pending_page;pending_page=-1;drive_show_page(next);}return true;}
            view.slot_choices_error=!ok();view.slot_choices_more=slot_result_more;
            view.slot_choice_count=ok()?slot_result_count:0;view.slot_choice=0;
            for(size_t i=0;i<view.slot_choice_count;i++){
                snprintf(view.slot_choices[i].label,sizeof(view.slot_choices[i].label),"%s",slot_result[i].label);
                snprintf(view.slot_choices[i].name,sizeof(view.slot_choices[i].name),"%s",slot_result[i].name);
                snprintf(view.slot_choices[i].note,sizeof(view.slot_choices[i].note),"%s",slot_result[i].note);
            }return true;
        }
        if(action==UPLOAD||action==REPLACE_SLOT||action==RENAME||action==TRASH)
            drive_size_invalidate(); /* even interrupted mutations may change metadata */
        if(setup_auth_discard && (action==CODE || action==TOKEN)){
            setup_auth_discard=false;view.busy=active=false;view.pending=false;
            *device=*access_token=*refresh_token=0;view.url[0]=view.code[0]=0;view.qr[0]=0;
            return true;
        }
        if(action==LIST && cloud_library==DRIVE_LIB_ACCOUNTS && !folder_depth && ok())
            memset(mii_cache,0,sizeof(mii_cache));
        if(action==MII_LOOKUP) {
            if(!atomic_load(&cancel)) {
                mii_cache[mii_cursor++ % (sizeof(mii_cache)/sizeof(mii_cache[0]))]=mii_pending;
            }
        }
        /* Only a retry of this exact failed snapshot can retire its error.
           On a repeated failure a fresh ticket below replaces the old attempt. */
        const bool was_retry=retrying_ticket!=0;
        if(retrying_ticket){
            if((action==DOWNLOAD || action==UPLOAD) && !atomic_load(&cancel) &&
               result!=CURLE_ABORTED_BY_CALLBACK)resolved_ticket=retrying_ticket;
            retrying_ticket=0;
        }
        const bool go_up=action==LIST && pending_cloud_back && pending_library<0 && pending_page<0;
        pending_cloud_back=false;
        if(go_up) {
            active=view.busy=false;
            drive_back();
            return true;
        }
        if (action == LIST && pending_library >= 0 && pending_page == DRIVE_CLOUD) {
            active = view.busy = false;
            cloud_library = (unsigned)pending_library;
            pending_library = pending_page = -1;
            folder_depth = 0;
            drive_refresh();
            return true;
        }
        if ((action == UPLOAD || action == REPLACE_SLOT) && !atomic_load(&cancel) &&
            result != CURLE_ABORTED_BY_CALLBACK) upload_feedback = ok() ? 1 : -1;
        if (view.transfer) {
            if (ok()) view.percent = 100;
            const bool cancelled = atomic_load(&cancel) || result == CURLE_ABORTED_BY_CALLBACK;
            view.transfer_outcome=ok()?2:cancelled?4:3;
            if (action == UPLOAD && media_upload && media_total) {
                unsigned i = atomic_load(&media_display_index);
                if (i < media_total) snprintf(view.transfer_label,sizeof(view.transfer_label),"Subiendo · %.100s",media_batch[i].name);
            }
            snprintf(view.transfer_result,sizeof(view.transfer_result),"%s",ok() ? (action == DOWNLOAD ? "Descarga completada · 100%" : "Subida completada · 100%") :
                     cancelled ? "Cancelada" :
                     (result == CURLE_COULDNT_CONNECT || result == CURLE_RECV_ERROR || result == CURLE_SEND_ERROR ||
                      result == CURLE_OPERATION_TIMEDOUT) ? "Se perdió la conexión con Drive" : "Error de transferencia");
        }
        if(action==TRASH){
            view.trash_state=trash_confirmed&&ok()?CLOUD_TRASH_OK:CLOUD_TRASH_FAILED;
            view.trash_http=trash_diagnostic.http;
            view.trash_transport=(int)result;
            view.trash_stage=trash_diagnostic.stage;view.trash_reply=trash_diagnostic.reply;
            view.trash_checking=false;view.trash_already=trash_already&&view.trash_state==CLOUD_TRASH_OK;
            if(view.trash_state==CLOUD_TRASH_FAILED){
                snprintf(view.trash_reason,sizeof(view.trash_reason),"%s",trash_diagnostic.reason);
                snprintf(view.trash_status,sizeof(view.trash_status),"%s",trash_diagnostic.status);
                view.trash_message=trash_diagnostic.message;
                const char *classified=cloud_trash_message_reason(trash_diagnostic.message);
                const char *reason=(!*view.trash_reason||!strcmp(view.trash_reason,"PERMISSION_DENIED")||!strcmp(view.trash_reason,"forbidden"))&&*classified?classified:view.trash_reason;
                view.trash_error=trash_preflight_error!=CLOUD_TRASH_ERROR_NONE?trash_preflight_error:
                    cloud_trash_error(http,result==CURLE_OK,atomic_load(&cancel)||
                    result==CURLE_ABORTED_BY_CALLBACK,reason);
            }
        }
        view.transfer_cancelling=false;
        active=view.busy=view.transfer=view.restoring=false;
        view.transfer_paused=view.transfer_pause_requested=view.transfer_can_pause=false;
        if(action==MII_LOOKUP) { /* Metadata lookup does not change the listing or transfer result. */
        } else if(action==VERSION_HISTORY) {
            if(view.page!=DRIVE_HISTORY||history_scan_scope.generation!=view.history_scope.generation||atomic_load(&cancel)){
                view.count=0;view.history_recovery_ready=false;
            }else{
            view.count=history_count;view.selected=0;view.more_files=history_truncated;
            view.history_recovery_ready=history_recovery_scan_ready;view.history_recovery=history_recovery_scan;
            if(history_scan_scope.title&&(history_incident_scan.pending||history_incident_scan.can_retry||view.restore.pending||view.restore.can_retry))view.restore=history_incident_scan;

            for(size_t i=0;i<history_count;++i) {
                snprintf(view.files[i],sizeof(view.files[i]),"%s",history_versions[i].name);
                snprintf(view.details[i],sizeof(view.details[i]),"%s",history_versions[i].summary);
                view.title_ids[i]=history_versions[i].game;view.history_origin[i]=(unsigned char)history_versions[i].origin;
                snprintf(view.history_titles[i],sizeof(view.history_titles[i]),"%s",history_versions[i].title);
                snprintf(view.history_days[i],sizeof(view.history_days[i]),"%s",history_versions[i].day);
                snprintf(view.history_times[i],sizeof(view.history_times[i]),"%s",history_versions[i].time);
                snprintf(view.history_accounts[i],sizeof(view.history_accounts[i]),"%s",history_versions[i].account);
                view.history_profiles[i]=(unsigned char)history_versions[i].profiles;
                view.history_account_ids[i]=history_versions[i].account_id;
                file_browser_size(view.sizes[i],sizeof(view.sizes[i]),history_versions[i].bytes);
                view.kinds[i]=DRIVE_ZIP;
            }
            snprintf(view.status,sizeof(view.status),result!=CURLE_OK ? "Lectura parcial de la SD." :
                     history_truncated ? "Últimas versiones disponibles · lista limitada." :
                     "%u versiones · de reciente a antigua.",(unsigned)view.count);
            }
        } else if(action==SCOPED_RECOVERY){
            view.restore=restore_result;view.history_recovery_review=view.history_recovery_ready=false;
            view.restore_finished=true;view.restore_failed=!restore_ok;
            snprintf(view.status,sizeof(view.status),"%s",view.restore.message);
        } else if(action==RESTORE_PREFLIGHT) {
            view.usb=preflight.usb;
            const char *volume=view.usb?"USB":cc_text(CC_TX_CONSOLE_0309);
            if(preflight.error || atomic_load(&cancel)) {
                view.review=clone_all=false; view.storage_summary[0]=0;
                if(preflight.error==CC_TX_RESTORE_MISSING)
                    snprintf(view.status,sizeof(view.status),cc_text(preflight.error),preflight.missing,volume);
                else if(preflight.error==CC_TX_RESTORE_SHARED_MISSING)
                    snprintf(view.status,sizeof(view.status),cc_text(preflight.error),volume);
                else snprintf(view.status,sizeof(view.status),"%s",cc_text(preflight.error?preflight.error:CC_TX_CANCEL_0254));
            } else {
                char available[24];file_browser_size(available,sizeof(available),preflight.free_bytes);
                snprintf(view.storage_summary,sizeof(view.storage_summary),cc_text(CC_TX_RESTORE_REVIEW_SUMMARY),
                    (unsigned)map_count,volume,available);
                view.restore_destinations=(unsigned)map_count;view.restore_cloned=clone_all;view.review_cursor=0;
                uint32_t ids[12];char names[12][64];size_t n=saves_accounts(ids,names);
                for(size_t i=0;i<map_count;++i){
                    const char *src="common", *dst=src;
                    for(size_t j=0;j<view.backup.count;++j)if(view.backup.profiles[j].id==maps[i].source){src=view.backup.profiles[j].name;break;}
                    for(size_t j=0;j<n;++j)if(ids[j]==maps[i].target){dst=names[j];break;}
                    snprintf(view.review_rows[i].from,sizeof(view.review_rows[i].from),"%s",src);
                    snprintf(view.review_rows[i].to,sizeof(view.review_rows[i].to),"%s",dst);
                    view.review_rows[i].source=maps[i].source;view.review_rows[i].target=maps[i].target;
                    view.review_rows[i].source_bytes=preflight.previews[i].source_bytes;
                    view.review_rows[i].destination_bytes=preflight.previews[i].destination_bytes;
                    view.review_rows[i].destination_known=preflight.previews[i].destination_known;
                    snprintf(view.review_rows[i].source_date,sizeof(view.review_rows[i].source_date),"%s",preflight.source_date);
                    snprintf(view.review_rows[i].destination_date,sizeof(view.review_rows[i].destination_date),"%s",
                        preflight.previews[i].destination_date);
                }
                view.review=true;
                snprintf(view.status,sizeof(view.status),"%s",cc_text(CC_TX_RESTORE_READY));
                if(preflight.history && !start(VERSION_COMPARE))view.review=clone_all=false;
            }
        } else if(action==VERSION_COMPARE) {
            if(result==CURLE_OK) {
                snprintf(view.status,sizeof(view.status),"%s · %u coinciden · %u diferentes · A restaura / B cancela",
                         view.usb ? "USB":"Consola",comparison_same,(unsigned)map_count-comparison_same);
            } else {
                view.review=clone_all=false;
                snprintf(view.status,sizeof(view.status),"No se pudo completar la comparación. Sin cambios.");
            }
        } else if (action >= APPLY && action<=DISCARD) {
            view.restore = restore_result;
            if(action==APPLY || action==RETRY){
                view.restore_finished=true;view.restore_failed=!restore_ok;
                if(restore_result.title_id){view.restore_title_id=restore_result.title_id;view.usb=restore_result.usb;}
            }
            if (*view.restore.message)
                snprintf(view.status, sizeof(view.status), "%.149s", view.restore.message);
            if (view.restore.pending || view.restore.can_retry) {
                issue_ticket=0;issue_event.direction = 1;
                snprintf(issue_event.title,sizeof(issue_event.title),"Restauración de partidas");
                snprintf(issue_event.message,sizeof(issue_event.message),"%s",view.restore.message);
                view.page = DRIVE_INCIDENTS;
                view.detail = view.review = false;
            }
            if (view.page == DRIVE_INCIDENTS) drive_refresh();
        } else if (action == EXPORT) {
            snprintf(view.status,sizeof(view.status), result == CURLE_OK ? "ZIP guardado en CreamCloud SD/Respaldos." :
                     "No se pudo exportar el ZIP. Revisa el espacio de la SD.");
        } else if (action == OPEN_BACKUP) {
            if(history_open_scope.title&&(!drive_history_scoped()||history_open_scope.generation!=view.history_scope.generation)){
                memset(&view.backup,0,sizeof(view.backup));view.detail=view.review=false;
            }else if (result == CURLE_OK) {
                view.backup = inspected;
                view.detail = true;
                view.review = false;
                view.profile = 0;
                view.usb = drive_history_scoped()?view.history_scope.usb:false;
                manual_storage=drive_history_scoped();view.create_profile=false;
                if(drive_history_scoped()){view.backup.game_count=1;view.backup.multiple_games=false;view.backup.games[0]=view.history_scope.title;}
                memset(view.include, 0, sizeof(view.include));
                memset(view.targets, 0, sizeof(view.targets));
                memset(view.target_labels, 0, sizeof(view.target_labels));
                for (size_t i = 0; i < view.backup.count; ++i) {
                    if (!view.backup.profiles[i].id)
                        strcpy(view.target_labels[i], "Datos compartidos");
                }
                saves_open();
                snprintf(view.status, sizeof(view.status), "Elige el perfil de origen y la cuenta de destino para restaurar.");
            } else {
                memset(&view.backup,0,sizeof(view.backup));
                const char *leaf=strrchr(opened_path,'/');
                snprintf(view.backup.title,sizeof(view.backup.title),"%s",leaf?leaf+1:opened_path);
                view.detail = true;
                view.review = false;
                snprintf(view.status,sizeof(view.status),"%s",cc_text(CC_TX_RESTORE_NOT_PORTABLE));
            }
        } else if(action==CODE && result==CURLE_OK && http==200 &&
           field(response.body,"device_code",device,sizeof(device)) &&
           field(response.body,"user_code",view.code,sizeof(view.code)) &&
           (field(response.body,"verification_url",view.url,sizeof(view.url)) ||
            field(response.body,"verification_uri",view.url,sizeof(view.url)))) {
            view.pending=true;
            unsigned char temporary[512];
            view.qr[0] = 0;
            qrcodegen_encodeText(view.url, temporary, view.qr, qrcodegen_Ecc_MEDIUM,
                                 1, 8, qrcodegen_Mask_AUTO, true);
            interval=number("\"interval\"",5);
            expires=now+OSSecondsToTicks(number("\"expires_in\"",900));
            next_poll=now+OSSecondsToTicks(interval);
            snprintf(view.status,sizeof(view.status),"Introduce el código en tu teléfono o PC.");
        } else if(action==TOKEN && result==CURLE_OK && http==200 &&
                  field(response.body,"access_token",access_token,sizeof(access_token))) {
            drive_size_invalidate();
            memset(mii_cache,0,sizeof(mii_cache));cached_library=-1;cached_folder_id[0]=0;
            dp_reset();
            view.pending=false;view.linked=!setup_auth_owned;
            field(response.body,"refresh_token",refresh_token,sizeof(refresh_token));
            long seconds = number("\"expires_in\"",3600);
            token_expires = now+OSSecondsToTicks(seconds > 15 ? seconds-10 : seconds);
            if(setup_auth_owned){setup_auth_ready=true;view.code[0]=view.url[0]=0;view.qr[0]=0;return true;}
            view.page = DRIVE_CLOUD;
            bool persisted = save_session();
            drive_refresh();
            if (!persisted) snprintf(view.status,sizeof(view.status),
                                      "Google Drive vinculado. No se pudo guardar la sesión en SD.");
        } else if(action==TOKEN && view.pending && now<expires &&
                  (strstr(response.body,"authorization_pending") || strstr(response.body,"slow_down"))) {
            if(strstr(response.body,"slow_down")) interval+=5;
            next_poll=now+OSSecondsToTicks(interval);
        } else if((action==UPLOAD || action==REPLACE_SLOT) && ok()) {
            failed = -1;
            snprintf(view.status,sizeof(view.status), action == UPLOAD ?
                     (media_upload ? "Multimedia guardada en Google Drive." : "Respaldo guardado en Google Drive.") :
                     "Slot actualizado en Google Drive.");
            if (action == REPLACE_SLOT)
                media_record_send_measured(NULL,filename,"Google Drive","CreamCloud/Saves",false,total_bytes,drive_elapsed_since(transfer_started),"drive",NULL);
            bool from_console = console_upload.count || console_upload.game_count;
            if (action == UPLOAD) {
                clear_console_upload(&console_upload);
                clear_console_upload(&failed_request.console);slot_clear();
            }
            if (view.page == DRIVE_CLOUD || from_console) drive_refresh();
        } else if((action==RENAME&&ok()) || (action==TRASH&&view.trash_state==CLOUD_TRASH_OK)) {
            const bool trashed=action==TRASH;
            snprintf(view.status,sizeof(view.status),"%s",action==RENAME?cc_tr("Nombre actualizado."):drive_trash_result_message());
            drive_refresh();
            /* A failed launch of the refreshed listing cannot expose the old
             * selected row as a fresh, user-actionable deletion target. */
            if(trashed&&!active)view.list_error=true;
        } else if(action==LIST && ok()) {
            view.list_error = false;
            update_list();
            if (ok()) {
                failed = -1;
                snprintf(view.status,sizeof(view.status), view.more_files ? "%u elementos mostrados · hay más" : "%u elementos de Drive", (unsigned)view.count);
            } else snprintf(view.status,sizeof(view.status),"Drive devolvió una lista que no se pudo leer.");
        } else if(action==DOWNLOAD && ok()) {
            ++view.downloaded;
            failed = -1;
            if (remote_account_online) {
                snprintf(view.status,sizeof(view.status),"%s",cc_text(!strcmp(filename,"Profile.zip")?CC_TX_PROFILE_LOCAL_ONLY:CC_TX_ONLINE_LOCAL_ONLY));
            } else if (remote_kind == DRIVE_MEDIA) {
                snprintf(view.status,sizeof(view.status),"Archivo disponible en Galería · Recibidos.");
                media_ready = true;
            } else {
                snprintf(view.status,sizeof(view.status),"Respaldo guardado en Recibidos.");
                /* The copy is available in Actividad > Recibidos. Stay in the
                 * selected Cloud folder; viewing the received backup is a separate action. */
                completed_receipt[0]=0;
            }
        } else if((action==UPLOAD||action==DOWNLOAD||action==REPLACE_SLOT) &&
                     (atomic_load(&cancel)||result==CURLE_ABORTED_BY_CALLBACK)) {
            /* A voluntary stop is not a failed operation to retry later.
             * The joined worker owns removal of its staging file. */
            if(action==UPLOAD){clear_console_upload(&console_upload);slot_clear();}
            media_upload=false;
            if(was_retry){failed=-1;failure_ticket=0;}
            snprintf(view.status,sizeof(view.status),"%s",cc_text(CC_TX_CLOUD_CANCELLED));
        } else {
            view.pending=false;
            if (action == LIST) view.list_error = true;
            if (action == CODE || action == TOKEN) view.auth_error = true;
            if (http == 401 && view.linked) token_expires = OSGetSystemTime();
            char oauth_error[48];
            if (http == 400 && field(response.body,"error",oauth_error,sizeof(oauth_error)) &&
                !strcmp(oauth_error,"invalid_grant") && view.linked) {
                char path[360];
                session_path(path,"");
                remove(path);
                drive_size_invalidate();memset(mii_cache,0,sizeof(mii_cache));
                cached_library=-1;cached_folder_id[0]=0;
                dp_reset();view.linked = false;
                folder_depth = 0;
                view.folder[0] = 0;
                *folder_id = *access_token = *refresh_token = 0;
                token_expires = 0;
            }
            if(action!=TRASH){
            char reason[96];
            if (slot_active || result != CURLE_OK || (!field(response.body,"error",reason,sizeof(reason)) &&
                                       !field(response.body,"message",reason,sizeof(reason)))) {
                snprintf(reason,sizeof(reason),"%s",result != CURLE_OK ?
                         curl_easy_strerror(result) : "Respuesta no confirmada");
            }
            snprintf(view.status,sizeof(view.status),"Drive · HTTP %ld · %s",http,reason);
            if (result == CURLE_PEER_FAILED_VERIFICATION)
                snprintf(view.status,sizeof(view.status),"Drive: fallo al verificar el certificado. Revisa la fecha y hora de la Wii U.");
            if (result == CURLE_SSL_CACERT_BADFILE || result == CURLE_SSL_CERTPROBLEM)
                snprintf(view.status,sizeof(view.status),"Drive: no se pudieron cargar los certificados de confianza.");
            if (result == CURLE_FILESIZE_EXCEEDED)
                snprintf(view.status,sizeof(view.status),"Espacio insuficiente en la SD para descargar el archivo.");
            if (prepare_error[0]) snprintf(view.status, sizeof(view.status), "%s", prepare_error);
            if (result == CURLE_REMOTE_FILE_EXISTS)
                snprintf(view.status,sizeof(view.status),"Ya existe un slot con ese nombre o una carpeta duplicada.");
            if (action == REPLACE_SLOT && result == CURLE_BAD_FUNCTION_ARGUMENT)
                snprintf(view.status,sizeof(view.status),"El respaldo y el slot deben pertenecer al mismo juego.");
            }
            if(action==TRASH){
                char diagnostic[125];
                drive_trash_diagnostic_label(diagnostic,sizeof(diagnostic));
                snprintf(view.status,sizeof(view.status),"%.100s: %.46s",diagnostic,drive_trash_result_message());
            }
            if (action == UPLOAD || action == REPLACE_SLOT || action == DOWNLOAD || action == LIST || action == RENAME || action == TRASH) {
                if ((action == UPLOAD || action == REPLACE_SLOT || action == DOWNLOAD) &&
                    !atomic_load(&cancel) && result != CURLE_ABORTED_BY_CALLBACK)
                    snprintf(view.transfer_result,sizeof(view.transfer_result),"Error · %.148s",view.status);
                failed = action;
                failure_ticket=++failure_sequence;issue_ticket=0;
                strcpy(incident, view.status);
                if (!atomic_load(&cancel) && result != CURLE_ABORTED_BY_CALLBACK) {
                    if((action==DOWNLOAD||action==UPLOAD)&&!slot_active)issue_ticket=failure_ticket;
                    issue_event.direction = action == DOWNLOAD ? 1 :
                                            (action == UPLOAD || action == REPLACE_SLOT) ? 2 : 3;
                    snprintf(issue_event.title,sizeof(issue_event.title),"Drive · %.79s",
                             issue_event.direction == 3 ? "Biblioteca" : slot_active?"Respaldo en Nube":filename);
                    snprintf(issue_event.message,sizeof(issue_event.message),"%s",view.status);
                }
                if(slot_active&&action==UPLOAD){
                    /* An uncertain publish may have succeeded. Never repeat a
                     * scoped mutation from a stale retry snapshot. New choice required. */
                    failed=-1;failure_ticket=issue_ticket=0;
                    clear_console_upload(&console_upload);clear_console_upload(&failed_request.console);slot_clear();
                }else{
                strcpy(failed_request.name, filename);
                strcpy(failed_request.id, selected_id);
                strcpy(failed_request.parent, selected_parent);
                strcpy(failed_request.upload, upload_path);
                strcpy(failed_request.source, slot_source_path);
                strcpy(failed_request.rename, new_name);
                strcpy(failed_request.slot_name, upload_slot_name);
                strcpy(failed_request.note, upload_slot_note);
                strcpy(failed_request.origin, remote_source);
                failed_request.upload_profiles = upload_selection;
                failed_request.kind = remote_kind;
                failed_request.account_online = remote_account_online;
                failed_request.media = action == UPLOAD && media_upload;
                if (failed_request.media) {
                    memcpy(failed_media,media_batch,media_total * sizeof(*media_batch));
                    failed_media_total = media_total;
                    failed_media_cursor = media_cursor;
                }
                clear_console_upload(&failed_request.console);
                if (action == UPLOAD) {
                    failed_request.console = console_upload;
                    console_upload = (ConsoleUpload){0};
                }
                failed_request.slot_profiles = slot_selection;
                failed_request.all = replace_slot_all;
                char path[360];
                snprintf(path,sizeof(path),"%s/creamcloud-drive-incidencia.txt",mount_path);
                FILE *log = fopen(path,"w");
                if (log) { fprintf(log,"%.100s\n%s\n",filename,incident); fclose(log); }
                }
            }
        }
        if (!active && pending_library >= 0 && pending_page == DRIVE_CLOUD) {
            cloud_library = (unsigned)pending_library;
            folder_depth = 0;
            view.detail = view.review = view.slot_source = view.slot_review = false;
        }
        if (!active) pending_library = -1;
        if (!active && pending_page >= 0) {
            view.page = (unsigned)pending_page;
            pending_page = -1;
            drive_refresh();
        }
        return true;
    }
    if(active&&action==LOCAL_ACCOUNT_APPLY){
        unsigned stage=restore_local_copy_stage(),value=stage>=2?restore_progress():0;if(!stage)stage=1;
        if(stage!=local_copy.stage||value!=local_copy.progress){local_copy.stage=stage;local_copy.progress=value;return true;}
        return false;
    }
    if(active&&action==LOCAL_ACCOUNT_SCAN)return false;
    /* Do not let idle Drive metadata jobs interrupt the explicit local
       choice while its catalogue/review remains visible. */
    if(local_copy.phase!=LOCAL_COPY_CLOSED)return false;
    if(active && action==TRASH && view.trash_checking && atomic_load(&trash_patching)){
        view.trash_checking=false;return true;
    }
    if (view.restoring) {
        unsigned value = restore_progress();
        if (value == view.percent) return false;
        view.percent = value;
        return true;
    }
    if (view.transfer && now - last_progress_update < OSMillisecondsToTicks(48)) return false;
    if (view.transfer) last_progress_update = now;
    if(view.transfer){
        bool pause=atomic_load(&transfer_paused),pending=atomic_load(&transfer_pause_requested),can=atomic_load(&transfer_can_pause);
        view.transfer_elapsed_ms=OSTicksToMilliseconds(now-transfer_started);
        if(view.transfer_paused!=pause||view.transfer_pause_requested!=pending||view.transfer_can_pause!=can){
            view.transfer_paused=pause;view.transfer_pause_requested=pending;view.transfer_can_pause=can;
            return true;
        }
    }
    unsigned percent = atomic_load(&job_percent);
    view.transfer_bytes = atomic_load(&job_bytes);
    if (view.transfer && action == UPLOAD && media_upload) {
        unsigned i = atomic_load(&media_display_index);
        if (i < media_total) {
            char label[150];
            snprintf(label,sizeof(label),"Subiendo %u/%u · %.100s",i+1,(unsigned)media_total,media_batch[i].name);
            if (strcmp(label,view.transfer_label)) {
                strcpy(view.transfer_label,label);
                view.percent = percent;
                return true;
            }
        }
    }
    unsigned part = atomic_load(&item_percent), index = atomic_load(&item_index), count = atomic_load(&item_count);
    if (view.transfer && (percent != view.percent || part != view.item_percent ||
                          index != view.item_index || count != view.item_count)) {
        view.percent = percent;
        if (index != view.item_index) {
            pthread_mutex_lock(&item_lock);
            snprintf(view.item_name, sizeof(view.item_name), "%s", item_name);
            view.item_index = atomic_load(&item_index);
            pthread_mutex_unlock(&item_lock);
            part = atomic_load(&item_percent);
        }
        view.item_percent = part;
        view.item_count = count;
        return true;
    }
    if(!active && view.page==DRIVE_CLOUD && view.linked && !view.list_error &&
       cloud_library==DRIVE_LIB_ACCOUNTS && !folder_depth && !view.detail &&
       !view.slot_review && !view.slot_chooser && !view.upload_prompt && pending_page<0 && pending_library<0 && view.count) {
        /* Fetch selected first, then nearby rows; max 16 in a bounded cache. */
        size_t first=view.selected>3?view.selected-3:0;
        size_t limit=first+4<view.count?first+4:view.count;
        for(size_t step=0;step<=limit-first;++step) {
            size_t i=step==0?view.selected:first+step-1;
            if(i>=view.count||view.kinds[i]!=DRIVE_FOLDER||known_mii(file_ids[i]))continue;
            snprintf(mii_job_id,sizeof(mii_job_id),"%s",file_ids[i]);
            if(start(MII_LOOKUP))return true;
            break;
        }
    }
    if(view.pending && !active && now>=next_poll) {
        if(now>=expires) {
            view.pending=false;
            snprintf(view.status,sizeof(view.status),"Código vencido. Pulsa A para generar otro.");
        } else if(!start(TOKEN)) view.pending=false;
        return true;
    }
    return drive_size_queue(now);
}

void drive_select(int direction)
{
    if (view.detail) {
        if(!active && view.review && view.restore_destinations) {
            size_t n=view.restore_destinations;
            view.review_cursor=(view.review_cursor+n+(direction>0?1:n-1))%n;
        } else if (!active && view.backup.count)
            view.profile = (view.profile + view.backup.count + (direction > 0 ? 1 : view.backup.count-1)) % view.backup.count;
        return;
    }
    if (view.count) drive_choose((view.selected+view.count+(direction>0?1:view.count-1))%view.count);
}

void drive_choose(size_t index)
{
    if(view.detail && view.review && !active && index<view.restore_destinations)view.review_cursor=index;
    else if (view.detail && !active && index < view.backup.count) view.profile = index;
    else if (!view.detail && index < view.count) {
        if (view.selected != index) {
            if(view.page==DRIVE_CLOUD&&size_active&&drive_size_folder(index)&&strcmp(size_job.id,file_ids[index]))drive_size_interrupt();
            if (view.page == DRIVE_INCIDENTS) view.review = false;
            view.slot_review = false;
        }
        view.selected = index;
    }
}

void drive_library(unsigned library)
{
    if (library >= DRIVE_LIB_COUNT||view.slot_chooser||view.upload_prompt) return;
    reselect_on_up[0]=0;
    pending_cloud_back=false;
    if (active) {
        pending_library = (int)library;
        pending_page = DRIVE_CLOUD;
        if (action == LIST) {
            atomic_store(&cancel, true);
            view.count = view.selected = 0;
            view.folder[0] = 0;
        }
        return;
    }
    cloud_library = library;
    folder_depth = 0;
    drive_show_page(DRIVE_CLOUD);
}

void drive_show_page(unsigned page)
{
    if (page > DRIVE_HISTORY || view.pending || view.upload_prompt || view.slot_chooser) return;
    if(page!=DRIVE_HISTORY&&view.history_scope.title)drive_leave_game_history();
    pending_cloud_back=false;
    if (active) {
        if (page == DRIVE_RECEIVED && view.transfer) {
            pending_page = pending_library = -1;
            view.page = DRIVE_RECEIVED;
            view.detail = view.review = view.slot_source = view.slot_review = false;
            view.folder[0] = 0;
            show_received();
        } else pending_page = (int)page;
        return;
    }
    view.detail = view.review = view.slot_source = view.slot_review = view.sd_source = false;
    view.page = page;
    drive_refresh();
}

bool drive_history_game(uint64_t title,bool usb,bool recovery,const char *name)
{
    if(!title||active||view.pending||view.slot_chooser||view.upload_prompt)return false;
    view.history_scope=(GameBackupScope){.title=title,.usb=usb,.recovery=recovery,.generation=++history_generation};
    snprintf(view.history_game_name,sizeof(view.history_game_name),"%s",name?name:"");
    view.history_recovery_ready=view.history_recovery_review=false;
    view.restore_finished=false;
    drive_show_page(DRIVE_HISTORY);return true;
}
bool drive_history_recovery(void){
    if(!drive_history_scoped()||active||view.detail||!view.history_recovery_ready)return false;
    if(!view.history_recovery_review){view.history_recovery_review=true;return true;}
    if(view.history_recovery.title!=view.history_scope.title||view.history_recovery.usb!=view.history_scope.usb)return false;
    history_recovery_approved=view.history_recovery;
    restore_result=(RestoreIncident){.pending=history_recovery_approved.pending,.can_retry=!history_recovery_approved.pending};restore_ok=false;
    view.history_recovery_review=false;
    return start(SCOPED_RECOVERY);
}

void drive_page(int direction)
{
    if(drive_history_scoped())return;
    if (view.detail) { drive_target(direction); return; }
    if (view.slot_source) { view.slot_source = view.slot_review = false; }
    if (view.pending) return;
    unsigned next = (view.page + (direction > 0 ? 1 : 3)) % 4;
    if (active) { pending_page = (int)next; return; }
    view.page = next;
    drive_refresh();
    if (next == DRIVE_INCIDENTS && *incident) strcpy(view.status, incident);
}

void drive_unlink(void)
{
    failure_ticket=0;
    if (active && action != TOKEN) return;
    if (active) {
        atomic_store(&cancel, true);
        pthread_join(thread, NULL);
        active = view.busy = false;
    }
    char path[360];
    if (*mount_path) {
        session_path(path,"");
        remove(path);
        session_path(path,".part");
        remove(path);
    }
    dp_reset();
    drive_size_invalidate();memset(mii_cache,0,sizeof(mii_cache));
    cached_library=-1;cached_folder_id[0]=0;
    view.pending = view.linked = view.auth_error = false;
    folder_depth = 0;
    view.folder[0] = 0;
    *folder_id = *access_token = *refresh_token = *device = 0;
    memset(library_ids,0,sizeof(library_ids));
    token_expires = 0;
    view.qr[0] = 0;
    view.page = DRIVE_LOCAL;
    drive_refresh();
    snprintf(view.status, sizeof(view.status), "Google Drive desvinculado.");
}

void drive_dismiss_restore(void){view.restore_finished=false;}

bool drive_retry_restore_result(void)
{
    if(active || drive_history_scoped() || !view.restore_finished || !view.restore_failed || view.restore.pending)return false;
    if(view.restore.can_retry){
        restore_result=view.restore;
        view.review=false;
        return start(RETRY);
    }
    if(!view.detail)return false;
    drive_prepare_restore(); /* Revalidate all destinations before trying a new transaction. */
    return !view.restore_finished;
}

static bool retry_saved_request(void);
void drive_retry(void)
{
    if (active) return;
    if (*view.restore.message && view.selected == 0) {
        restore_result = view.restore;
        if (view.restore.pending || view.restore.can_retry) {
            if (!view.review) {
                view.review = true;
                snprintf(view.status, sizeof(view.status), "%s", view.restore.pending ?
                         "A confirma recuperar los destinos indicados. Y cancela." :
                         "A otra vez confirma reintentar y reemplazar los mismos destinos.");
            } else {
                view.review = false;
                start(view.restore.pending ? RECOVER : RETRY);
            }
        }
        return;
    }
    (void)retry_saved_request();
}

unsigned drive_take_resolved_ticket(void){unsigned t=resolved_ticket;resolved_ticket=0;return t;}
unsigned drive_issue_ticket(void){return issue_ticket;}
bool drive_can_retry_ticket(unsigned ticket){
    return ticket && failure_ticket==ticket && view.linked && !active && !view.pending &&
        (failed==DOWNLOAD||failed==UPLOAD);
}
bool drive_retry_snapshot(unsigned ticket){
    return drive_can_retry_ticket(ticket)&&retry_saved_request();
}
static bool retry_saved_request(void){
    if (!view.linked || active || failed < 0) return false;
    int job = failed;
    if(job==TRASH){
        /* An ambiguous reply or refusal is not permission to repeat a mutation.
           Refresh, select the exact item again and confirm in the normal flow. */
        snprintf(view.status,sizeof(view.status),"%s",cc_text(CC_TX_TRASH_REVIEW_RETRY));
        return false;
    }
    strcpy(filename,failed_request.name);
    strcpy(selected_id,failed_request.id);
    strcpy(selected_parent,failed_request.parent);
    strcpy(upload_path,failed_request.upload);
    strcpy(slot_source_path,failed_request.source);
    strcpy(new_name,failed_request.rename);
    strcpy(upload_slot_name,failed_request.slot_name);
    strcpy(upload_slot_note,failed_request.note);
    strcpy(remote_source,failed_request.origin);
    upload_selection = failed_request.upload_profiles;
    remote_kind = failed_request.kind;
    remote_account_online = failed_request.account_online;
    media_upload = failed_request.media;
    if (media_upload) {
        media_total = failed_media_total;
        media_cursor = failed_media_cursor;
        memcpy(media_batch,failed_media,media_total * sizeof(*media_batch));
    }
    clear_console_upload(&console_upload);
    if (job == UPLOAD) {
        console_upload = failed_request.console;
        failed_request.console = (ConsoleUpload){0};
    }
    slot_selection = failed_request.slot_profiles;
    replace_slot_all = failed_request.all;
    view.page = job == UPLOAD ? DRIVE_LOCAL : DRIVE_CLOUD;
    if (start(job)) {retrying_ticket=failure_ticket;failure_ticket=0;snprintf(view.status, sizeof(view.status), "Reintentando la operación de Drive…");return true;}
    else if (job == UPLOAD) {
        failed_request.console = console_upload;
        console_upload = (ConsoleUpload){0};
    }
    return false;
}

const char *drive_cloud_item_id(size_t index)
{
    return view.linked&&view.page==DRIVE_CLOUD&&index<view.count&&safe_id(file_ids[index])?file_ids[index]:NULL;
}
static bool cloud_item_mutable(size_t index)
{
    return drive_cloud_item_id(index)&&!view.pending&&!view.slot_source&&!active&&!view.list_error&&!view.auth_error;
}
bool drive_cloud_item_can_rename(size_t index)
{
    return cloud_item_mutable(index)&&(view.kinds[index]==DRIVE_ZIP||view.kinds[index]==DRIVE_SAVE_FOLDER||view.kinds[index]==DRIVE_MEDIA);
}
bool drive_cloud_item_can_trash(size_t index)
{
    return cloud_item_mutable(index)&&(drive_cloud_item_can_rename(index)||view.kinds[index]==DRIVE_FOLDER||view.kinds[index]==DRIVE_FILE);
}
bool drive_name_available(void){return drive_cloud_item_can_rename(view.selected);}

void drive_rename(const char *name)
{
    if (!drive_name_available() || !name) return;
    while (*name == ' ') ++name;
    size_t n = strlen(name);
    while (n && name[n-1] == ' ') --n;
    if (!n || n > sizeof(new_name)-5 || *name == '.' || strpbrk(name, "/\\:\r\n")) {
        snprintf(view.status,sizeof(view.status),"Escribe un nombre válido para el slot.");
        return;
    }
    snprintf(new_name,sizeof(new_name),"%.*s%s",(int)n,name,view.kinds[view.selected] == DRIVE_ZIP ? ".zip" : "");
    strcpy(selected_id,file_ids[view.selected]);
    strcpy(selected_parent,file_parents[view.selected]);
    start(RENAME);
}

bool drive_trash_available(void){return drive_cloud_item_can_trash(view.selected);}

bool drive_trash(void)
{
    if (!drive_trash_available()) return false;
    const char *id = file_ids[view.selected];
    strcpy(selected_id,id);
    snprintf(selected_parent,sizeof(selected_parent),"%s",folder_depth?folders[folder_depth-1].id:library_ids[cloud_library]);
    trash_expected_folder=view.size_directory[view.selected];
    snprintf(filename,sizeof(filename),"%s",view.files[view.selected]);
    snprintf(view.trash_name,sizeof(view.trash_name),"%s",filename);
    start(TRASH);
    return true;
}

const char *drive_trash_result_message(void)
{
    if(view.trash_state==CLOUD_TRASH_OK)return cc_text(view.trash_already?CC_TX_TRASH_ALREADY:CC_TX_TRASH_CONFIRMED);
    if(view.trash_state==CLOUD_TRASH_RUNNING)return cc_text(CC_TX_CLOUD_TRASH_ACTIVE);
    switch(view.trash_error){
        case CLOUD_TRASH_ERROR_START:return cc_text(CC_TX_TRASH_START_ERROR);
        case CLOUD_TRASH_ERROR_PERMISSION:return cc_text(CC_TX_TRASH_PERMISSION);
        case CLOUD_TRASH_ERROR_APP:return cc_text(CC_TX_TRASH_APP_PERMISSION);
        case CLOUD_TRASH_ERROR_OWNER:return cc_text(CC_TX_TRASH_OWNER);
        case CLOUD_TRASH_ERROR_CAPABILITY:return cc_text(CC_TX_TRASH_CAPABILITY);
        case CLOUD_TRASH_ERROR_POLICY:return cc_text(CC_TX_TRASH_POLICY);
        case CLOUD_TRASH_ERROR_CHANGED:return cc_text(CC_TX_TRASH_CHANGED);
        case CLOUD_TRASH_ERROR_METADATA:return cc_text(CC_TX_TRASH_METADATA);
        case CLOUD_TRASH_ERROR_FORBIDDEN_UNKNOWN:return cc_text(CC_TX_TRASH_FORBIDDEN_UNKNOWN);
        case CLOUD_TRASH_ERROR_LIMIT:return cc_text(CC_TX_TRASH_LIMIT);
        case CLOUD_TRASH_ERROR_AUTH:return cc_text(CC_TX_TRASH_AUTH);
        case CLOUD_TRASH_ERROR_NOT_FOUND:return cc_text(CC_TX_TRASH_NOT_FOUND);
        case CLOUD_TRASH_ERROR_UNCONFIRMED:return cc_text(CC_TX_TRASH_UNCONFIRMED);
        default:return cc_text(CC_TX_TRASH_OTHER);
    }
}

const char *drive_trash_phase_label(void)
{
    switch(view.trash_stage){
        case CLOUD_TRASH_STAGE_SESSION:return cc_text(CC_TX_TRASH_STAGE_SESSION);
        case CLOUD_TRASH_STAGE_METADATA:return cc_text(CC_TX_TRASH_STAGE_METADATA);
        case CLOUD_TRASH_STAGE_PATCH:return cc_text(CC_TX_TRASH_STAGE_PATCH);
        case CLOUD_TRASH_STAGE_RECEIPT:return cc_text(CC_TX_TRASH_STAGE_RECEIPT);
        default:return cc_text(CC_TX_TRASH_START_ERROR);
    }
}

const char *drive_trash_reply_label(void)
{
    if(*view.trash_reason)return view.trash_reason;
    if(*view.trash_status)return view.trash_status;
    if(view.trash_http<400&&view.trash_error!=CLOUD_TRASH_ERROR_UNCONFIRMED)return "";
    switch(view.trash_reply){
        case CLOUD_TRASH_REPLY_EMPTY:return cc_text(CC_TX_TRASH_REPLY_EMPTY);
        case CLOUD_TRASH_REPLY_NON_JSON:return cc_text(CC_TX_TRASH_REPLY_NON_JSON);
        case CLOUD_TRASH_REPLY_JSON_UNKNOWN:return cc_text(CC_TX_TRASH_REPLY_UNKNOWN);
        case CLOUD_TRASH_REPLY_TRUNCATED:return cc_text(CC_TX_TRASH_REPLY_TRUNCATED);
        default:return "";
    }
}

const char *drive_trash_message_label(void)
{
    static const CcTextId messages[]={CC_TX_EMPTY,CC_TX_CLOUD_ERR_MSG_FORBIDDEN,CC_TX_CLOUD_ERR_MSG_SCOPE,
        CC_TX_CLOUD_ERR_MSG_ACCESS,CC_TX_CLOUD_ERR_MSG_POLICY,CC_TX_CLOUD_ERR_MSG_DISABLED,CC_TX_CLOUD_ERR_MSG_AUTH,
        CC_TX_CLOUD_ERR_MSG_QUOTA,CC_TX_CLOUD_ERR_MSG_OTHER};
    return view.trash_message<sizeof(messages)/sizeof(*messages)?cc_text(messages[view.trash_message]):"";
}

void drive_trash_diagnostic_label(char *out,size_t capacity)
{
    if(!capacity)return;
    char status[30]="";
    if(view.trash_http>0)snprintf(status,sizeof(status)," / HTTP %ld",view.trash_http);
    else if(view.trash_transport)snprintf(status,sizeof(status)," / CURL %d",view.trash_transport);
    const char *reply=drive_trash_reply_label();
    const char *canonical=*view.trash_status&&strcmp(reply,view.trash_status)?view.trash_status:"";
    /* Never append raw provider messages. */
    snprintf(out,capacity,"%s%s%s%s%s%s",drive_trash_phase_label(),status,*reply?" / ":"",reply,*canonical?" / ":"",canonical);
}

void drive_pick_slot_source(void)
{
    if(!view.linked||active||view.slot_chooser||view.upload_prompt||view.selected>=view.count||
       (view.page!=DRIVE_LOCAL&&!view.detail)||view.review)return;
    /* A locally received/legacy ZIP lacks trusted installation scope. Permit
       creating a distinct slot, not replacing a remotely selected object. */
    if(view.detail){drive_upload_opened();return;}
    snprintf(upload_path,sizeof(upload_path),"%s/%s",mount_path,view.files[view.selected]);
    snprintf(filename,sizeof(filename),"%s",view.files[view.selected]);
    clear_console_upload(&console_upload);memset(&upload_selection,0,sizeof(upload_selection));media_upload=false;prompt_upload();
}
void drive_replace_slot(void)
{
    view.slot_source=view.slot_review=false;
    snprintf(view.status,sizeof(view.status),"%s",cc_text(CC_TX_SLOT_STALE));
}

bool drive_setup_begin(void){
    if(view.linked || setup_auth_ready || view.pending || active || !client[0] || !secret[0])return false;
    setup_auth_discard=false;setup_auth_owned=true;
    if(start(CODE))return true;
    setup_auth_owned=false;return false;
}
bool drive_setup_ready(void){return view.linked || setup_auth_ready;}
bool drive_setup_finish(bool commit){
    if(!setup_auth_owned)return true;
    if(commit && setup_auth_ready){
        if(!save_session())return false;
        dp_next=0;dp_wanted=true;view.linked=true;setup_auth_ready=setup_auth_owned=false;return true;
    }
    dp_reset();setup_auth_ready=setup_auth_owned=false;view.pending=false;view.url[0]=view.code[0]=0;view.qr[0]=0;
    if(active && (action==CODE || action==TOKEN)){setup_auth_discard=true;atomic_store(&cancel,true);}
    else {*device=*access_token=*refresh_token=0;}
    return true;
}

void drive_link_for_upload(void)
{
    if (active) return;
    view.page = DRIVE_LOCAL;
    view.detail = view.review = false;
    drive_refresh();
    if (!view.pending) drive_action();
}

bool drive_upload_save(size_t game, size_t profile, bool all, const uint8_t *games,
                       const uint8_t *profiles, bool profile_backup)
{
    if (active || view.pending || view.upload_prompt || view.slot_chooser || !view.linked || !mount_path[0]) return false;
    clear_console_upload(&console_upload);
    media_upload = false;
    if (games || profile_backup) {
        size_t available = profile_backup ? saves_title_count() : saves_game_count();
        if (!available) return false;
        console_upload.games = calloc(available, sizeof(*console_upload.games));
        if (!console_upload.games) return false;
        for (size_t i = 0; i < available; ++i) {
            if (!profile_backup && !games[i]) continue;
            SaveExport *entry = &console_upload.games[console_upload.game_count];
            if (profile_backup ? saves_export_title(i, entry) : saves_export_selection(i, entry))
                ++console_upload.game_count;
        }
        if (!console_upload.game_count) {
            clear_console_upload(&console_upload);
            return false;
        }
        snprintf(console_upload.game.game, sizeof(console_upload.game.game), "Respaldo de %u juegos",
                 (unsigned)console_upload.game_count);
    } else if (!saves_export_info(game, &console_upload.game)) return false;
    const size_t count = saves_profile_count();
    for (size_t i = 0; !games && i < count && console_upload.count < ARCHIVE_PROFILES; ++i) {
        if (profile_backup ? i != profile : profiles ? !profiles[i] : !all && i != profile) continue;
        uint32_t id;
        const char *name;
        if (!saves_export_profile(i, &id, &name) || (profile_backup && !id)) continue;
        ArchiveProfile *entry = &console_upload.profiles[console_upload.count++];
        entry->id = id;
        snprintf(entry->name, sizeof(entry->name), "%s", name);
        if (profile_backup) snprintf(console_upload.game.game, sizeof(console_upload.game.game), "%s", name);
    }
    if (!games && !console_upload.count) {
        clear_console_upload(&console_upload);
        return false;
    }
    memset(&upload_selection, 0, sizeof(upload_selection));
    archive_component(filename, sizeof(filename) - 4, console_upload.game.game);
    strcat(filename, ".zip");
    char stage[240];
    snprintf(stage,sizeof(stage),"%s" CREAM_TEMP_DIR,mount_path);
    mkdir(stage,0777);
    snprintf(upload_path,sizeof(upload_path),"%s/drive-consola.part",stage);
    if(!prompt_scoped_upload()){clear_console_upload(&console_upload);return false;}
    return true;
}

bool drive_upload_accounts(size_t selection, bool full, const char *network, const uint8_t *marked,AccountOnlineChoice online)
{
    if(!account_online_valid(online))return false;
    if (active || view.pending || view.upload_prompt || view.slot_chooser || !view.linked || !mount_path[0]) return false;
    uint32_t ids[12];
    char names[12][64];
    size_t count = saves_accounts(ids, names);
    if (!count) return false;

    clear_console_upload(&console_upload);
    console_upload.account = true;
    console_upload.account_online = online;
    console_upload.all_accounts = selection >= count;
    console_upload.network = network;
    for (size_t i = 0; i < count; ++i) {
        if ((!console_upload.all_accounts && i != selection) || !ids[i]) continue;
        ArchiveProfile *profile = &console_upload.profiles[console_upload.count++];
        profile->id = ids[i];
        snprintf(profile->name, sizeof(profile->name), "%s", names[i]);
    }
    if (!console_upload.count) goto unavailable;
    if (full) {
        size_t titles = marked ? saves_game_count() : saves_title_count();
        if (!titles) goto unavailable;
        console_upload.games = calloc(titles, sizeof(*console_upload.games));
        if (!console_upload.games) goto unavailable;
        uint32_t id = console_upload.all_accounts ? 0 : console_upload.profiles[0].id;
        for (size_t i = 0; i < titles; ++i) {
            if (marked && !marked[i]) continue;
            SaveExport *game = &console_upload.games[console_upload.game_count];
            if (marked ? saves_export_selection(i, game) : saves_export_account_title(i, id, game))
                ++console_upload.game_count;
        }
        if (!console_upload.game_count && marked) goto unavailable;
    }
    snprintf(filename, sizeof(filename), "%s", console_upload.all_accounts ? "Cuentas Wii U" :
             console_upload.profiles[0].name);
    char stage[240];
    snprintf(stage, sizeof(stage), "%s" CREAM_TEMP_DIR, mount_path);
    mkdir(stage, 0777);
    snprintf(upload_path, sizeof(upload_path), "%s/.drive-account.zip", stage);
    memset(&upload_selection, 0, sizeof(upload_selection));
    media_upload = false;
    if(prompt_scoped_upload())return true;
unavailable:
    clear_console_upload(&console_upload);
    return false;
}

bool drive_upload_debug(const char *path,const char *name)
{
    char day[11];struct stat st;
    const char *dir=cc_dbg_packet(path,name,day);
    if(active||view.slot_chooser||view.upload_prompt||!view.linked||!dir || dir-path!=(ptrdiff_t)strlen(mount_path)||strncmp(path,mount_path,strlen(mount_path))||
       stat(path,&st)!=0||st.st_size<=0||st.st_size>128*1024)return false;
    clear_console_upload(&console_upload);
    media_batch[0]=(MediaItem){0};snprintf(media_batch[0].path,sizeof(media_batch[0].path),"%s",path);
    snprintf(media_batch[0].name,sizeof(media_batch[0].name),"%s",name);media_batch[0].bytes=(uint64_t)st.st_size;
    snprintf(filename,sizeof(filename),"%s",name);media_total=1;media_cursor=0;media_upload=true;
    return start(UPLOAD);
}

bool drive_upload_media(size_t selected, bool multiple,bool visible_drc)
{
    if (active || view.slot_chooser || view.upload_prompt || !view.linked || !mount_path[0] || media_mark_count() > sizeof(media_batch) / sizeof(media_batch[0])) return false;
    media_total = media_cursor = 0;
    for (size_t i = 0; i < media_count(); ++i) {
        if (multiple ? !media_marked(i) : i != selected) continue;
        if(media_screen_file(i,visible_drc && !multiple,&media_batch[media_total]))++media_total;
    }
    if (!media_total) return false;
    clear_console_upload(&console_upload);
    media_upload = true;
    snprintf(filename,sizeof(filename),"%s",media_batch[0].name);
    if (!start(UPLOAD)) return false;
    snprintf(view.status,sizeof(view.status),"Subiendo %u archivo(s) a Drive · Multimedia…", (unsigned)media_total);
    return true;
}

bool drive_take_media(void)
{
    bool ready = media_ready;
    media_ready = false;
    return ready;
}

void drive_upload_opened(void)
{
    if (!view.linked || active || !view.detail || view.review || !view.backup.count) return;
    strcpy(upload_path,opened_path);
    const char *leaf=strrchr(opened_path,'/');
    snprintf(filename,sizeof(filename),"%s",leaf?leaf+1:opened_path);
    drive_get_selection(&upload_selection);
    clear_console_upload(&console_upload);
    media_upload = false;
    prompt_upload();
}

void drive_export_opened(void)
{
    if (!view.detail || active || view.review || !view.backup.count) return;
    const char *leaf=strrchr(opened_path,'/');
    snprintf(filename,sizeof(filename),"%s",leaf?leaf+1:opened_path);
    if(!drive_get_selection(&upload_selection)){
        /* The context displays this focused source. Export that source only,
           never the entire account/online package or an unselected profile. */
        if(view.profile>=view.backup.count)return;
        upload_selection=view.backup;
        upload_selection.profiles[0]=view.backup.profiles[view.profile];
        upload_selection.count=1;
    }
    if (start(EXPORT)) snprintf(view.status,sizeof(view.status),"Exportando ZIP a la carpeta Respaldos…");
}

bool drive_get_selection(BackupInfo *selection)
{
    *selection = view.backup;
    selection->count = 0;
    if (!view.detail) return false;
    for (size_t i = 0; i < view.backup.count; ++i)
        if (view.include[i]) selection->profiles[selection->count++] = view.backup.profiles[i];
    return selection->count != 0;
}

const char *drive_opened_path(void)
{
    return !drive_history_scoped() && view.detail && view.backup.count && !view.review && !active ? opened_path : NULL;
}

void drive_back(void)
{
    if (active) {
        if(action==LIST && view.page==DRIVE_CLOUD && folder_depth && !view.slot_review) {
            pending_cloud_back=true;
            atomic_store(&cancel,true);
        } else if (action == APPLY || action == RETRY || action==VERSION_COMPARE || action==RESTORE_PREFLIGHT || action==SCOPED_RECOVERY) {
        atomic_store(&cancel,true);restore_request_cancel();
            snprintf(view.status, sizeof(view.status), "Cancelando y verificando el estado anterior…");
        } else if (action == EXPORT || action==VERSION_HISTORY || (action==OPEN_BACKUP&&drive_history_scoped())) {
            atomic_store(&cancel,true);
            snprintf(view.status,sizeof(view.status),"Cancelando transferencia de Drive…");
        }
        return;
    }
    if (view.page == DRIVE_CLOUD && folder_depth && !view.slot_review) {
        snprintf(reselect_on_up,sizeof(reselect_on_up),"%s",folders[folder_depth-1].id);
        --folder_depth;
        drive_refresh();
        return;
    }
    if (view.slot_source) {
        view.slot_source = view.slot_review = false;
        snprintf(view.status,sizeof(view.status),"Actualización del slot cancelada.");
        return;
    }
    if(view.history_recovery_review){view.history_recovery_review=false;return;}
    if (view.review) { view.review = clone_all = false; return; }
    if (!view.detail && view.page == DRIVE_INCIDENTS) view.page = DRIVE_RECEIVED;
    view.detail = view.sd_source = false;
    drive_refresh();
}

void drive_next_game(void)
{
    if (drive_history_scoped()||!view.detail || view.review || active || view.backup.game_count < 2) return;
    size_t i = 0;
    while (i < view.backup.game_count && view.backup.games[i] != view.backup.title_id) ++i;
    inspect_game = view.backup.games[(i+1) % view.backup.game_count];
    if (start(OPEN_BACKUP)) snprintf(view.status,sizeof(view.status),"Leyendo perfiles de otro juego…");
}

void drive_match_profiles(void)
{
    if(drive_history_scoped())return;
    if (!view.detail || view.review || active) return;
    uint32_t ids[12];
    char names[12][64];
    size_t count = saves_accounts(ids, names), matched = 0;
    for (size_t i = 0; i < view.backup.count; ++i) {
        const uint32_t source_id = view.backup.profiles[i].id;
        size_t match = count, options = 0;
        for (size_t j = 0; j < count && source_id; ++j)
            if (!strcasecmp(names[j],view.backup.profiles[i].name)) {
                match = j;
                ++options;
            }
        view.include[i] = !source_id || options == 1;
        view.targets[i] = source_id && options == 1 ? ids[match] : 0;
        snprintf(view.target_labels[i],sizeof(view.target_labels[i]),"%s",
            !source_id ? "Datos compartidos" : options == 1 ? names[match] : "");
        if (view.include[i]) ++matched;
    }
    snprintf(view.status,sizeof(view.status),"%u perfiles listos. Elige manualmente los destinos restantes.", (unsigned)matched);
}

bool drive_set_target(uint32_t id, const char *name)
{
    if (!view.detail || view.review || active || view.profile >= view.backup.count ||
        !view.backup.profiles[view.profile].id || !id) return false;
    if(drive_history_scoped()){
        uint32_t ids[12];char names[12][64];size_t n=saves_accounts(ids,names),i=0;
        for(;i<n&&ids[i]!=id;i++){}if(i>=n||strcmp(names[i],name))return false;
        memset(view.include,0,sizeof(view.include));memset(view.targets,0,sizeof(view.targets));memset(view.target_labels,0,sizeof(view.target_labels));
    }
    view.targets[view.profile] = id;
    snprintf(view.target_labels[view.profile],sizeof(view.target_labels[0]),"%.63s",name);
    view.include[view.profile] = true;
    return true;
}

bool drive_history_select_common(void){
    if(!drive_history_scoped()||active||!view.detail||view.review||view.profile>=view.backup.count||view.backup.profiles[view.profile].id)return false;
    memset(view.include,0,sizeof(view.include));memset(view.targets,0,sizeof(view.targets));memset(view.target_labels,0,sizeof(view.target_labels));
    view.include[view.profile]=true;snprintf(view.target_labels[view.profile],sizeof(view.target_labels[0]),"Datos compartidos");return true;
}

void drive_target(int direction)
{
    if(drive_history_scoped())return;
    if (!view.detail || view.review || active || !view.backup.profiles[view.profile].id) return;
    uint32_t ids[12];
    char names[12][64];
    size_t count = saves_accounts(ids, names);
    if (!count) return;
    size_t i = 0;
    while (i < count && ids[i] != view.targets[view.profile]) ++i;
    if (i < count) i = (i + count + (direction > 0 ? 1 : count-1)) % count;
    else if (direction < 0) i = count-1;
    else {
        for (i = 0; i < count && ids[i] != view.backup.profiles[view.profile].id; ++i) {}
        if (i == count) i = 0;
    }
    drive_set_target(ids[i],names[i]);
}

void drive_toggle_profile(void)
{
    if(drive_history_scoped())return;
    if (!view.detail || view.review || active) return;
    size_t i = view.profile;
    if (!view.include[i] && view.backup.profiles[i].id && !view.targets[i]) drive_target(1);
    else view.include[i] = !view.include[i];
}

static void run_restore_preflight(void)
{
    bool valid[2]={true,true};
    uint32_t first_missing[2]={0,0};
    RestoreStorage volumes[2]={{0}};
    for(size_t i=0;i<map_count;++i){
        if(atomic_load(&cancel) || !restore_probe(preflight.title,maps[i].target,volumes)){
            preflight.error=CC_TX_RESTORE_PROBE_FAILED;return;
        }
        for(unsigned v=0;v<2;++v){
            if(valid[v] && (!volumes[v].base || !volumes[v].target_data || volumes[v].target_dir!=1)){
                valid[v]=false;first_missing[v]=maps[i].target;
            }
        }
    }
    if(preflight.automatic){
        if(valid[0]!=valid[1])preflight.usb=valid[1];
        else if(volumes[0].installed!=volumes[1].installed)preflight.usb=volumes[1].installed;
    }
    unsigned v=preflight.usb;
    if(!valid[v]){
        preflight.missing=first_missing[v];
        preflight.error=preflight.missing?CC_TX_RESTORE_MISSING:CC_TX_RESTORE_SHARED_MISSING;
    }else if(!volumes[v].space_known)preflight.error=CC_TX_RESTORE_NO_ROOM;
    else preflight.free_bytes=volumes[v].free_bytes;
}

static void start_restore_preview(void)
{
    if(view.restore.pending || view.restore.can_retry){
        snprintf(view.status,sizeof(view.status),"%s",cc_text(CC_TX_RESTORE_RESOLVE_OLD));
        clone_all=false;return;
    }
    memset(&preflight,0,sizeof(preflight));
    preflight.title=view.backup.title_id;preflight.usb=view.usb;
    preflight.automatic=!manual_storage&&!drive_history_scoped();preflight.history=view.page==DRIVE_HISTORY;
    if(drive_history_scoped()){preflight.title=view.history_scope.title;preflight.usb=view.history_scope.usb;}
    view.review=false;view.create_profile=false;view.storage_summary[0]=0;
    if(!start(RESTORE_PREFLIGHT))clone_all=false;
    else snprintf(view.status,sizeof(view.status),"%s",cc_text(CC_TX_RESTORE_PREFLIGHT));
}

void drive_clone_all(void)
{
    if(drive_history_scoped())return;
    if (!view.detail || view.review || active || view.profile >= view.backup.count) return;
    uint32_t source = view.backup.profiles[view.profile].id;
    if (!source) {
        snprintf(view.status,sizeof(view.status),"Los datos compartidos se restauran por separado.");
        return;
    }
    uint32_t ids[12];
    char names[12][64];
    size_t count = saves_accounts(ids,names);
    if (!count) return;
    map_count = 0;
    for (size_t i = 0; i < count; ++i)
        if (ids[i]) maps[map_count++] = (RestoreMap){source,ids[i]};
    if (!map_count) return;
    clone_all=true;
    start_restore_preview();
}

void drive_prepare_restore(void)
{
    if (!view.detail || active) return;
    if (view.restore.pending) {
        snprintf(view.status, sizeof(view.status), "Completa la recuperación en Incidencias.");
        return;
    }
    size_t total = 0;
    for (size_t i = 0; i < view.backup.count; ++i) {
        if (!view.include[i]) continue;
        if(!view.backup.profiles[i].id!=!view.targets[i]){
            snprintf(view.status,sizeof(view.status),"%s",cc_text(CC_TX_RESTORE_TARGET_REQUIRED));return;
        }
        for (size_t j = 0; j < i; ++j) if (view.include[j] && view.targets[i] == view.targets[j]) {
            snprintf(view.status, sizeof(view.status), "Elige un destino diferente para cada perfil.");
            return;
        }
        ++total;
    }
    if(drive_history_scoped()&&(total!=1||view.backup.title_id!=view.history_scope.title||view.usb!=view.history_scope.usb)){
        snprintf(view.status,sizeof(view.status),"%s",cc_text(CC_TX_GAME_BACKUP_SELECT_PROFILE));return;
    }
    if (!total) {
        snprintf(view.status, sizeof(view.status), "Selecciona al menos un perfil y un destino.");
        return;
    }
    map_count=0;
    for(size_t i=0;i<view.backup.count;++i)
        if(view.include[i])maps[map_count++]=(RestoreMap){view.backup.profiles[i].id,view.targets[i]};
    clone_all=false;
    start_restore_preview();
}

void drive_storage(void)
{
    if(drive_history_scoped())return;
    if (view.detail && !view.review && !active) { view.usb = !view.usb; manual_storage = true; }
}

void drive_incident_discard(void)
{
    if (view.page != DRIVE_INCIDENTS || active) return;
    restore_result = view.restore;
    view.review = false;
    if (view.restore.pending && view.selected == 0) return;
    if (*view.restore.message && view.selected == 0) start(DISCARD);
    else {
        failed = -1;
        *incident = 0;
        drive_refresh();
    }
}

void drive_incident_log(void)
{
    if (view.page != DRIVE_INCIDENTS || active) return;
    RestoreIncident log = view.restore;
    if (!*view.restore.message || view.selected != 0) {
        snprintf(log.message, sizeof(log.message), "%s", incident);
        snprintf(log.details, sizeof(log.details), "Google Drive · %.120s",failed_request.name);
    }
    bool saved = restore_log(mount_path, &log);
    snprintf(view.status, sizeof(view.status), "%s", saved ? "Guardado en creamcloud-incidencia.txt." :
             "No se pudo guardar el registro en la SD.");
}

void drive_confirm_delete(void)
{
    if (!view.detail || view.review || active || view.sd_source) return;
    if (view.restore.pending || view.restore.can_retry || send_queue_uses_file(opened_path)) {
        snprintf(view.status, sizeof(view.status), "No se pudo quitar: revisa el archivo y las incidencias pendientes.");
        return;
    }
    drive_invalidate_received();
    if (remove(opened_path) != 0) {
        snprintf(view.status, sizeof(view.status), "No se pudo quitar el respaldo de la SD.");
        return;
    }
    drive_invalidate_received();
    view.detail = false;
    drive_refresh();
    snprintf(view.status, sizeof(view.status), "Copia local quitada de la SD.");
}

bool drive_lan_temporary(char *path, size_t capacity)
{
    if (!received_dir[0]) return false;
    mkdir(received_dir, 0777);
    int n = snprintf(path, capacity, "%s/.lan.part", received_dir);
    return n > 0 && (size_t)n < capacity;
}

int drive_lan_received(const char *path, const char *name, const char *digest, const char *source,uint64_t elapsed_ms)
{
    if (!zip_name(name) || !safe_id(digest) || strlen(digest) != 64) return 0;
    BackupInfo info;
    if (!backup_read(path, &info, NULL, NULL)) return 0;
    char origin[100];
    snprintf(origin,sizeof(origin),"%.80s · Red local",source);
    if (!save_receipt(path,name,digest,origin,elapsed_ms)) return -1;
    /* The old receipt may use a different filename for this digest: in that
     * case ordinary notice is safer than guessing a target. */
    char stored[600];
    int n=snprintf(stored,sizeof(stored),"%s/%s/%s",received_dir,digest,name);
    if(n>0 && (size_t)n<sizeof(stored))media_publish_received_backup(stored,name,origin,"LAN");
    new_receipt = true;
    return 1;
}

bool drive_open_sd_backup(const char *path)
{
    /* Only user-selected ZIPs from mounted SD. Inspection does not write
       game saves or account data; confirmation is still required. */
    const size_t root=strlen(mount_path);
    if(!path || active || view.pending || view.detail || view.page!=DRIVE_RECEIVED ||
       !root || strlen(path)>=sizeof(opened_path) || strncmp(path,mount_path,root))return false;
    const char *rel=path+root;
    if(*rel!='/' || strpbrk(rel,"\\:\r\n") || !zip_name(strrchr(rel,'/')+1))return false;
    for(const char *p=rel+1;*p;){
        const char *end=strchr(p,'/');size_t len=end?(size_t)(end-p):strlen(p);
        if(!len || *p=='.')return false;
        if(!end)break;
        p=end+1;
    }
    struct stat st;
    if(stat(path,&st)!=0 || !S_ISREG(st.st_mode) || st.st_size<=0 || st.st_size>128L*1024*1024)return false;
    snprintf(opened_path,sizeof(opened_path),"%s",path);
    inspect_game=0;view.sd_source=true;
    if(start(OPEN_BACKUP)){
        snprintf(view.status,sizeof(view.status),"%s",cc_text(CC_TX_RESTORE_OPEN_SD));
        return true;
    }
    view.sd_source=false;return false;
}

bool drive_open_received_identity(const MediaItem *item)
{
    if(!item || active || view.page!=DRIVE_RECEIVED || view.detail || !zip_name(item->name))return false;
    const size_t prefix=strlen(received_dir);
    if(!prefix || strncmp(item->path,received_dir,prefix) || item->path[prefix]!='/')return false;
    const char *relative=item->path+prefix+1;
    const char *name=strchr(relative,'/');
    if(!name || name-relative!=64 || strcmp(name+1,item->name) || !received_basename(item->name))return false;
    for(const char *p=relative;p<name;++p)if(!((*p>='0'&&*p<='9')||(*p>='a'&&*p<='f')))return false;
    struct stat st;
    if(stat(item->path,&st) || !S_ISREG(st.st_mode) || st.st_size<0 ||
       (uint64_t)st.st_size!=item->bytes || (int64_t)st.st_mtime!=item->date)return false;
    /* Select exact item and inspect only. Restoring still requires explicit
     * account/device mapping/review and recovery backup. */
    for(size_t i=0;i<view.count && i<received_count;++i) {
        if(received[i].kind==DRIVE_ZIP && !strncmp(received[i].key,relative,64) &&
           strlen(received[i].key)==64 && !strcmp(received[i].name,item->name)) {
            view.selected=i;view.sd_source=false;
            snprintf(opened_path,sizeof(opened_path),"%s",item->path);
            inspect_game=0;
            if(start(OPEN_BACKUP)){snprintf(view.status,sizeof(view.status),"Leyendo juegos y perfiles del ZIP…");return true;}
            return false;
        }
    }
    snprintf(view.status,sizeof(view.status),"El respaldo ya no figura en Recibidos.");
    return false;
}

bool drive_transfer_control(TransferControl requested)
{
    if(!active||!view.transfer)return false;
    switch(requested){
        case TRANSFER_PAUSE:
            if(!atomic_load(&transfer_can_pause)||atomic_load(&transfer_pause_requested))return false;
            atomic_store(&transfer_pause_requested,true);view.transfer_pause_requested=true;return true;
        case TRANSFER_RESUME:
            if(!atomic_load(&transfer_pause_requested)&&!atomic_load(&transfer_paused))return false;
            atomic_store(&transfer_pause_requested,false);view.transfer_pause_requested=false;return true;
        case TRANSFER_CANCEL:
            atomic_store(&cancel,true);atomic_store(&transfer_pause_requested,false);view.transfer_cancelling=true;return true;
        default:return false; /* Drive has one active operation, no queue to reorder. */
    }
}

void drive_shutdown(void)
{
    drive_size_shutdown();
    dp_shutdown();
    if (active) {
        atomic_store(&cancel,true);
        restore_request_cancel();
        pthread_join(thread,NULL);
    }
    clear_console_upload(&console_upload);
    clear_console_upload(&failed_request.console);
    cJSON_Delete(remote_entries);
}

