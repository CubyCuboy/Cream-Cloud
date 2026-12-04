#include "drive.h"
#include "media.h"
#include "archive.h"
#include "saves.h"
#include "send_queue.h"
#include <mbedtls/sha256.h>
#include "third_party/cJSON.h"
#include "third_party/qrcodegen.h"
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>
#include <coreinit/time.h>
#include <curl/curl.h>
#include <dirent.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

enum { CODE, TOKEN, UPLOAD, REPLACE_SLOT, LIST, DOWNLOAD, RENAME, TRASH, OPEN_BACKUP, EXPORT, APPLY, RECOVER, RETRY, DISCARD };
enum { DRIVE_DOWNLOAD_LIMIT = 256 * 1024 * 1024 };
static DriveView view;
static pthread_t thread;
static atomic_bool done, cancel;
static bool active;
static int action;
static long http, interval = 5;
static OSTime next_poll, expires, token_expires;
static char refresh_token[2200];
static char ca_path[256] = "fs:/vol/content/drive-ca.pem";
static char file_ids[DRIVE_ENTRIES][160], selected_id[160], folder_id[160];
static char received_dir[254];
static char incident[150], remote_source[160], sources[DRIVE_ENTRIES][160];
static char opened_path[600], upload_path[600], slot_source_path[600];
static bool replace_slot_all;
static unsigned remote_kind;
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
} ConsoleUpload;
static ConsoleUpload console_upload;
static char prepare_error[125];
static BackupInfo upload_selection, slot_selection;
static atomic_uint job_percent, media_display_index;
static char file_parents[DRIVE_ENTRIES][160], selected_parent[160], new_name[160];
static BackupInfo inspected;
static uint64_t inspect_game;
static RestoreIncident restore_result;
static RestoreMap maps[BACKUP_PROFILES];
static size_t map_count;
static bool clone_all, manual_storage;
static int failed = -1;
static struct {
    char name[160], id[160], parent[160], upload[600], source[600], rename[160], origin[160];
    BackupInfo upload_profiles, slot_profiles;
    ConsoleUpload console;
    unsigned kind;
    bool all, media;
} failed_request;
static cJSON *remote_entries;
static bool remote_more;
static struct { char id[160], name[160]; } folders[32];
static size_t folder_depth;
static int pending_page = -1, pending_library = -1;
static bool cloud_media;
bool drive_cloud_media(void) { return cloud_media; }
static bool new_receipt;
static pthread_mutex_t receipt_lock = PTHREAD_MUTEX_INITIALIZER;
static size_t downloaded;
static char mount_path[192], client[180], secret[180], device[500], access_token[2200], filename[160];
static struct {char body[65536], location[2048]; size_t size;} response;
static CURLcode result;

const DriveView *drive_view(void) { return &view; }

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
    if (bytes >= sizeof(response.body)-response.size) return 0;
    memcpy(response.body+response.size,data,bytes);
    response.size+=bytes;
    response.body[response.size]=0;
    return bytes;
}

static size_t headers(char *data,size_t size,size_t count,void *unused)
{
    (void)unused;
    size_t n=size*count;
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
        bool sending = action != DOWNLOAD && c > 0;
        curl_off_t total = sending ? c : a, moved = sending ? d : b;
        if (total > 0) atomic_store(&job_percent,moved >= total ? 100 : (unsigned)(moved*100/total));
    }
    return atomic_load(&cancel);
}

static CURL *connection(const char *url)
{
    memset(&response,0,sizeof(response));
    CURL *curl=curl_easy_init();
    if (!curl) return NULL;
    curl_easy_setopt(curl,CURLOPT_URL,url);
    curl_easy_setopt(curl,CURLOPT_CAINFO,ca_path);
    curl_easy_setopt(curl,CURLOPT_NOSIGNAL,1L);
    curl_easy_setopt(curl,CURLOPT_WRITEFUNCTION,body);
    curl_easy_setopt(curl,CURLOPT_HEADERFUNCTION,headers);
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
    result=curl_easy_perform(curl);
    curl_easy_getinfo(curl,CURLINFO_RESPONSE_CODE,&http);
}

static const char *string(const cJSON *object, const char *key)
{
    const cJSON *field = cJSON_GetObjectItemCaseSensitive(object, key);
    return cJSON_IsString(field) ? field->valuestring : "";
}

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
    if (!curl) { result = CURLE_FAILED_INIT; return false; }
    struct curl_slist *list = authorization();
    if (data) {
        list = curl_slist_append(list, "Content-Type: application/json");
        curl_easy_setopt(curl, CURLOPT_POSTFIELDS, data);
    }
    if (method) curl_easy_setopt(curl, CURLOPT_CUSTOMREQUEST, method);
    curl_easy_setopt(curl, CURLOPT_HTTPHEADER, list);
    perform(curl);
    curl_slist_free_all(list);
    curl_easy_cleanup(curl);
    return ok();
}

static bool request_json(const char *url, const char *data)
{
    return request_method(url, data, NULL);
}

static bool find_folder(void)
{
    if (*folder_id) return true;
    if (!request_json("https://www.googleapis.com/drive/v3/files"
        "?q=%27root%27%20in%20parents%20and%20trashed%3Dfalse%20and%20"
        "name%3D%27CreamCloud%27%20and%20mimeType%3D%27application%2Fvnd.google-apps.folder%27"
        "&fields=files(id)&orderBy=createdTime&pageSize=1", NULL)) return false;
    cJSON *root = cJSON_Parse(response.body);
    if (!root) { result = CURLE_WEIRD_SERVER_REPLY; return false; }
    const char *id = string(cJSON_GetArrayItem(cJSON_GetObjectItemCaseSensitive(root, "files"), 0), "id");
    if (safe_id(id) && strlen(id) < sizeof(folder_id)) strcpy(folder_id, id);
    cJSON_Delete(root);
    if (*folder_id) return true;
    if (!request_json("https://www.googleapis.com/drive/v3/files?fields=id",
        "{\"name\":\"CreamCloud\",\"mimeType\":\"application/vnd.google-apps.folder\"}")) return false;
    root = cJSON_Parse(response.body);
    id = string(root, "id");
    if (safe_id(id) && strlen(id) < sizeof(folder_id)) strcpy(folder_id, id);
    cJSON_Delete(root);
    if (!*folder_id) result = CURLE_WEIRD_SERVER_REPLY;
    return *folder_id != 0;
}

static cJSON *children(const char *parent, bool folders);

/* Read the folder layout as written by existing Wii U releases. */
static void describe_remote_slots(void)
{
    CURLcode list_result = result;
    long list_http = http;
    cJSON *slot;
    cJSON_ArrayForEach(slot,remote_entries) {
        if (atomic_load(&cancel)) break;
        if (strcmp(string(cJSON_GetObjectItemCaseSensitive(slot,"appProperties"),"kind"),"save")) continue;
        cJSON *games = children(string(slot,"id"),true);
        const cJSON *game;
        char summary[400] = "";
        cJSON_ArrayForEach(game,cJSON_GetObjectItemCaseSensitive(games,"files")) {
            if (atomic_load(&cancel) || strlen(summary) >= sizeof(summary)-4) break;
            size_t used = strlen(summary);
            snprintf(summary+used,sizeof(summary)-used,"%s%s",used ? " / " : "",string(game,"name"));
            cJSON *profiles = children(string(game,"id"),true);
            const cJSON *profile;
            bool first = true;
            cJSON_ArrayForEach(profile,cJSON_GetObjectItemCaseSensitive(profiles,"files")) {
                used = strlen(summary);
                snprintf(summary+used,sizeof(summary)-used,"%s%s",first ? " · " : ", ",string(profile,"name"));
                first = false;
            }
            cJSON_Delete(profiles);
        }
        if (*summary) cJSON_AddStringToObject(slot,"slotSummary",summary);
        cJSON_Delete(games);
    }
    result = list_result;
    http = list_http;
}

static bool ensure_folder(const char *parent, const char *name, char id[160]);

static void list_drive(void)
{
    cJSON_Delete(remote_entries);
    remote_entries = cJSON_CreateArray();
    remote_more = false;
    if (!remote_entries) { result = CURLE_OUT_OF_MEMORY; return; }
    char library[160];
    if (!folder_depth && (!find_folder() || !ensure_folder(folder_id,cloud_media ? "Multimedia" : "Saves",library))) return;
    const char *parent = folder_depth ? folders[folder_depth - 1].id : library;
    char token[2048] = "";
    do {
        char *encoded = *token ? curl_easy_escape(NULL, token, 0) : NULL;
        if (*token && !encoded) { result = CURLE_OUT_OF_MEMORY; return; }
        char url[7000];
        snprintf(url, sizeof(url), "https://www.googleapis.com/drive/v3/files"
            "?q=%%27%s%%27%%20in%%20parents%%20and%%20trashed%%3Dfalse"
            "&fields=nextPageToken,files(id,name,size,mimeType,parents,createdTime,modifiedTime,appProperties)"
            "&orderBy=folder,name_natural&pageSize=64%s%s", parent,
            encoded ? "&pageToken=" : "", encoded ? encoded : "");
        curl_free(encoded);
        request_json(url, NULL);
        if (!ok()) return;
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
    describe_remote_slots();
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

static bool save_receipt(const char *path, const char *name, const char *digest, const char *source)
{
    char folder[360], target[540], meta[400];
    snprintf(folder, sizeof(folder), "%s/%s", received_dir, digest);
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
        ok = receipt && fputs(source,receipt) >= 0;
        if (receipt && fclose(receipt) != 0) ok = false;
        snprintf(target, sizeof(target), "%s/%s", folder, name);
        ok = ok && rename(path, target) == 0;
    }
    pthread_mutex_unlock(&receipt_lock);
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
        else if (!save_receipt(temporary,filename,digest,origin)) result = CURLE_WRITE_ERROR;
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

static void mutate_file(void)
{
    if (!safe_id(selected_id)) { result = CURLE_BAD_FUNCTION_ARGUMENT; return; }
    if (action == RENAME) {
        cJSON *entries = children(selected_parent, false);
        if (!entries) return;
        bool duplicate = taken(entries, new_name, selected_id);
        cJSON_Delete(entries);
        if (duplicate) { result = CURLE_REMOTE_FILE_EXISTS; return; }
    }
    cJSON *data = cJSON_CreateObject();
    if (action == RENAME) cJSON_AddStringToObject(data,"name",new_name);
    else cJSON_AddBoolToObject(data,"trashed",true);
    char *body = cJSON_PrintUnformatted(data);
    cJSON_Delete(data);
    char url[330];
    snprintf(url, sizeof(url), "https://www.googleapis.com/drive/v3/files/%s?fields=id", selected_id);
    if (body) request_method(url,body,"PATCH");
    cJSON_free(body);
}

static bool upload_session(const char *url)
{
    const char *hosts[] = {"https://www.googleapis.com/", "https://upload.googleapis.com/"};
    for (size_t i = 0; i < sizeof(hosts)/sizeof(hosts[0]); ++i)
        if (!strncmp(url, hosts[i], strlen(hosts[i]))) return true;
    return false;
}

static void upload_blob(const char *path, const char *display, const char *parent, const char *id, const char *mime)
{
    FILE *file=fopen(path,"rb");
    if (!file) {result=CURLE_READ_ERROR;return;}
    if (fseek(file,0,SEEK_END)!=0) {fclose(file);result=CURLE_READ_ERROR;return;}
    long size=ftell(file);
    if (size<0 || fseek(file,0,SEEK_SET)!=0) {fclose(file);result=CURLE_READ_ERROR;return;}
    char endpoint[320];
    snprintf(endpoint,sizeof(endpoint),"https://www.googleapis.com/upload/drive/v3/files%s%s?uploadType=resumable&fields=id",
             id ? "/" : "",id ? id : "");
    CURL *curl=connection(endpoint);
    if(!curl) {fclose(file);return;}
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
    snprintf(metadata+n, sizeof(metadata)-n,
             "\",\"mimeType\":\"%s\",\"parents\":[\"%s\"],"
             "\"appProperties\":{\"uploadedFrom\":\"Wii U\"}}", mime, parent);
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
        curl = connection("https://www.googleapis.com/upload/drive/v3/files?uploadType=multipart&fields=id");
        if (!curl) { result = CURLE_FAILED_INIT; return; }
        struct curl_slist *headers = authorization();
        headers = curl_slist_append(headers, "Content-Type: multipart/related; boundary=CreamCloudEmpty");
        curl_easy_setopt(curl,CURLOPT_HTTPHEADER,headers);
        curl_easy_setopt(curl,CURLOPT_POSTFIELDS,body);
        curl_easy_setopt(curl,CURLOPT_POSTFIELDSIZE,(long)bytes);
        perform(curl);
        curl_slist_free_all(headers);
        curl_easy_cleanup(curl);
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
            perform(curl);
            curl_slist_free_all(list);curl_easy_cleanup(curl);
        } else result=CURLE_FAILED_INIT;
    } else if(result==CURLE_OK && http>=200 && http<300) result=CURLE_URL_MALFORMAT;
    fclose(file);
}

static void upload_zip(const char *path, const char *display, const char *parent, const char *id)
{
    upload_blob(path, display, parent, id, "application/zip");
}

static bool fetch_slot(const char *path)
{
    char url[320];
    snprintf(url,sizeof(url),"https://www.googleapis.com/drive/v3/files/%s?alt=media",selected_id);
    CURL *curl = connection(url);
    if (!curl) return false;
    FILE *out = fopen(path,"wb");
    if (!out) { curl_easy_cleanup(curl); result = CURLE_WRITE_ERROR; return false; }
    struct curl_slist *auth = authorization();
    downloaded = 0;
    curl_easy_setopt(curl,CURLOPT_HTTPHEADER,auth);
    curl_easy_setopt(curl,CURLOPT_WRITEFUNCTION,write_download);
    curl_easy_setopt(curl,CURLOPT_WRITEDATA,out);
    perform(curl);
    curl_slist_free_all(auth);
    curl_easy_cleanup(curl);
    if (fclose(out) != 0 && ok()) result = CURLE_WRITE_ERROR;
    if (!ok()) remove(path);
    return ok();
}

static void update_slot(void)
{
    if (!safe_id(selected_id)) return;
    char old[320], merged[320];
    snprintf(old,sizeof(old),"%s/.creamcloud-slot-viejo.part",mount_path);
    snprintf(merged,sizeof(merged),"%s/.creamcloud-slot-nuevo.part",mount_path);
    BackupInfo a, b;
    if (fetch_slot(old)) {
        if (!backup_read(old,&a,NULL,NULL) || !backup_read_game(slot_source_path,slot_selection.title_id,&b) ||
            a.multiple_games || (b.multiple_games && !slot_selection.count) || a.title_id != b.title_id) result = CURLE_BAD_FUNCTION_ARGUMENT;
        else if (!backup_repack(replace_slot_all ? NULL : old,slot_source_path,merged,
                                slot_selection.count ? &slot_selection : NULL)) result = CURLE_READ_ERROR;
        else upload_zip(merged,"","",selected_id);
    }
    remove(old);
    remove(merged);
}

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
    return folder_create(parent, name, NULL, NULL, id);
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
        cJSON *props = cJSON_AddObjectToObject(data, "appProperties");
        cJSON_AddStringToObject(props, "kind", "save");
        cJSON_AddStringToObject(props, "uploadedFrom", "Wii U");
        char title[20];
        snprintf(title,sizeof(title),"%016llx",(unsigned long long)info->title_id);
        cJSON_AddStringToObject(props,"titleId",title);
    }
    char *body = cJSON_PrintUnformatted(data);
    cJSON_Delete(data);
    bool sent = body && request_method(url, body, "PATCH");
    cJSON_free(body);
    return sent;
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

static bool tree_upload(void *context, uint64_t title, uint32_t id, const char *relative, bool directory,
                        FILE *in, uint16_t method, uint32_t packed, uint32_t size, uint32_t crc)
{
    CloudTree *tree = context;
    if (!drive_running()) return false;
    if (upload_selection.count && title != upload_selection.title_id) return true;
    if (upload_selection.count) {
        bool chosen = false;
        for (size_t i = 0; i < upload_selection.count; ++i) chosen |= id == upload_selection.profiles[i].id;
        if (!chosen) return true;
    }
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
    snprintf(path, sizeof(path), "%s/.drive-folder.zip", mount_path);
    snprintf(part, sizeof(part), "%s/.drive-file.part", mount_path);
    snprintf(name, sizeof(name), "%.155s.zip", filename);
    archive_component(name, sizeof(name), name);
    snprintf(source, sizeof(source), "%.70s · Google Drive", remote_source[0] ? remote_source : "Wii U");
    RawBackup *backup = backup_begin_raw(path);
    bool restored = backup && backup_finish_raw(backup, tree_download(selected_id,"",backup,part,0));
    remove(part);
    BackupInfo info;
    mkdir(received_dir, 0777);
    if (restored && backup_read(path,&info,NULL,NULL) && digest_zip(path,digest) && save_receipt(path,name,digest,source)) {
        strcpy(completed_receipt,digest);
        result = CURLE_OK;
        http = 200;
    } else if (ok()) result = CURLE_READ_ERROR;
    remove(path);
}

static void upload(void)
{
    char parent[160];
    if (!find_folder() || !ensure_folder(folder_id, media_upload ? "Multimedia" : "Saves", parent)) return;
    if (media_upload) {
        for (; media_cursor < media_total && drive_running(); ++media_cursor) {
            atomic_store(&media_display_index,(unsigned)media_cursor);
            const MediaItem *item = &media_batch[media_cursor];
            upload_blob(item->path,item->name,parent,NULL,media_mime(item->name));
            if (!ok()) return;
            media_record_send(item->path,item->name,"Google Drive","CreamCloud/Multimedia",false);
        }
        if (!drive_running()) result = CURLE_ABORTED_BY_CALLBACK;
        return;
    }
    struct stat archive_size;
    if (stat(upload_path,&archive_size)==0 && archive_size.st_size>SAVE_ARCHIVE_LIMIT) {
        result=CURLE_READ_ERROR;
        snprintf(prepare_error,sizeof(prepare_error),"El respaldo supera el límite de 256 MiB de la nube.");
        return;
    }
    BackupInfo info;
    if (!backup_read_game(upload_path,upload_selection.title_id,&info)) {
        result = CURLE_READ_ERROR;
        snprintf(prepare_error,sizeof(prepare_error),"La copia en SD no pasó la validación del respaldo.");
        return;
    }
    if (info.multiple_games && !upload_selection.count)
        snprintf(info.title, sizeof(info.title), "Respaldo múltiple");
    char games[160], label[160], tmp[120];
    if (!ensure_folder(parent, info.title, games) || !default_slot(games,label)) return;
    char *extension = strrchr(label,'.');
    if (extension) *extension = 0;
    snprintf(tmp,sizeof(tmp),".Subiendo-%llx",(unsigned long long)OSGetTime());
    CloudTree *tree = calloc(1, sizeof(*tree));
    if (!tree) { result = CURLE_OUT_OF_MEMORY; return; }
    tree->archive = upload_path;
    char stage[240];
    snprintf(stage,sizeof(stage),"%s/creamcloud-temporal",mount_path);
    mkdir(stage,0777);
    snprintf(tree->part,sizeof(tree->part),"%s/drive-tree.part",stage);
    if (folder_create(games,tmp,"pending",&info,tree->root)) {
        bool complete = backup_read(upload_path,NULL,tree_upload,tree);
        if (!complete || !drive_running() || !set_folder_status(tree->root,label,&info,false)) {
            CURLcode failure = result == CURLE_OK ? CURLE_READ_ERROR : result;
            long code = http;
            bool cancelled = atomic_exchange(&cancel,false);
            set_folder_status(tree->root,NULL,NULL,true);
            if (cancelled) atomic_store(&cancel,true);
            result = failure;
            http = code;
        }
    }
    free(tree);
}

static void clear_console_upload(ConsoleUpload *upload)
{
    free(upload->games);
    upload->games = NULL;
    upload->count = upload->game_count = 0;
}

static bool prepare_running(void)
{
    return !atomic_load(&cancel);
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
    snprintf(path,sizeof(path),"%s/%s-%llx.zip",mount_path,component,(unsigned long long)OSGetTime());
    snprintf(part,sizeof(part),"%s/.creamcloud-exportando.part",mount_path);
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
    snprintf(path,360,"%s/.creamcloud-drive-session%s",mount_path,suffix);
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
    if (!token_expires || OSGetSystemTime() < token_expires) return true;
    if (!*refresh_token) { http = 401; result = CURLE_OK; return false; }
    CURL *curl = connection("https://oauth2.googleapis.com/token");
    if (!curl) return false;
    char *escaped = curl_easy_escape(curl,refresh_token,0);
    char form[7200];
    if (!escaped) { curl_easy_cleanup(curl); result = CURLE_OUT_OF_MEMORY; return false; }
    int n = snprintf(form,sizeof(form),"client_id=%s&client_secret=%s&refresh_token=%s&grant_type=refresh_token",
                     client,secret,escaped);
    curl_free(escaped);
    if (n < 0 || (size_t)n >= sizeof(form)) { curl_easy_cleanup(curl); return false; }
    curl_easy_setopt(curl,CURLOPT_POSTFIELDS,form);
    perform(curl);
    curl_easy_cleanup(curl);
    if (!ok() || !field(response.body,"access_token",access_token,sizeof(access_token))) {
        token_expires = OSGetSystemTime();
        if (ok()) result = CURLE_WEIRD_SERVER_REPLY;
        return false;
    }
    long seconds = number("\"expires_in\"",3600);
    token_expires = OSGetSystemTime()+OSSecondsToTicks(seconds > 15 ? seconds-10 : seconds);
    return true;
}

static void *run(void *unused)
{
    (void)unused;
    result=CURLE_FAILED_INIT;
    http=0;
    prepare_error[0] = 0;
    if (action >= UPLOAD && action <= TRASH && !refresh_access_token()) {
        atomic_store(&done,true);
        return NULL;
    }
    if(action==UPLOAD) {
        if (console_upload.count || console_upload.game_count) upload_from_console();
        else upload();
    }
    else if(action==REPLACE_SLOT) update_slot();
    else if(action==LIST) list_drive();
    else if(action==DOWNLOAD) {
        completed_receipt[0] = 0;
        if (remote_kind == DRIVE_SAVE_FOLDER) download_tree();
        else if (remote_kind == DRIVE_MEDIA) {
            char path[350], digest[65];
            snprintf(path,sizeof(path),"%s/.drive-media.part",mount_path);
            if (fetch_blob(selected_id,path) && (!digest_zip(path,digest) || !media_store(path,filename,digest,remote_source,"Google Drive")))
                result = CURLE_WRITE_ERROR;
            remove(path);
        } else download();
    }
    else if(action==RENAME || action==TRASH) mutate_file();
    else if(action==OPEN_BACKUP) {
        result = backup_read_game(opened_path, inspect_game, &inspected) ? CURLE_OK : CURLE_READ_ERROR;
    } else if (action == EXPORT) result = export_zip() ? CURLE_OK : CURLE_WRITE_ERROR;
    else if(action>=APPLY) {
        if (action == APPLY) restore_apply(mount_path, opened_path, view.backup.title_id, view.usb,
                                           maps, map_count, &restore_result);
        else if (action == RECOVER) restore_recover(mount_path, &restore_result);
        else if (action == RETRY) restore_retry(mount_path, &restore_result);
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
    if(active) return false;
    action=job;
    if (job == APPLY || job == RETRY) restore_clear_cancel();
    atomic_store(&done,false);atomic_store(&cancel,false);
    atomic_store(&job_percent,0);
    view.percent = 0;
    atomic_store(&media_display_index,(unsigned)media_cursor);
    active=pthread_create(&thread,NULL,run,NULL)==0;
    view.busy=active;
    if (job == UPLOAD || job == REPLACE_SLOT || job == DOWNLOAD) view.downloading = job == DOWNLOAD;
    view.transfer=active && (job == UPLOAD || job == REPLACE_SLOT || job == DOWNLOAD);
    if (job == DOWNLOAD || job == UPLOAD || job == REPLACE_SLOT) {
        snprintf(view.transfer_result,sizeof(view.transfer_result),"%s",active ? "" : "Error al iniciar la transferencia.");
        snprintf(view.transfer_label,sizeof(view.transfer_label),"%s · %.100s",
        job == DOWNLOAD ? "Descargando" : job == UPLOAD ? "Subiendo" : "Actualizando slot", filename);
    }
    if(!active) snprintf(view.status,sizeof(view.status),"No se pudo iniciar el trabajo de Drive.");
    return active;
}

static void scan_received(void)
{
    DIR *main = opendir(received_dir);
    if (!main) return;
    struct dirent *entry;
    while (view.count < 64 && (entry = readdir(main))) {
        if (!safe_id(entry->d_name) || strlen(entry->d_name) >= sizeof(file_ids[0])) continue;
        char folder[420];
        snprintf(folder, sizeof(folder), "%s/%.159s", received_dir, entry->d_name);
        DIR *child = opendir(folder);
        if (!child) continue;
        struct dirent *file;
        while (view.count < 64 && (file = readdir(child))) {
            if (!zip_name(file->d_name)) continue;
            size_t i = view.count++;
            strcpy(view.files[i], file->d_name);
            strcpy(file_ids[i], entry->d_name);
            char path[600], date[40] = "";
            snprintf(path, sizeof(path), "%s/%.159s", folder, file->d_name);
            struct stat st;
            if (!stat(path, &st)) {
                struct tm *local = localtime(&st.st_mtime);
                if (local) strftime(date, sizeof(date), "%d/%m/%Y %H:%M", local);
            }
            char origin[100] = "";
            snprintf(path, sizeof(path), "%s/origen.txt", folder);
            FILE *receipt = fopen(path, "r");
            if (receipt) {
                if (fgets(origin, sizeof(origin), receipt)) origin[strcspn(origin, "\r\n")] = 0;
                fclose(receipt);
            }
            snprintf(view.details[i], sizeof(view.details[i]), "%.97s · %s",
                     origin[0] ? origin : "Google Drive", date);
        }
        closedir(child);
    }
    closedir(main);
}

static void update_list(void)
{
    view.count = view.selected = 0;
    view.more_files = remote_more;
    const cJSON *entry;
    cJSON_ArrayForEach(entry, remote_entries) {
        const char *name = string(entry, "name"), *id = string(entry, "id");
        if (!*name || !safe_id(id) || strlen(id) >= sizeof(file_ids[0])) continue;
        size_t i = view.count++;
        snprintf(view.files[i], sizeof(view.files[i]), "%s", name);
        strcpy(file_ids[i], id);
        const cJSON *parent = cJSON_GetArrayItem(cJSON_GetObjectItemCaseSensitive(entry,"parents"),0);
        snprintf(file_parents[i],sizeof(file_parents[i]),"%s",
                 cJSON_IsString(parent) ? parent->valuestring : "root");
        snprintf(sources[i], sizeof(sources[i]), "%.60s",
                 string(cJSON_GetObjectItemCaseSensitive(entry, "appProperties"), "uploadedFrom"));
        const char *mime = string(entry, "mimeType");
        const cJSON *props = cJSON_GetObjectItemCaseSensitive(entry, "appProperties");
        const char *kind = string(props,"kind");
        if (!strcmp(kind,"pending")) { --view.count; continue; }
        view.title_ids[i] = strtoull(string(props,"titleId"),NULL,16);
        view.kinds[i] = !strcmp(kind,"save") ? DRIVE_SAVE_FOLDER :
                        !strcmp(mime, "application/vnd.google-apps.folder") ? DRIVE_FOLDER :
                        zip_name(name) ? DRIVE_ZIP : !strncmp(mime,"application/vnd.google-apps.",28) ? DRIVE_FILE : DRIVE_MEDIA;
        if (cloud_media) {
            if (view.kinds[i] != DRIVE_MEDIA) { --view.count; continue; }
            snprintf(view.details[i],sizeof(view.details[i]),"%.38s · %s bytes · %.10s · %.45s",mime,
                     *string(entry,"size") ? string(entry,"size") : "?",string(entry,"modifiedTime"),
                     sources[i][0] ? sources[i] : "Drive");
            continue;
        }
        snprintf(view.details[i], sizeof(view.details[i]), "%s · %.10s",
                 view.kinds[i] == DRIVE_FOLDER ? "Carpeta" : (view.kinds[i] == DRIVE_ZIP || view.kinds[i] == DRIVE_SAVE_FOLDER || view.kinds[i] == DRIVE_MEDIA) ?
                 (sources[i][0] ? sources[i] : "Respaldo ZIP") : "Archivo",
                 string(entry, "createdTime"));
        if (view.kinds[i] == DRIVE_SAVE_FOLDER) {
            const char *summary = string(entry,"slotSummary");
            snprintf(view.details[i],sizeof(view.details[i]),"%.95s · %.25s · %.10s",
                     *summary ? summary : view.folder, sources[i][0] ? sources[i] : "Drive",string(entry,"createdTime"));
        }
    }
    cJSON_Delete(remote_entries);
    remote_entries = NULL;
}

void drive_refresh(void)
{
    if (active) return;
    if (view.page == DRIVE_CLOUD) {
        view.count = view.selected = 0;
        snprintf(view.folder, sizeof(view.folder), "%s", folder_depth ? folders[folder_depth - 1].name : "");
        if (view.linked && start(LIST)) snprintf(view.status, sizeof(view.status), "Cargando carpeta…");
        return;
    }
    view.count = view.selected = 0;
    memset(view.details, 0, sizeof(view.details));
    if (view.page == DRIVE_RECEIVED) { view.folder[0] = 0; scan_received(); return; }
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
    if (length>0 && (size_t)length<sizeof(path)) read_oauth_config(path);
}

void drive_init(const char *mount, const char *executable)
{
    snprintf(view.status,sizeof(view.status),"A  Vincular Google Drive");
    if(!mount) return;
    snprintf(mount_path,sizeof(mount_path),"%s",mount);
    snprintf(received_dir,sizeof(received_dir),"%s/creamcloud-recibidos",mount);
    FILE *ca=fopen(ca_path,"rb");
    if(ca) fclose(ca);
    else snprintf(ca_path,sizeof(ca_path),"%s/drive-ca.pem",mount_path);
    load_app_oauth(executable);
    if (*client && restore_session()) {
        view.linked = true;
        view.page = DRIVE_CLOUD;
        snprintf(view.status,sizeof(view.status),"Sesión de Google Drive guardada.");
    }
    start(RECOVER);
}

bool drive_can_browse_save(void)
{
    return !active && !view.detail && !view.pending && view.page == DRIVE_CLOUD &&
        view.selected < view.count && view.kinds[view.selected] == DRIVE_SAVE_FOLDER;
}

void drive_browse_save(void)
{
    if (!drive_can_browse_save() || folder_depth == sizeof(folders) / sizeof(folders[0])) return;
    strcpy(folders[folder_depth].id,file_ids[view.selected]);
    strcpy(folders[folder_depth++].name,view.files[view.selected]);
    drive_refresh();
}

void drive_action(void)
{
    if(active || view.pending) return;
    if (view.page == DRIVE_INCIDENTS) { drive_retry(); return; }
    if (view.page == DRIVE_CLOUD && view.selected < view.count) {
        if (view.kinds[view.selected] == DRIVE_FOLDER) {
            if (folder_depth == sizeof(folders) / sizeof(folders[0])) {
                snprintf(view.status, sizeof(view.status), "Se alcanzó el límite de carpetas anidadas.");
                return;
            }
            strcpy(folders[folder_depth].id, file_ids[view.selected]);
            strcpy(folders[folder_depth++].name, view.files[view.selected]);
            drive_refresh();
            return;
        }
        if (view.kinds[view.selected] == DRIVE_FILE || (view.slot_source && view.kinds[view.selected] != DRIVE_ZIP)) {
            snprintf(view.status, sizeof(view.status), "Selecciona un respaldo ZIP para descargar a Recibidos.");
            return;
        }
    }
    if (view.slot_source && view.page == DRIVE_CLOUD && view.selected < view.count) {
        if (view.slot_review) {
            replace_slot_all = false;
            strcpy(selected_id,file_ids[view.selected]);
            view.slot_source = view.slot_review = false;
            if (start(REPLACE_SLOT)) snprintf(view.status,sizeof(view.status),"Actualizando los perfiles de este slot…");
        } else {
            view.slot_review = true;
            snprintf(view.status,sizeof(view.status),"A conserva otros perfiles · + reemplaza todo · B cancela.");
        }
        return;
    }
    if (view.page == DRIVE_RECEIVED) {
        if (view.detail && view.review) {
            if (!clone_all) {
                map_count = 0;
                for (size_t i = 0; i < view.backup.count; ++i)
                    if (view.include[i]) maps[map_count++] = (RestoreMap){view.backup.profiles[i].id, view.targets[i]};
            }
            view.review = clone_all = false;
            restore_result = view.restore;
            if (start(APPLY)) snprintf(view.status, sizeof(view.status), "Preparando respaldo de todos los destinos…");
        } else if (!view.detail && view.selected < view.count) {
            snprintf(opened_path, sizeof(opened_path), "%s/%s/%s", received_dir,
                     file_ids[view.selected], view.files[view.selected]);
            inspect_game = 0;
            if (start(OPEN_BACKUP)) snprintf(view.status, sizeof(view.status), "Leyendo juegos y perfiles del ZIP…");
        }
        return;
    }
    if(!view.linked) {
        if(!client[0] || !secret[0]) {
            snprintf(view.status,sizeof(view.status),"Coloca creamcloud-wiiu-oauth.json junto al WUHB en la SD.");
            return;
        }
        if(start(CODE)) snprintf(view.status,sizeof(view.status),"Solicitando código a Google…");
    } else if(view.selected<view.count) {
        snprintf(filename,sizeof(filename),"%s",view.files[view.selected]);
        if (view.page == DRIVE_CLOUD) {
            strcpy(selected_id, file_ids[view.selected]);
            strcpy(remote_source, sources[view.selected]);
            remote_kind = view.kinds[view.selected];
            if (start(DOWNLOAD)) snprintf(view.status, sizeof(view.status), remote_kind == DRIVE_MEDIA ? "Descargando multimedia a la SD…" : "Descargando respaldo a Recibidos…");
        } else {
            snprintf(upload_path,sizeof(upload_path),"%s/%s",mount_path,filename);
            memset(&upload_selection,0,sizeof(upload_selection));
            clear_console_upload(&console_upload);
            media_upload = false;
            if(start(UPLOAD)) snprintf(view.status,sizeof(view.status),"Subiendo ZIP a Google Drive…");
        }
    }
}

static int upload_feedback;

int drive_take_upload_result(void)
{
    int value = upload_feedback;
    upload_feedback = 0;
    return value;
}

bool drive_tick(void)
{
    OSTime now=OSGetSystemTime();
    if (new_receipt && !active) {
        new_receipt = false;
        if (view.page == DRIVE_RECEIVED && !view.detail) drive_refresh();
        return true;
    }
    if(active && atomic_load(&done)) {
        pthread_join(thread,NULL);
        if ((action == UPLOAD || action == REPLACE_SLOT) && !atomic_load(&cancel) &&
            result != CURLE_ABORTED_BY_CALLBACK) upload_feedback = ok() ? 1 : -1;
        if (view.transfer) {
            const bool cancelled = atomic_load(&cancel) || result == CURLE_ABORTED_BY_CALLBACK;
            if (action == UPLOAD && media_upload && media_total) {
                unsigned i = atomic_load(&media_display_index);
                if (i < media_total) snprintf(view.transfer_label,sizeof(view.transfer_label),"Subiendo · %.100s",media_batch[i].name);
            }
            snprintf(view.transfer_result,sizeof(view.transfer_result),"%s",cancelled ? "Cancelada" :
                     ok() ? (action == DOWNLOAD ? "Descarga completada" : "Subida completada") : "Error de transferencia");
        }
        active=view.busy=view.transfer=false;
        if (action >= APPLY) {
            view.restore = restore_result;
            if (*view.restore.message)
                snprintf(view.status, sizeof(view.status), "%.149s", view.restore.message);
            if (view.restore.pending || view.restore.can_retry) {
                view.page = DRIVE_INCIDENTS;
                view.detail = view.review = false;
            }
            if (view.page == DRIVE_INCIDENTS) drive_refresh();
        } else if (action == EXPORT) {
            snprintf(view.status,sizeof(view.status), result == CURLE_OK ? "ZIP exportado a la raíz de la SD." :
                     "No se pudo exportar el ZIP. Revisa el espacio de la SD.");
        } else if (action == OPEN_BACKUP) {
            if (result == CURLE_OK) {
                view.backup = inspected;
                view.detail = true;
                view.review = false;
                view.profile = 0;
                view.usb = manual_storage = view.create_profile = false;
                memset(view.include, 0, sizeof(view.include));
                memset(view.targets, 0, sizeof(view.targets));
                memset(view.target_labels, 0, sizeof(view.target_labels));
                for (size_t i = 0; i < view.backup.count; ++i) {
                    if (!view.backup.profiles[i].id)
                        strcpy(view.target_labels[i], "Datos compartidos");
                }
                saves_open();
                snprintf(view.status, sizeof(view.status), "%.149s", view.details[view.selected]);
            } else {
                memset(&view.backup,0,sizeof(view.backup));
                strcpy(view.backup.title,view.files[view.selected]);
                view.detail = true;
                view.review = false;
                snprintf(view.status, sizeof(view.status), "ZIP no identificado. Puedes exportarlo o quitar la copia local.");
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
            view.pending=false;view.linked=true;
            field(response.body,"refresh_token",refresh_token,sizeof(refresh_token));
            long seconds = number("\"expires_in\"",3600);
            token_expires = now+OSSecondsToTicks(seconds > 15 ? seconds-10 : seconds);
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
            bool from_console = console_upload.count || console_upload.game_count;
            if (action == UPLOAD) {
                clear_console_upload(&console_upload);
                clear_console_upload(&failed_request.console);
            }
            if (view.page == DRIVE_CLOUD || from_console) drive_refresh();
        } else if((action==RENAME || action==TRASH) && ok()) {
            snprintf(view.status,sizeof(view.status), action == RENAME ? "Nombre actualizado." : "Elemento enviado a la papelera de Drive.");
            drive_refresh();
        } else if(action==LIST && ok()) {
            update_list();
            if (ok()) {
                failed = -1;
                snprintf(view.status,sizeof(view.status), view.more_files ? "%u elementos mostrados · hay más" : "%u elementos de Drive", (unsigned)view.count);
            } else snprintf(view.status,sizeof(view.status),"Drive devolvió una lista que no se pudo leer.");
        } else if(action==DOWNLOAD && ok()) {
            ++view.downloaded;
            failed = -1;
            if (remote_kind == DRIVE_MEDIA) {
                snprintf(view.status,sizeof(view.status),"Archivo disponible en Galería · Recibidos.");
                media_ready = true;
            } else {
                snprintf(view.status,sizeof(view.status),"Respaldo guardado en Recibidos.");
                view.page = DRIVE_RECEIVED;
                drive_refresh();
                if (completed_receipt[0]) {
                    for (size_t i = 0; i < view.count; ++i)
                        if (!strcmp(file_ids[i],completed_receipt)) {
                            view.selected = i;
                            drive_action();
                            break;
                        }
                    completed_receipt[0] = 0;
                }
            }
        } else {
            view.pending=false;
            if (http == 401 && view.linked) token_expires = OSGetSystemTime();
            char oauth_error[48];
            if (http == 400 && field(response.body,"error",oauth_error,sizeof(oauth_error)) &&
                !strcmp(oauth_error,"invalid_grant") && view.linked) {
                char path[360];
                session_path(path,"");
                remove(path);
                view.linked = false;
                folder_depth = 0;
                view.folder[0] = 0;
                *folder_id = *access_token = *refresh_token = 0;
                token_expires = 0;
            }
            char reason[96];
            if (result != CURLE_OK || (!field(response.body,"error",reason,sizeof(reason)) &&
                                       !field(response.body,"message",reason,sizeof(reason)))) {
                snprintf(reason,sizeof(reason),"%s",result != CURLE_OK ?
                         curl_easy_strerror(result) : "Respuesta no confirmada");
            }
            snprintf(view.status,sizeof(view.status),"Drive · HTTP %ld · %s",http,reason);
            if (prepare_error[0]) snprintf(view.status, sizeof(view.status), "%s", prepare_error);
            if (result == CURLE_REMOTE_FILE_EXISTS)
                snprintf(view.status,sizeof(view.status),"Ya existe un slot con ese nombre o una carpeta duplicada.");
            if (action == REPLACE_SLOT && result == CURLE_BAD_FUNCTION_ARGUMENT)
                snprintf(view.status,sizeof(view.status),"El respaldo y el slot deben pertenecer al mismo juego.");
            if (action == UPLOAD || action == REPLACE_SLOT || action == DOWNLOAD || action == LIST || action == RENAME || action == TRASH) {
                if ((action == UPLOAD || action == REPLACE_SLOT || action == DOWNLOAD) &&
                    !atomic_load(&cancel) && result != CURLE_ABORTED_BY_CALLBACK)
                    snprintf(view.transfer_result,sizeof(view.transfer_result),"Error · %.148s",view.status);
                failed = action;
                strcpy(incident, view.status);
                strcpy(failed_request.name, filename);
                strcpy(failed_request.id, selected_id);
                strcpy(failed_request.parent, selected_parent);
                strcpy(failed_request.upload, upload_path);
                strcpy(failed_request.source, slot_source_path);
                strcpy(failed_request.rename, new_name);
                strcpy(failed_request.origin, remote_source);
                failed_request.upload_profiles = upload_selection;
                failed_request.kind = remote_kind;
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
        if (!active && pending_library >= 0 && pending_page == DRIVE_CLOUD) {
            cloud_media = pending_library != 0;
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
    unsigned percent = atomic_load(&job_percent);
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
    if (view.transfer && percent != view.percent) { view.percent = percent; return true; }
    if(view.pending && !active && now>=next_poll) {
        if(now>=expires) {
            view.pending=false;
            snprintf(view.status,sizeof(view.status),"Código vencido. Pulsa A para generar otro.");
        } else if(!start(TOKEN)) view.pending=false;
        return true;
    }
    return false;
}

void drive_select(int direction)
{
    if (view.detail) {
        if (!active && view.backup.count)
            view.profile = (view.profile + view.backup.count + (direction > 0 ? 1 : view.backup.count-1)) % view.backup.count;
        return;
    }
    if (view.count) drive_choose((view.selected+view.count+(direction>0?1:view.count-1))%view.count);
}

void drive_choose(size_t index)
{
    if (view.detail && !active && index < view.backup.count) view.profile = index;
    else if (!view.detail && index < view.count) {
        if (view.selected != index) {
            view.slot_review = false;
        }
        view.selected = index;
    }
}

void drive_library(bool media)
{
    if (active) { pending_library = media; pending_page = DRIVE_CLOUD; return; }
    cloud_media = media;
    folder_depth = 0;
    drive_show_page(DRIVE_CLOUD);
}

void drive_show_page(unsigned page)
{
    if (page > DRIVE_INCIDENTS || view.pending) return;
    if (active) { pending_page = (int)page; return; }
    view.detail = view.review = view.slot_source = view.slot_review = false;
    view.page = page;
    drive_refresh();
}

void drive_page(int direction)
{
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
    view.pending = view.linked = false;
    folder_depth = 0;
    view.folder[0] = 0;
    *folder_id = *access_token = *refresh_token = *device = 0;
    token_expires = 0;
    view.qr[0] = 0;
    view.page = DRIVE_LOCAL;
    drive_refresh();
    snprintf(view.status, sizeof(view.status), "Google Drive desvinculado.");
}

void drive_retry(void)
{
    if (active) return;
    if (*view.restore.message && view.selected == 0) {
        restore_result = view.restore;
        if (view.restore.pending) start(RECOVER);
        else if (view.restore.can_retry) {
            if (!view.review) {
                view.review = true;
                snprintf(view.status, sizeof(view.status), "A otra vez confirma reintentar y reemplazar los mismos destinos.");
            } else {
                view.review = false;
                start(RETRY);
            }
        }
        return;
    }
    if (!view.linked || failed < 0) return;
    int job = failed;
    strcpy(filename,failed_request.name);
    strcpy(selected_id,failed_request.id);
    strcpy(selected_parent,failed_request.parent);
    strcpy(upload_path,failed_request.upload);
    strcpy(slot_source_path,failed_request.source);
    strcpy(new_name,failed_request.rename);
    strcpy(remote_source,failed_request.origin);
    upload_selection = failed_request.upload_profiles;
    remote_kind = failed_request.kind;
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
    if (start(job)) snprintf(view.status, sizeof(view.status), "Reintentando la operación de Drive…");
    else if (job == UPLOAD) {
        failed_request.console = console_upload;
        console_upload = (ConsoleUpload){0};
    }
}

bool drive_name_available(void)
{
    return view.linked && view.page == DRIVE_CLOUD && !view.pending && !view.slot_source && !active && view.selected < view.count &&
        (view.kinds[view.selected] == DRIVE_ZIP || view.kinds[view.selected] == DRIVE_SAVE_FOLDER || view.kinds[view.selected] == DRIVE_MEDIA);
}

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

void drive_trash(void)
{
    if (!drive_name_available()) return;
    const char *id = file_ids[view.selected];
    strcpy(selected_id,id);
    start(TRASH);
}

void drive_pick_slot_source(void)
{
    if (!view.linked || active || view.selected >= view.count ||
        (view.page != DRIVE_LOCAL && !view.detail) || view.review) return;
    if (view.detail) {
        strcpy(slot_source_path,opened_path);
        drive_get_selection(&slot_selection);
        view.detail = false;
    } else {
        snprintf(slot_source_path,sizeof(slot_source_path),"%s/%s",mount_path,view.files[view.selected]);
        memset(&slot_selection,0,sizeof(slot_selection));
    }
    view.slot_source = true;
    view.slot_review = false;
    view.page = DRIVE_CLOUD;
    drive_refresh();
}

void drive_replace_slot(void)
{
    if (!view.slot_review || active || view.selected >= view.count) return;
    replace_slot_all = true;
    strcpy(selected_id,file_ids[view.selected]);
    view.slot_source = view.slot_review = false;
    if (start(REPLACE_SLOT)) snprintf(view.status,sizeof(view.status),"Reemplazando el contenido del slot…");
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
    if (active || view.pending || !view.linked || !mount_path[0]) return false;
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
    snprintf(stage,sizeof(stage),"%s/creamcloud-temporal",mount_path);
    mkdir(stage,0777);
    snprintf(upload_path,sizeof(upload_path),"%s/drive-consola.part",stage);
    if (!start(UPLOAD)) {
        clear_console_upload(&console_upload);
        return false;
    }
    view.page = DRIVE_LOCAL;
    view.detail = view.review = false;
    view.count = view.selected = 0;
    snprintf(view.status, sizeof(view.status), "Preparando guardado para crear un slot en Google Drive…");
    return true;
}

bool drive_upload_media(size_t selected, bool multiple)
{
    if (active || !view.linked || !mount_path[0] || media_mark_count() > sizeof(media_batch) / sizeof(media_batch[0])) return false;
    media_total = media_cursor = 0;
    for (size_t i = 0; i < media_count(); ++i) {
        if (multiple ? !media_marked(i) : i != selected) continue;
        media_batch[media_total++] = *media_item(i);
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
    strcpy(filename,view.files[view.selected]);
    drive_get_selection(&upload_selection);
    clear_console_upload(&console_upload);
    media_upload = false;
    if (start(UPLOAD)) snprintf(view.status,sizeof(view.status),"Guardando este respaldo en Drive…");
}

void drive_export_opened(void)
{
    if (!view.detail || active || view.review) return;
    strcpy(filename,view.files[view.selected]);
    drive_get_selection(&upload_selection);
    if (start(EXPORT)) snprintf(view.status,sizeof(view.status),"Exportando ZIP a la raíz de la SD…");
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
    return view.detail && view.backup.count && !view.review && !active ? opened_path : NULL;
}

void drive_back(void)
{
    if (active) {
        if (action == APPLY || action == RETRY) {
            restore_request_cancel();
            snprintf(view.status, sizeof(view.status), "Cancelando y verificando el estado anterior…");
        } else if (view.transfer || action == EXPORT) {
            atomic_store(&cancel,true);
            snprintf(view.status,sizeof(view.status),"Cancelando transferencia de Drive…");
        }
        return;
    }
    if (view.page == DRIVE_CLOUD && folder_depth && !view.slot_review) {
        --folder_depth;
        drive_refresh();
        return;
    }
    if (view.slot_source) {
        view.slot_source = view.slot_review = false;
        snprintf(view.status,sizeof(view.status),"Actualización del slot cancelada.");
        return;
    }
    if (view.review) { view.review = clone_all = false; return; }
    if (!view.detail && view.page == DRIVE_INCIDENTS) view.page = DRIVE_RECEIVED;
    view.detail = false;
    drive_refresh();
}

void drive_next_game(void)
{
    if (!view.detail || view.review || active || view.backup.game_count < 2) return;
    size_t i = 0;
    while (i < view.backup.game_count && view.backup.games[i] != view.backup.title_id) ++i;
    inspect_game = view.backup.games[(i+1) % view.backup.game_count];
    if (start(OPEN_BACKUP)) snprintf(view.status,sizeof(view.status),"Leyendo perfiles de otro juego…");
}

void drive_match_profiles(void)
{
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
    view.targets[view.profile] = id;
    snprintf(view.target_labels[view.profile],sizeof(view.target_labels[0]),"%.63s",name);
    view.include[view.profile] = true;
    return true;
}

void drive_target(int direction)
{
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
    if (!view.detail || view.review || active) return;
    size_t i = view.profile;
    if (!view.include[i] && view.backup.profiles[i].id && !view.targets[i]) drive_target(1);
    else view.include[i] = !view.include[i];
}

static void review_storage(uint32_t target, bool single)
{
    bool base;
    int present = restore_probe(view.backup.title_id,view.usb,target,&base);
    if (!base && !manual_storage) {
        bool other;
        int alternate = restore_probe(view.backup.title_id,!view.usb,target,&other);
        if (other) { view.usb = !view.usb; present = alternate; }
    }
    view.create_profile = single && present == 0;
}

void drive_clone_all(void)
{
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
    review_storage(maps[0].target,map_count == 1);
    clone_all = view.review = true;
    snprintf(view.status,sizeof(view.status),"A confirma copiar %.48s a %u cuentas en %s. B cancela.",
             view.backup.profiles[view.profile].name,(unsigned)map_count,view.usb ? "USB" : "la consola");
}

void drive_prepare_restore(void)
{
    if (!view.detail || active) return;
    if (view.restore.pending) {
        snprintf(view.status, sizeof(view.status), "Completa la recuperación en Incidencias.");
        return;
    }
    size_t total = 0;
    uint32_t target = 0;
    for (size_t i = 0; i < view.backup.count; ++i) {
        if (!view.include[i]) continue;
        for (size_t j = 0; j < i; ++j) if (view.include[j] && view.targets[i] == view.targets[j]) {
            snprintf(view.status, sizeof(view.status), "Elige un destino diferente para cada perfil.");
            return;
        }
        target = view.targets[i];
        ++total;
    }
    if (!total) {
        snprintf(view.status, sizeof(view.status), "Selecciona al menos un perfil y un destino.");
        return;
    }
    review_storage(target,total == 1);
    clone_all = false;
    view.review = true;
    snprintf(view.status, sizeof(view.status), "A confirma %u destinos en %s. B vuelve sin escribir.",
             (unsigned)total, view.usb ? "USB" : "memoria interna");
}

void drive_storage(void)
{
    if (view.detail && !view.review && !active) { view.usb = !view.usb; manual_storage = true; }
}

void drive_incident_discard(void)
{
    if (view.page != DRIVE_INCIDENTS || active) return;
    restore_result = view.restore;
    view.review = false;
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
    if (!view.detail || view.review || active) return;
    if (view.restore.pending || view.restore.can_retry || send_queue_uses_file(opened_path) || remove(opened_path) != 0) {
        snprintf(view.status, sizeof(view.status), "No se pudo quitar: revisa el archivo y las incidencias pendientes.");
        return;
    }
    view.detail = false;
    drive_refresh();
    snprintf(view.status, sizeof(view.status), "Copia local quitada de Recibidos.");
}

bool drive_lan_temporary(char *path, size_t capacity)
{
    if (!received_dir[0]) return false;
    mkdir(received_dir, 0777);
    int n = snprintf(path, capacity, "%s/.lan.part", received_dir);
    return n > 0 && (size_t)n < capacity;
}

int drive_lan_received(const char *path, const char *name, const char *digest, const char *source)
{
    if (!zip_name(name) || !safe_id(digest) || strlen(digest) != 64) return 0;
    BackupInfo info;
    if (!backup_read(path, &info, NULL, NULL)) return 0;
    char origin[100];
    snprintf(origin,sizeof(origin),"%.65s · Red local",source);
    if (!save_receipt(path,name,digest,origin)) return -1;
    new_receipt = true;
    return 1;
}

void drive_shutdown(void)
{
    if (active) {
        atomic_store(&cancel,true);
        restore_request_cancel();
        pthread_join(thread,NULL);
    }
    clear_console_upload(&console_upload);
    clear_console_upload(&failed_request.console);
    cJSON_Delete(remote_entries);
}
