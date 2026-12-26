#include "restore_feedback.h"
#include "home_menu.h"
#include "archive.h"
#include "file_browser.h"
#include "system_inventory.h"
#include <coreinit/systeminfo.h>
#include "cream_paths.h"
#include "lan.h"
#include "speedtest.h"
#include "ui.h"
#include "help_qr.h"
#include "wiimote_drawer.h"
#include "lan_screen_input.h"
#include "navigation_repeat.h"
#include "gallery_focus.h"
#include "localization.h"
#include "gesture_swipe.h"
#include "update.h"
#include "update_transaction.h"
#include "appearance_theme.h"
#include "input_preferences.h"
#include "controller_status.h"
#include "controller_notice.h"
#include "rest_controller_power.h"
#include "drive.h"
#include "media.h"
#include "movement_archive.h"
#include "video.h"
#include "perf.h"
#include "runtime_health.h"
#include "saves.h"
#include "send_queue.h"
#include "audio.h"
#include "cache_sweep.h"
#include <pthread.h>
#include <stdatomic.h>
#include <stdlib.h>
#include <sys/stat.h>
#include <dirent.h>
#include <errno.h>
#include <unistd.h>

#include <arpa/inet.h>
#include <coreinit/thread.h>
#include <coreinit/time.h>
#include <curl/curl.h>
#include <nn/ac/ac_c.h>
#include <stdio.h>
#include <string.h>
#include <vpad/input.h>
#include <padscore/kpad.h>
#include <proc_ui/procui.h>
#include <sysapp/launch.h>
#include <whb/log.h>
#include <whb/log_console.h>
#include <whb/proc.h>
#include <whb/sdcard.h>

enum { HEARTBEAT_MS = 5000 };
static unsigned char data[4097];

static const char *device_label(const LanServer *server)
{
    if (!strcmp(server->type, "windows_cemu")) return "PC";
    if (!strcmp(server->type, "android_cemu")) return "Android";
    if (!strcmp(server->type, "wiiu_app") || !strcmp(server->type, "wiiu_plugin")) return "Wii U";
    return "LAN";
}

static void migrate_sd_entry(const char *source, const char *destination)
{
    struct stat old, current;
    if (stat(source, &old) != 0) return;
    if (stat(destination, &current) != 0) {
        rename(source, destination);
        return;
    }
    if (!S_ISDIR(old.st_mode) || !S_ISDIR(current.st_mode)) return;
    DIR *directory = opendir(source);
    if (!directory) return;
    struct dirent *entry;
    while ((entry = readdir(directory))) {
        if (!strcmp(entry->d_name, ".") || !strcmp(entry->d_name, "..")) continue;
        char from[600], to[600];
        int a = snprintf(from, sizeof(from), "%s/%s", source, entry->d_name);
        int b = snprintf(to, sizeof(to), "%s/%s", destination, entry->d_name);
        if (a > 0 && b > 0 && (size_t)a < sizeof(from) && (size_t)b < sizeof(to))
            migrate_sd_entry(from, to);
    }
    closedir(directory);
    rmdir(source);
}

static void prepare_sd_layout(const char *mount)
{
    if (!mount) return;
    const char *directories[] = {CREAM_APP_DIR, CREAM_SD_DIR, CREAM_CONFIG_DIR};
    char from[360], to[360];
    for (size_t i = 0; i < sizeof(directories) / sizeof(*directories); ++i) {
        snprintf(to, sizeof(to), "%s%s", mount, directories[i]);
        mkdir(to, 0777);
    }
    static const struct { const char *old_path, *new_path; } moves[] = {
        {CREAM_APP_DIR "/CreamCloud SD", CREAM_SD_DIR},
        {CREAM_APP_DIR "/Configuracion", CREAM_CONFIG_DIR},
        {"/creamcloud-multimedia", CREAM_MEDIA_DIR},
        {"/creamcloud-recibidos", CREAM_RECEIVED_DIR},
        {"/creamcloud-temporal", CREAM_TEMP_DIR},
        {"/wiiu/apps/cremacloud/cache", CREAM_CONFIG_DIR "/cache"},
        {"/wiiu/apps/cremacloud/music", CREAM_CONFIG_DIR "/music"},
        {"/wiiu/apps/cremacloud/host.txt", CREAM_CONFIG_DIR "/host.txt"},
        {"/wiiu/apps/cremacloud/prueba.txt", CREAM_CONFIG_DIR "/prueba.txt"},
        {"/wiiu/apps/cremacloud/music.cfg", CREAM_CONFIG_DIR "/music.cfg"},
        {"/wiiu/apps/cremacloud/levels.cfg", CREAM_CONFIG_DIR "/levels.cfg"},
        {"/wiiu/apps/cremacloud/ui.ttf", CREAM_CONFIG_DIR "/ui.ttf"},
        {"/wiiu/apps/cremacloud/background.pcm", CREAM_CONFIG_DIR "/background.pcm"},
        {"/cream-cloud-video.cfg", CREAM_CONFIG_DIR "/video.cfg"},
        {"/creamcloud-lan-permisos.txt", CREAM_CONFIG_DIR "/lan-permisos.txt"},
        {"/creamcloud-lan-reglas.txt", CREAM_CONFIG_DIR "/lan-reglas.txt"},
        {"/creamcloud-juegos.txt", CREAM_CONFIG_DIR "/juegos.txt"},
        {"/creamcloud-juegos.txt.previous", CREAM_CONFIG_DIR "/juegos.txt.previous"},
        {"/.creamcloud-drive-session", CREAM_CONFIG_DIR "/drive-session"}
    };
    for (size_t i = 0; i < sizeof(moves) / sizeof(*moves); ++i) {
        snprintf(from, sizeof(from), "%s%s", mount, moves[i].old_path);
        snprintf(to, sizeof(to), "%s%s", mount, moves[i].new_path);
        migrate_sd_entry(from, to);
    }
    const char *data[] = {CREAM_MEDIA_DIR, CREAM_RECEIVED_DIR, CREAM_TEMP_DIR, CREAM_BACKUP_DIR};
    for (size_t i = 0; i < sizeof(data) / sizeof(*data); ++i) {
        snprintf(to, sizeof(to), "%s%s", mount, data[i]);
        mkdir(to, 0777);
    }
}

/* Online export is an explicit local copy of the user's existing
 * Dumpling files. No account identity is installed, no network involved. */
static atomic_bool online_stop,online_done;
static atomic_uint online_bytes,online_phase;
static struct {
    pthread_t thread;
    bool active,ok;
    char mount[192],notice[256];
    OnlineExportReceipt receipt;
    OnlineExportPlan plan;
} online_job;

/* Some SD FAT devoptab versions have no lstat implementation. */
static int online_stat(const char *path,struct stat *st)
{
#ifdef __WIIU__
    /* Wii U FAT devoptab has stat but not lstat. */
    return stat(path,st);
#else
    return lstat(path,st);
#endif
}

static bool online_file(const char *path, long expected)
{
    struct stat info;
    return online_stat(path, &info) == 0 && S_ISREG(info.st_mode) &&
        (expected < 0 || info.st_size == expected);
}

static bool online_verify_copy(const char *source,const char *destination)
{
    FILE *a=fopen(source,"rb"),*b=fopen(destination,"rb");
    bool ok=a && b;
    char first[4096],second[4096];
    while(ok && !atomic_load(&online_stop)){
        size_t x=fread(first,1,sizeof(first),a),y=fread(second,1,sizeof(second),b);
        if(x!=y || memcmp(first,second,x)){ok=false;break;}
        if(x<sizeof(first)){ok=!ferror(a)&&!ferror(b);break;}
    }
    if(a)fclose(a);if(b)fclose(b);
    return ok && !atomic_load(&online_stop);
}

static bool copy_online_entry(const char *source,const char *destination,unsigned depth,size_t *remaining,unsigned *entries)
{
    struct stat info;
    if(depth>=16 || !*entries || atomic_load(&online_stop) || online_stat(source,&info)!=0)return false;
    --*entries;
    if(S_ISREG(info.st_mode)){
        if(info.st_size<0 || (uint64_t)info.st_size>*remaining)return false;
        FILE *in=fopen(source,"rb");
        if(!in)return false;
        FILE *out=fopen(destination,"wb");
        bool ok=out!=NULL;
        char buffer[4096];size_t size;uint64_t copied=0;
        while(ok && !atomic_load(&online_stop) && (size=fread(buffer,1,sizeof(buffer),in))!=0){
            if(size>*remaining){ok=false;break;}
            *remaining-=size;copied+=size;
            ok=fwrite(buffer,1,size,out)==size;
            if(ok)atomic_fetch_add(&online_bytes,(unsigned)size);
        }
        ok=ok && !ferror(in) && copied==(uint64_t)info.st_size && !atomic_load(&online_stop);
        fclose(in);
        if(out && fclose(out)!=0)ok=false;
        if(!ok)remove(destination);
        return ok;
    }
    if(!S_ISDIR(info.st_mode) || mkdir(destination,0777)!=0)return false;
    DIR *dir=opendir(source);
    if(!dir)return false;
    struct dirent *entry;bool ok=true;
    while(ok && !atomic_load(&online_stop)){
        errno=0;entry=readdir(dir);
        if(!entry){ok=errno==0;break;}
        if(entry->d_name[0]=='.')continue;
        if(strpbrk(entry->d_name,"/\\:")){ok=false;break;}
        char from[768],to[768];
        int a=snprintf(from,sizeof(from),"%s/%s",source,entry->d_name);
        int b=snprintf(to,sizeof(to),"%s/%s",destination,entry->d_name);
        ok=a>0 && b>0 && (size_t)a<sizeof(from) && (size_t)b<sizeof(to) &&
            copy_online_entry(from,to,depth+1,remaining,entries);
    }
    closedir(dir);
    return ok && !atomic_load(&online_stop);
}

static bool online_verify_tree(const char *source,const char *destination,unsigned depth)
{
    struct stat a,b;
    if(depth>=16||atomic_load(&online_stop)||online_stat(source,&a)!=0||online_stat(destination,&b)!=0)return false;
    if(S_ISREG(a.st_mode))return S_ISREG(b.st_mode)&&a.st_size==b.st_size&&online_verify_copy(source,destination);
    if(!S_ISDIR(a.st_mode)||!S_ISDIR(b.st_mode))return false;
    DIR *dir=opendir(source);if(!dir)return false;
    bool ok=true;struct dirent *e;
    while(ok){
        errno=0;e=readdir(dir);if(!e){ok=errno==0;break;}
        if(e->d_name[0]=='.')continue;
        if(strpbrk(e->d_name,"/\\:")){ok=false;break;}
        char from[768],to[768];
        int x=snprintf(from,sizeof(from),"%s/%s",source,e->d_name),y=snprintf(to,sizeof(to),"%s/%s",destination,e->d_name);
        ok=x>0 && y>0 && x<(int)sizeof(from) && y<(int)sizeof(to) && online_verify_tree(from,to,depth+1);
    }
    closedir(dir);return ok;
}

static bool online_dump_dir(const char *path)
{
    struct stat st;return online_stat(path,&st)==0&&S_ISDIR(st.st_mode);
}
static bool online_layout_root(const char *root)
{
    char path[768];
    snprintf(path,sizeof(path),"%s/otp.bin",root);if(!online_file(path,1024))return false;
    snprintf(path,sizeof(path),"%s/seeprom.bin",root);if(!online_file(path,512))return false;
    snprintf(path,sizeof(path),"%s/mlc01",root);if(online_dump_dir(path))return true;
    /* Recent Dumpling releases place MLC under Online Files/<account>/mlc01,
       with OTP/SEEPROM at the common root. Keep each account's folder intact. */
    DIR *dir=opendir(root);if(!dir)return false;
    bool found=false;struct dirent *e;
    unsigned limit=8192;
    while(limit--&&!atomic_load(&online_stop)&&(e=readdir(dir))){
        if(e->d_name[0]=='.'||strpbrk(e->d_name,"/\\:"))continue;
        int n=snprintf(path,sizeof(path),"%s/%s/mlc01",root,e->d_name);
        if(n>0&&n<(int)sizeof(path)&&online_dump_dir(path)){found=true;break;}
    }
    closedir(dir);return found;
}
static bool online_find_dump(const char *mount,char *source,size_t n)
{
    const char *paths[]={"/dumpling/Online Files","/Dumpling/Online Files","/dumpling/online_files","/Dumpling/online_files"};
    for(unsigned i=0;i<sizeof(paths)/sizeof(paths[0]);++i){
        int used=snprintf(source,n,"%s%s",mount,paths[i]);
        if(used>0&&(size_t)used<n&&online_layout_root(source))return true;
    }
    source[0]=0;return false;
}

/* Clean only the uniquely created hidden staging folder, without following
 * links or touching any pre-existing dump or published backup. */
static void online_clear_stage(const char *path,unsigned depth)
{
    struct stat st;
    if(depth>=18 || online_stat(path,&st)!=0)return;
    if(!S_ISDIR(st.st_mode)){remove(path);return;}
    DIR *dir=opendir(path);if(!dir)return;
    struct dirent *e;
    while((e=readdir(dir))){
        if(!strcmp(e->d_name,".") || !strcmp(e->d_name,"..") || strpbrk(e->d_name,"/\\:"))continue;
        char child[768];int n=snprintf(child,sizeof(child),"%s/%s",path,e->d_name);
        if(n>0 && n<(int)sizeof(child))online_clear_stage(child,depth+1);
    }
    closedir(dir);rmdir(path);
}

extern uint32_t online_act_init(void) asm("Initialize__Q2_2nn3actFv");
extern uint32_t online_act_finish(void) asm("Finalize__Q2_2nn3actFv");
extern uint32_t online_act_current(void) asm("GetPersistentId__Q2_2nn3actFv");
static bool online_running(void){return !atomic_load(&online_stop);}
static void online_verifying(void){atomic_store(&online_phase,ONLINE_VERIFY);}
static uint32_t online_current_profile(void)
{
    if(online_act_init()!=0)return 0;
    const uint32_t id=online_act_current();online_act_finish();
    return id>=0x80000000u&&id!=0xffffffffu?id:0;
}
static bool prepare_active_account_export(const char *mount,const char *part,uint32_t expected)
{
    if(!online_running())return false;
    const uint32_t id=online_current_profile();
    if(!id||id!=expected)return false;
    ArchiveProfile account={.id=id};snprintf(account.name,sizeof(account.name),"Active profile");
    char file[600];int n=snprintf(file,sizeof(file),"%s/Active-account.zip",part);
    if(n<=0||n>=(int)sizeof(file))return false;
    FILE *out=fopen(file,"w+b");if(!out)return false;
    atomic_store(&online_phase,ONLINE_COPY);
    const char *error=NULL;
    bool ok=archive_account_local_verified(out,mount,&account,online_running,online_verifying,&error);
    if(fflush(out)!=0)ok=false;
    if(fclose(out)!=0)ok=false;
    /* The verifier may have moved the ZIP cursor. The result must describe
       the actual, closed, verified file, never that transient offset. */
    struct stat completed;
    if(ok){
        ok=online_stat(file,&completed)==0 && S_ISREG(completed.st_mode) &&
            completed.st_size>0 && (uint64_t)completed.st_size<=UINT32_MAX;
        if(ok)atomic_store(&online_bytes,(unsigned)completed.st_size);
    }
    if(!ok)remove(file);
    return ok&&online_running();
}
static bool prepare_online_export(const char *mount,const OnlineExportPlan *plan,char *notice,size_t capacity,OnlineExportReceipt *receipt)
{
    memset(receipt,0,sizeof(*receipt));
    if(!mount){
        snprintf(notice,capacity,"%s",cc_text(CC_TX_COULD_NOT_MOUNT_THE_SD_CARD_0693));return false;
    }
    char source[360];
    const bool dumpling=plan->scope==ONLINE_SCOPE_DUMPLING;
    if(dumpling&&!online_find_dump(mount,source,sizeof(source))){
        snprintf(notice,capacity,"%s",cc_text(CC_TX_ONLINE_DUMP_MISSING));return false;
    }
    if(!dumpling&&plan->scope!=ONLINE_SCOPE_ACTIVE){
        snprintf(notice,capacity,"%s",cc_text(CC_TX_ONLINE_START_FAILED));return false;
    }
    char root[400],part[450],final[450];struct stat existing;
    unsigned long long id=(unsigned long long)OSGetTime();
    OnlineExportReceipt candidate;
    size_t remaining=128*1024*1024;unsigned entries=8192;
    bool ok=false;
    if(!online_receipt_prepare(&candidate,id,dumpling))goto failed;
    snprintf(root,sizeof(root),"%s" CREAM_CONFIG_DIR "/Online",mount);
    mkdir(root,0777);
    if(online_stat(root,&existing)!=0 || !S_ISDIR(existing.st_mode))goto failed;
    snprintf(part,sizeof(part),"%s/.preparando-%llx",root,id);
    snprintf(final,sizeof(final),"%s/Online-%llx",root,id);
    /* Stage the exact private dump layout. No cross-account merging, emulator
       injection, credentials readout, or network request is made. */
    if(online_stat(part,&existing)==0||errno!=ENOENT)goto failed;
    /* Create the staging root ourselves before any cleanup can be authorized. */
    if(mkdir(part,0777)!=0)goto failed;
    if(!dumpling){ok=prepare_active_account_export(mount,part,plan->profile);}
    else {
    atomic_store(&online_phase,ONLINE_COPY);
    DIR *dir=opendir(source);ok=dir!=NULL;
    struct dirent *entry;
    while(ok&&!atomic_load(&online_stop)){
        errno=0;entry=readdir(dir);if(!entry){ok=errno==0;break;}
        if(entry->d_name[0]=='.')continue;
        if(strpbrk(entry->d_name,"/\\:")){ok=false;break;}
        char from[768],to[768];
        int a=snprintf(from,sizeof(from),"%s/%s",source,entry->d_name);
        int b=snprintf(to,sizeof(to),"%s/%s",part,entry->d_name);
        ok=a>0&&b>0&&a<(int)sizeof(from)&&b<(int)sizeof(to)&&copy_online_entry(from,to,1,&remaining,&entries);
    }
    if(dir)closedir(dir);
    if(ok&&!atomic_load(&online_stop)){
        atomic_store(&online_phase,ONLINE_VERIFY);
        ok=online_verify_tree(source,part,0);
    }else ok=false;
    }
    if(ok&&!atomic_load(&online_stop)){
        atomic_store(&online_phase,ONLINE_PUBLISH);
        ok=!atomic_load(&online_stop) && online_stat(final,&existing)!=0 && errno==ENOENT && rename(part,final)==0;
    }else ok=false;
    if(ok){
        candidate.verified_bytes=atomic_load(&online_bytes);candidate.manual_export=plan->manual;
        candidate.valid=true;*receipt=candidate;
        snprintf(notice,capacity,"%s",cc_text(CC_TX_ONLINE_RESULT_SAVED));return true;
    }
    online_clear_stage(part,0);
failed:
    snprintf(notice,capacity,"%s",cc_text(atomic_load(&online_stop)?CC_TX_ONLINE_EXPORT_CANCELLED:dumpling?CC_TX_COPY_INCOMPLETE_CHECK_FREE_SPACE_ON_SD_0317:CC_TX_ONLINE_ACTIVE_UNAVAILABLE));
    return false;
}

static void *online_export_run(void *unused)
{
    (void)unused;
    OSThread *worker=OSGetCurrentThread();
    OSSetThreadAffinity(worker,OS_THREAD_ATTRIB_AFFINITY_ANY);
    if(OSGetThreadPriority(worker)<23)OSSetThreadPriority(worker,23);
    online_job.ok=prepare_online_export(online_job.mount,&online_job.plan,online_job.notice,sizeof(online_job.notice),&online_job.receipt);
    atomic_store_explicit(&online_done,true,memory_order_release);
    return NULL;
}

static bool online_export_start(const char *mount,OnlineExportPlan plan,bool sharing)
{
    if(!online_plan_can_start(&plan,sharing))return false;
    if(online_job.active || !mount || !*mount || strlen(mount)>=sizeof(online_job.mount))return false;
    online_job.plan=plan;
    snprintf(online_job.mount,sizeof(online_job.mount),"%s",mount);
    online_job.ok=false;online_job.receipt=(OnlineExportReceipt){0};online_job.notice[0]=0;
    atomic_store(&online_stop,false);atomic_store(&online_done,false);atomic_store(&online_bytes,0);atomic_store(&online_phase,ONLINE_PREPARE);
    online_job.active=pthread_create(&online_job.thread,NULL,online_export_run,NULL)==0;
    return online_job.active;
}

static void online_export_shutdown(void)
{
    if(!online_job.active)return;
    atomic_store(&online_stop,true);pthread_join(online_job.thread,NULL);online_job.active=false;
}

static bool find_manual_host(LanServer *server, char *test_path, size_t path_size)
{
    const char *mount = WHBGetSdCardMountPath();
    char config_path[256];
    snprintf(config_path, sizeof(config_path), "%s" CREAM_CONFIG_DIR "/host.txt", mount);
    snprintf(test_path, path_size, "%s" CREAM_CONFIG_DIR "/prueba.txt", mount);

    FILE *config = fopen(config_path, "r");
    if (!config) return false;
    char host[64];
    bool read = fgets(host, sizeof(host), config) != NULL;
    fclose(config);
    if (!read) return false;

    struct in_addr address;
    host[strcspn(host, "\r\n")] = '\0';
    if (inet_pton(AF_INET, host, &address) != 1) {
        WHBLogPrint(cc_text(CC_TX_HOST_TXT_MUST_CONTAIN_A_VALID_IPV4_ADD_1174));
        return false;
    }

    inet_ntop(AF_INET, &address, server->host, sizeof(server->host));
    server->port = LAN_DEFAULT_PORT;
    strcpy(server->name, "IP de host.txt");
    return true;
}

static void show_selected(const LanServer *servers, size_t count, size_t selected)
{
    if (!count) return;
    const LanServer *server = &servers[selected];
    WHBLogPrintf("%u/%u: %s [%s] %s:%u", (unsigned)selected + 1, (unsigned)count,
                 server->name, device_label(server), server->host, server->port);
}

/* Reachable discovery candidates are separate from verified/connected sessions. */
static LanServer nearby[LAN_MAX_SERVERS],ignored_during_scan[LAN_MAX_SERVERS*2];
static size_t nearby_count,ignored_during_scan_count;
static bool inventory_has_host(const LanServer *a,size_t n,const char *host){
    for(size_t i=0;i<n;++i)if(!strcmp(a[i].host,host))return true;
    return false;
}
static void inventory_remove_host(LanServer *a,size_t *n,const char *host){
    size_t out=0;
    for(size_t i=0;i<*n;++i)if(strcmp(a[i].host,host)){if(out!=i)a[out]=a[i];++out;}
    *n=out;
}
static struct {
    pthread_t thread;
    atomic_bool cancel, done;
    bool started;
    unsigned setup_kind; /* 0 normal discovery, 1 wizard discovery, 2 wizard ping */
    bool probe_ok;int probe_ms;
    LanServer found[LAN_MAX_SERVERS];
    LanServer manual;
    size_t count;
} discovery;
static LanServer setup_lan_found[LAN_MAX_SERVERS];

static bool discovery_running(void)
{
    return !atomic_load(&discovery.cancel);
}

static size_t scan(LanServer *servers, const LanServer *manual)
{
    WHBLogPrint(cc_text(CC_TX_SEARCHING_THE_NETWORK_FOR_CREAM_CLOUD_0231));
    size_t count = lan_discover(servers, discovery_running);
    WHBLogPrintf("Servidores descubiertos: %u", (unsigned)count);
    bool manual_already_listed = false;
    for (size_t i = 0; manual && i < count; ++i) {
        if (servers[i].port == manual->port && !strcmp(servers[i].host, manual->host)) {
            manual_already_listed = true;
            break;
        }
    }
    /* A saved address is a convenience, not evidence of post-drop discovery. */
    if (manual && !lan_peer_excluded(manual) && !manual_already_listed && count < LAN_MAX_SERVERS)
        servers[count++] = *manual;
    if (!count) WHBLogPrint(cc_text(CC_TX_START_THE_LAN_SERVER_ON_PC_OR_ANDROID_0513));
    show_selected(servers, count, 0);
    return count;
}

static void *scan_worker(void *unused)
{
    (void)unused;
    if(discovery.setup_kind==2)discovery.probe_ok=lan_measure_probe(&discovery.manual,discovery_running,&discovery.probe_ms);
    else if(discovery.setup_kind==1)discovery.count=lan_discover_private(discovery.found,discovery_running);
    else discovery.count = scan(discovery.found, discovery.manual.port ? &discovery.manual : NULL);
    atomic_store(&discovery.done, true);
    return NULL;
}

static bool start_scan_kind(const LanServer *manual,unsigned setup_kind)
{
    if (discovery.started) return false;
    ignored_during_scan_count=0;
    discovery.manual = manual ? *manual : (LanServer){0};
    discovery.setup_kind=setup_kind;discovery.probe_ms=-1;discovery.probe_ok=false;
    atomic_store(&discovery.cancel, false);
    atomic_store(&discovery.done, false);
    home_menu_protect();
    discovery.started = pthread_create(&discovery.thread, NULL, scan_worker, NULL) == 0;
    return discovery.started;
}
static bool start_scan(const LanServer *manual){return start_scan_kind(manual,0);}
static void setup_lan_cancel(void){
    if(discovery.started&&discovery.setup_kind)atomic_store(&discovery.cancel,true);
}

static bool send_file(const LanServer *server, const char *path)
{
    FILE *file = fopen(path, "rb");
    if (!file) {
        WHBLogPrint(cc_text(CC_TX_COULD_NOT_OPEN_PRUEBA_TXT_ON_SD_0659));
        return false;
    }
    size_t length = fread(data, 1, sizeof(data), file);
    int read_error = ferror(file);
    fclose(file);
    if (read_error || length == 0 || length > 4096) {
        WHBLogPrint(cc_text(CC_TX_PRUEBA_TXT_MUST_BE_BETWEEN_1_AND_4096_1181));
        return false;
    }
    home_menu_protect();
    return lan_send_file(server, data, length);
}

static bool start_network(bool *ac)
{
    if (!*ac) *ac = NNResult_IsSuccess(ACInitialize());
    if (*ac && NNResult_IsSuccess(ACConnect()) &&
        curl_global_init(CURL_GLOBAL_DEFAULT) == CURLE_OK) return true;
    WHBLogPrint(cc_text(CC_TX_OFFLINE_CHECK_THE_WII_U_CONNECTION_AND_0964));
    return false;
}

/* Only explicit wizard row activation may start LAN discovery or a read-only
   protocol ping. Never add to the live inventory or pair/send user files. */
static void setup_lan_choose(SetupWizard *w,unsigned row,bool *network,bool *ac){
    if(discovery.started||row>2)return;
    if(row==1){
        if(w->lan_count){
            w->lan_selected=(w->lan_selected+1u)%w->lan_count;
            snprintf(w->lan_name,sizeof w->lan_name,"%s",setup_lan_found[w->lan_selected].name);
            w->lan_state=SETUP_LAN_FOUND;w->lan_ms=-1;
        }
        return;
    }
    if(row==2&&(!w->lan_count||w->lan_selected>=w->lan_count))return;
    if(!*network)*network=start_network(ac);
    if(row==0){w->lan_count=w->lan_selected=0;w->lan_name[0]=0;w->lan_ms=-1;}
    if(!*network||!start_scan_kind(row==2?&setup_lan_found[w->lan_selected]:NULL,row==2?2:1)){
        w->lan_state=SETUP_LAN_START_FAILED;return;
    }
    w->lan_state=row==2?SETUP_LAN_PINGING:SETUP_LAN_SCANNING;
}
static void setup_lan_complete(SetupWizard *w){
    if(w->active&&!atomic_load(&discovery.cancel)){
        if(discovery.setup_kind==1){
            w->lan_count=(unsigned)(discovery.count>LAN_MAX_SERVERS?LAN_MAX_SERVERS:discovery.count);
            w->lan_selected=0;w->lan_name[0]=0;
            memcpy(setup_lan_found,discovery.found,w->lan_count*sizeof(*setup_lan_found));
            if(w->lan_count)snprintf(w->lan_name,sizeof w->lan_name,"%s",setup_lan_found[0].name);
            w->lan_state=w->lan_count?SETUP_LAN_FOUND:SETUP_LAN_EMPTY;
        }else{
            w->lan_ms=discovery.probe_ms;
            w->lan_state=discovery.probe_ok?SETUP_LAN_PING_OK:SETUP_LAN_PING_FAILED;
        }
    }
    discovery.setup_kind=0;
}
static bool start_host(char ip[16])
{
    if (!lan_host_start()) {
        WHBLogPrint(cc_text(CC_TX_COULD_NOT_OPEN_TCP_HOST_8765_PRESS_TO_0652));
        return false;
    }
    uint32_t assigned_ip = 0;
    ip[0] = '\0';
    if (NNResult_IsSuccess(ACGetAssignedAddress(&assigned_ip)) && assigned_ip) {
        struct in_addr address = { .s_addr = htonl(assigned_ip) };
        if (inet_ntop(AF_INET, &address, ip, 16)) {
            WHBLogPrintf("Host Wii U: http://%s:%u", ip, LAN_DEFAULT_PORT);
            return true;
        }
    }
    WHBLogPrint(cc_text(CC_TX_HOST_ACTIVE_ON_TCP_8765_NO_IPV4_ADDRES_0497));
    return true;
}

static bool system_exit,update_exit_requested,update_restart_requested;
static FILE *diagnostic;
static size_t diagnostic_bytes;

static void write_diagnostic(const char *message)
{
    if (!diagnostic || diagnostic_bytes >= 512 * 1024) return;
    int written = fputs(message, diagnostic);
    if (written < 0) return;
    diagnostic_bytes += strlen(message);
    fflush(diagnostic);
}

static void stop_diagnostic(void)
{
    if (!diagnostic) return;
    WHBLogPrint(cc_text(CC_TX_LAN_CAPTURE_ENDED_0468));
    WHBRemoveLogHandler(write_diagnostic);
    fclose(diagnostic);
    diagnostic = NULL;
}

static bool start_diagnostic(void)
{
    char path[256];
    snprintf(path, sizeof(path), "%s/cream-cloud-lan.log", WHBGetSdCardMountPath());
    diagnostic = fopen(path, "a");
    if (!diagnostic) return false;
    if (fseek(diagnostic, 0, SEEK_END) != 0) {
        fclose(diagnostic);
        diagnostic = NULL;
        return false;
    }
    long offset = ftell(diagnostic);
    if (offset < 0 || offset >= 512 * 1024 || !WHBAddLogHandler(write_diagnostic)) {
        fclose(diagnostic);
        diagnostic = NULL;
        return false;
    }
    diagnostic_bytes = (size_t)offset;
    WHBLogPrint("\n--- Cream Cloud Wii U: inicio captura LAN ---");
    return true;
}

static uint32_t stick_navigation(float x, float y, uint32_t *previous)
{
    uint32_t direction = 0;
    float horizontal = x < 0 ? -x : x;
    float vertical = y < 0 ? -y : y;
    if (horizontal > vertical && horizontal > 0.58f)
        direction = x < 0 ? VPAD_BUTTON_LEFT : VPAD_BUTTON_RIGHT;
    else if (vertical > 0.58f)
        direction = y < 0 ? VPAD_BUTTON_DOWN : VPAD_BUTTON_UP;
    uint32_t pressed = direction & ~*previous;
    *previous = direction;
    return pressed;
}

enum { REST_INPUT_STALE_MS = 350 };
static bool wiimote_plus_held,wiimote_plus_pressed,wiimote_plus_released,wiimote_button_activity;
static unsigned external_plus_kind=CC_PAD_REMOTE,external_plus_epoch;
static int external_plus_channel=-1,external_action_channel=-1,external_pointer_channel=-1;
static WiiDrawerContact remote_drawer;
static uint64_t external_plus_seen;
static CcRemotePlusTap remote_plus_taps[4];
static CcPadEpisode external_episode[4];
static unsigned active_controller_kind=CC_PAD_GAMEPAD;
static int active_controller_channel=-1;
static CcBattery gamepad_battery,external_battery[4];
static CcPadNotice pad_notices[5]; /* 0–3 WPAD, 4 VPAD. */
static bool controller_notice_dirty,controller_notice_quiet;
static void controller_notice_emit(unsigned slot,unsigned kind,unsigned event);
static void controller_notice_absent(unsigned slot,uint64_t now){
    const unsigned kind=pad_notices[slot].kind;
    if(cc_pad_notice_absent(&pad_notices[slot],now))controller_notice_emit(slot,kind,CC_PAD_NOTICE_LOST);
}
static void controller_notice_suspend(void){
    for(unsigned i=0;i<5;++i)cc_pad_notice_suspend(&pad_notices[i]);
}
static uint64_t gamepad_seen,external_seen[4],external_battery_poll[4];
static uint32_t external_note_held[4],gamepad_note_held,external_slider_held[4],gamepad_slider_held;
static uint32_t concentration_external_confirm[4];
static uint32_t gamepad_visual_held,external_visual_held[4],external_visual_stick[4];
static uint32_t cc_visual_gamepad(uint32_t held){
    uint32_t out=0;
#define V(key,button) if(held&VPAD_BUTTON_##button)out|=CC_PAD_BIT(PAD_##key)
    V(A,A);V(B,B);V(X,X);V(Y,Y);V(L,L);V(R,R);V(ZL,ZL);V(ZR,ZR);V(L3,STICK_L);V(R3,STICK_R);
    V(PLUS,PLUS);V(MINUS,MINUS);V(LEFT,LEFT);V(RIGHT,RIGHT);V(UP,UP);V(DOWN,DOWN);V(HOME,HOME);
#undef V
    return out;
}
static uint32_t cc_visual_pro(uint32_t held,bool pro){
    uint32_t out=0;
#define V(key,button) if(held&WPAD_PRO_BUTTON_##button)out|=CC_PAD_BIT(PAD_##key)
    V(A,A);V(B,B);V(X,X);V(Y,Y);V(L,L);V(R,R);V(ZL,ZL);V(ZR,ZR);
    V(PLUS,PLUS);V(MINUS,MINUS);V(LEFT,LEFT);V(RIGHT,RIGHT);V(UP,UP);V(DOWN,DOWN);V(HOME,HOME);
    if(pro){V(L3,STICK_L);V(R3,STICK_R);}
#undef V
    return out;
}
static uint32_t cc_visual_remote(uint32_t held,uint32_t extension,bool nunchuk){
    uint32_t out=0;
#define V(key,button) if(held&WPAD_BUTTON_##button)out|=CC_PAD_BIT(PAD_##key)
    V(A,A);V(B,B);V(X,1);V(Y,2);V(PLUS,PLUS);V(MINUS,MINUS);V(LEFT,LEFT);V(RIGHT,RIGHT);V(UP,UP);V(DOWN,DOWN);V(HOME,HOME);
#undef V
    if(nunchuk){if(extension&WPAD_NUNCHUK_BUTTON_C)out|=CC_PAD_BIT(PAD_ZR);if(extension&WPAD_NUNCHUK_BUTTON_Z)out|=CC_PAD_BIT(PAD_ZL);}
    return out;
}

static bool external_lcd_latch[4],external_lcd_request,external_nunchuk_notch;
static bool nunchuk_present[4],nunchuk_ready[4],remote_rest_combined[4];
static WiiRestChord nunchuk_chords[4];
static bool gamepad_notes_hold_fenced;
static NavRepeat gamepad_nav_repeat,setup_nav_repeat,external_nav_repeat[4];
static uint32_t setup_stick;
static bool nav_repeat_allowed(const UiView *v){
    if(v->update_notes_full||v->update_layer||v->gallery_full||v->media_detail||v->drop_plan||v->delete_dialog||v->offer_open)
        return false;
    return v->setup.active||v->settings_open||v->workspace_nav||v->cloud_workspace||v->connections_open||
        v->saved||v->gallery||v->files_open||v->history||v->sent_open||v->issues_open||
        v->queue_open||v->alerts_modal||(v->resting&&v->rest_rockola)||v->transfer.page!=TRANSFER_NONE;
}

static CcRumble remote_rumble;
static int rumble_channel=-1;
static bool rumble_motor;
static void controller_rumble_stop(void)
{
    if(rumble_channel>=0 && rumble_motor)WPADControlMotor((WPADChan)rumble_channel,false);
    rumble_motor=false;rumble_channel=-1;remote_rumble.enabled=false;
    if(active_controller_kind==CC_PAD_GAMEPAD)VPADStopMotor(VPAD_CHAN_0);
}
static void controller_select(unsigned kind,int channel)
{
    if(kind==active_controller_kind && channel==active_controller_channel)return;
    controller_rumble_stop();
    active_controller_kind=kind;active_controller_channel=channel;
    audio_remote_channel(kind==CC_PAD_REMOTE?channel:-1);
}
static void controller_external_battery(int channel,unsigned kind,bool charging,uint64_t now)
{
    if(external_battery[channel].kind!=kind && rumble_channel==channel)controller_rumble_stop();
    external_seen[channel]=now;
    const bool observed=cc_pad_notice_seen(&pad_notices[channel],kind,now);
    if(external_battery[channel].kind!=kind || now>=external_battery_poll[channel]) {
        const unsigned raw=WPADGetBatteryLevel((WPADChan)channel);
        external_battery[channel]=cc_external_battery(kind,raw,charging);
        external_battery_poll[channel]=now+2000;
        if(observed&&cc_pad_notice_battery(&pad_notices[channel],external_battery[channel],now))
            controller_notice_emit((unsigned)channel,kind,CC_PAD_NOTICE_LOW);
    } else external_battery[channel].charging=charging;
}
/* When changing speaker volume with another controller or touch, use the
 * active/recently observed Wii Remote only for this settings sample. Normal
 * notification ownership stays with controller_select. */
/* A slider owns its whole pointer contact from press to release. Persist only
 * once on release; IR/touch do not leak into page scrolls or row actions. */
typedef struct {bool active;unsigned kind,value;int left,right;uint64_t sample_at;} AudioSliderDrag;
static bool audio_slider_contact(UiView *v,unsigned source,bool began,bool held,bool cancel,int x,int y,uint64_t now,bool *dirty){
    static AudioSliderDrag drag[2];AudioSliderDrag *d=&drag[source];
    if(!d->active && began && !cancel && !v->audio_slider_active){
        int l=0,r=0,kind=ui_audio_slider_hit(v,x,y,&l,&r);if(kind<0||r<=l)return false;
        *d=(AudioSliderDrag){true,(unsigned)kind,101u,l,r,0};v->audio_slider_active=(unsigned)kind+1;
        if(!v->resting&&v->settings_open)v->settings_selected=(unsigned)kind>=UI_MUSIC_SLIDER_FIRST?(unsigned)kind-UI_MUSIC_SLIDER_FIRST:v->settings_page==UI_EFFECTS_PAGE?0:kind==3?10:3+kind;
        *dirty=true;
    }
    if(!d->active)return false;
    const bool valid=ui_audio_slider_valid(v,d->kind);
    if(!cancel&&valid&&(held||began)){
        int percent=(x-d->left)*100/(d->right-d->left);if(percent<0)percent=0;if(percent>100)percent=100;
        if(d->value!=(unsigned)percent){
            d->value=(unsigned)percent;
            if(d->kind>=UI_MUSIC_SLIDER_FIRST)ui_music_custom_slider(v,d->kind,d->value);
            else if(d->kind==3){audio_remote_preview_hold(true);audio_set_remote_speaker_level(d->value,false);}
            else if(d->kind==4)v->rest_seek_preview=d->value;
            else {
                audio_set_level(d->kind,(int)d->value,false);
                if(d->kind==1&&(!d->sample_at||now-d->sample_at>=160u)){audio_preview_cue(SOUND_ACCEPT);d->sample_at=now;}
            }
            *dirty=true;
        }
    }
    if(!held||cancel||!valid){
        if(d->value<=100){
            if(d->kind>=UI_MUSIC_SLIDER_FIRST){ /* live draft, saved only by Guardar */ }
            else if(d->kind==3){audio_set_remote_speaker_level(d->value,true);audio_remote_preview_hold(false);}
            else if(d->kind==4){uint32_t duration;if(!cancel&&valid&&audio_music_timeline(NULL,&duration))audio_music_seek((uint32_t)((uint64_t)duration*d->value/100u));}
            else {audio_set_level(d->kind,(int)d->value,true);if(d->kind==1&&!cancel)audio_preview_cue(SOUND_ACCEPT);}
        }
        d->active=false;v->audio_slider_active=0;*dirty=true;
    }
    return true;
}
static int controller_preview_remote(uint64_t now)
{
    if(active_controller_kind==CC_PAD_REMOTE&&active_controller_channel>=0&&active_controller_channel<4){
        const uint64_t seen=external_seen[active_controller_channel];
        if(external_battery[active_controller_channel].kind==CC_PAD_REMOTE&&
           seen&&now>=seen&&now-seen<=750u)return active_controller_channel;
    }
    int channel=-1;uint64_t recent=0;
    for(int i=0;i<4;++i)if(external_battery[i].kind==CC_PAD_REMOTE&&external_seen[i]>recent&&
        now>=external_seen[i]&&now-external_seen[i]<=750u){
        channel=i;recent=external_seen[i];
    }
    if(channel>=0)return channel;
    static int probed=-1;static uint64_t checked;
    if(!checked || now<checked || now-checked>=250u){
        checked=now;probed=-1;
        for(int i=0;i<4;++i){
            WPADExtensionType ext=WPAD_EXT_UNKNOWN;
            if(WPADProbe((WPADChan)i,&ext)==WPAD_ERROR_NONE &&
               (ext==WPAD_EXT_CORE||ext==WPAD_EXT_NUNCHUK||ext==WPAD_EXT_MPLUS||ext==WPAD_EXT_MPLUS_NUNCHUK)){
                probed=i;break;
            }
        }
    }
    return probed;
}
static void controller_support_enable(void)
{
    /* WUT padscore documents explicit support toggles. Some launch contexts
       leave Pro/remote support disabled; enable before reading any channel. */
    if(!WPADIsEnabledURC())WPADEnableURCC(TRUE);
    WPADEnableWiiRemote(TRUE);
}
static unsigned rest_probe_controllers(UiView *v)
{
    unsigned mask=0;v->rest_nunchuk_mask=0;
    for(int channel=0;channel<4;++channel){
        WPADExtensionType ext=WPAD_EXT_UNKNOWN;unsigned kind=CC_PAD_UNKNOWN;
        if(WPADProbe((WPADChan)channel,&ext)==WPAD_ERROR_NONE){
            if(ext==WPAD_EXT_CORE||ext==WPAD_EXT_NUNCHUK||ext==WPAD_EXT_MPLUS||ext==WPAD_EXT_MPLUS_NUNCHUK){kind=CC_PAD_REMOTE;if(ext==WPAD_EXT_NUNCHUK||ext==WPAD_EXT_MPLUS_NUNCHUK)v->rest_nunchuk_mask|=1u<<channel;}
            else if(ext==WPAD_EXT_PRO_CONTROLLER)kind=CC_PAD_PRO;
            else if(ext==WPAD_EXT_CLASSIC||ext==WPAD_EXT_MPLUS_CLASSIC)kind=CC_PAD_CLASSIC;
        }
        v->rest_controller_kinds[channel]=kind;
        if(kind!=CC_PAD_UNKNOWN)mask|=1u<<channel;
    }
    v->rest_controller_mask=mask;return mask;
}
static void external_plus_lost(int channel);
static void rest_disconnect_controller(unsigned channel,bool gamepad)
{
    if(channel>=4)return;
    cc_pad_notice_intent(&pad_notices[channel],OSTicksToMilliseconds(OSGetSystemTime()));
    if(rumble_channel==(int)channel)controller_rumble_stop();
    if(active_controller_channel==(int)channel)controller_select(gamepad?CC_PAD_GAMEPAD:CC_PAD_UNKNOWN,-1);
    audio_remote_preview_channel(-1);
    external_visual_held[channel]=external_visual_stick[channel]=0;
    if(external_seen[channel]){external_seen[channel]=0;external_battery[channel].valid=false;external_battery_poll[channel]=0;}
    cc_pad_observe(&external_episode[channel],false,0);external_plus_lost((int)channel);remote_plus_taps[channel]=(CcRemotePlusTap){0};
    WPADDisconnect((WPADChan)channel);
}
static void external_plus_lost(int channel)
{
    if(external_plus_channel==channel){external_plus_channel=-1;wiimote_plus_held=false;++external_plus_epoch;}
}
static void external_plus_poll(int channel,unsigned kind,bool pressed,bool held,bool released,uint64_t now)
{
    if(external_plus_channel==channel && external_plus_kind!=kind)external_plus_lost(channel);
    if(external_plus_channel<0 && pressed && !wiimote_plus_released){external_plus_channel=channel;++external_plus_epoch;}
    if(external_plus_channel!=channel)return;
    external_plus_kind=kind;external_plus_seen=now;
    wiimote_plus_pressed|=pressed;wiimote_plus_held=held;
    wiimote_plus_released|=released;
    if(released || (!held && !pressed))external_plus_channel=-1;
}
static void controller_rumble_tick(uint64_t now)
{
    if(rumble_channel<0)return;
    if(audio_level(2)<=0 || !external_seen[rumble_channel] || now<external_seen[rumble_channel] ||
       now-external_seen[rumble_channel]>2500){controller_rumble_stop();return;}
    const bool motor=cc_rumble_state(&remote_rumble,now);
    if(motor!=rumble_motor){WPADControlMotor((WPADChan)rumble_channel,motor);rumble_motor=motor;}
    if(!remote_rumble.enabled){rumble_channel=-1;rumble_motor=false;}
}
static void controller_rumble_pulse(const uint8_t *pattern,unsigned bits,unsigned strength)
{
    if(!ProcUIInForeground())return;
    if(bits>120)bits=120;
    uint8_t scaled[15];
    if(!cc_scale_motor(pattern,bits,strength,scaled)){controller_rumble_stop();return;}
    if(active_controller_kind==CC_PAD_GAMEPAD) {
        VPADControlMotor(VPAD_CHAN_0,scaled,bits);
        return;
    }
    const int ch=active_controller_channel;
    const uint64_t now=OSTicksToMilliseconds(OSGetSystemTime());
    if(ch<0 || ch>=4 || !external_seen[ch] || now-external_seen[ch]>2500)return;
    controller_rumble_stop();
    memcpy(remote_rumble.pattern,scaled,sizeof(scaled));
    remote_rumble.bits=bits;remote_rumble.began=now;remote_rumble.enabled=true;
    rumble_channel=ch;controller_rumble_tick(now);
}
static unsigned external_kind(unsigned extension)
{
    if(extension==WPAD_EXT_CORE||extension==WPAD_EXT_NUNCHUK||extension==WPAD_EXT_MPLUS||extension==WPAD_EXT_MPLUS_NUNCHUK)return CC_PAD_REMOTE;
    if(extension==WPAD_EXT_PRO_CONTROLLER)return CC_PAD_PRO;
    if(extension==WPAD_EXT_CLASSIC||extension==WPAD_EXT_MPLUS_CLASSIC)return CC_PAD_CLASSIC;
    return CC_PAD_UNKNOWN;
}
static void external_episode_reset(int ch)
{
    external_note_held[ch]=external_slider_held[ch]=external_visual_held[ch]=external_visual_stick[ch]=0;
    concentration_external_confirm[ch]=0;external_nav_repeat[ch]=(NavRepeat){0};
    external_lcd_latch[ch]=false;nunchuk_present[ch]=nunchuk_ready[ch]=remote_rest_combined[ch]=false;
    nunchuk_chords[ch]=(WiiRestChord){0};
    if(rumble_channel==ch)controller_rumble_stop();
    external_plus_lost(ch);remote_plus_taps[ch]=(CcRemotePlusTap){0};external_seen[ch]=0;external_battery[ch].valid=false;external_battery_poll[ch]=0;
}
static void rest_power_capture(UiView *v){
    v->rest_power_signature=rest_controller_signature(v->rest_controller_mask,v->rest_nunchuk_mask,v->rest_controller_kinds);
    for(unsigned ch=0;ch<4;++ch)v->rest_power_generations[ch]=external_episode[ch].generation;
}
static bool rest_power_unchanged(const UiView *v){
    if(v->rest_power_signature!=rest_controller_signature(v->rest_controller_mask,v->rest_nunchuk_mask,v->rest_controller_kinds))return false;
    for(unsigned ch=0;ch<4;++ch)if((v->rest_controller_mask&(1u<<ch))&&v->rest_power_generations[ch]!=external_episode[ch].generation)return false;
    return true;
}
static unsigned rest_preferred_choices(const UiView *v,uint64_t now){
    unsigned choices=v->rest_gamepad_live?1u:0u;
    for(unsigned ch=0;ch<4;++ch)if((v->rest_controller_mask&(1u<<ch))&&
        cc_pad_recent(&external_episode[ch],external_episode[ch].generation,external_seen[ch],now))choices|=1u<<(ch+1);
    return choices;
}
static void rest_apply_entry_preference(UiView *v,bool gamepad,uint64_t now)
{
    if(!v->rest_entry_enabled)return;
    const bool gp=gamepad&&gamepad_seen&&now>=gamepad_seen&&now-gamepad_seen<=750;
    if(v->queue_open||v->offer_open||v->transfer.page!=TRANSFER_NONE)return;
    /* One onboarding pass only. Re-probe the keeper before each request;
       never disconnect the last usable controller on a stale plan. */
    for(unsigned ch=0;ch<4;++ch){
        const unsigned mask=rest_probe_controllers(v);
        const unsigned drop=rest_entry_plan(v->rest_entry_enabled,v->rest_entry_keep,
            v->rest_entry_keep_generation,mask,gp,external_episode,external_seen,now,false);
        if(!drop)break;
        if(drop&(1u<<ch))rest_disconnect_controller(ch,gp);
    }
}
static uint32_t setup_remote_page_keys(uint32_t edges)
{
    return (edges&WPAD_BUTTON_MINUS?VPAD_BUTTON_L:0)|(edges&WPAD_BUTTON_PLUS?VPAD_BUTTON_R:0);
}
static uint32_t controller_buttons(WiiPointerCursor *pointer,const UiView *layout)
{
    uint32_t buttons=0;
    const bool status_only=ui_asym_presented_mode()==CC_ASYM_TV_STATUS;
    *pointer=(WiiPointerCursor){0};
    remote_drawer=(WiiDrawerContact){0};
    wiimote_plus_pressed=wiimote_plus_released=wiimote_button_activity=false;
    external_action_channel=external_pointer_channel=-1;external_lcd_request=external_nunchuk_notch=false;
    static uint32_t previous_stick[4];
    static WiiPointerTrack tracking[4];
    static WiiDrawerChord drawer_chords[4];
    static bool ir_enabled[4];
    static uint64_t last_read[4],probe_at[4];
    static uint32_t sampled_generation[4];
    static WiiRemoteOwner owner={.channel=-1};
    const uint64_t now=OSTicksToMilliseconds(OSGetSystemTime());
    wiimote_owner_idle(&owner,now);
    if(external_plus_channel>=0 && now-external_plus_seen>=REST_INPUT_STALE_MS){
        remote_plus_taps[external_plus_channel].eligible=false;external_plus_lost(external_plus_channel);
    }
    for (int channel=0;channel<4;++channel) {
        WiiPointerTrack *track=&tracking[channel];
        WiiDrawerChord *drawer=&drawer_chords[channel];
        wii_drawer_frame(drawer,now);
        wiimote_pointer_idle(track,now);
        KPADStatus pad={0};KPADError error=KPAD_ERROR_OK;
        if(KPADReadEx((KPADChan)channel,&pad,1,&error)==0) {
            /* No new sample is normal for an idle controller. A confirmed
               no-controller probe is different; clear all held/IR state. */
            if(error==KPAD_ERROR_INVALID_CONTROLLER||!probe_at[channel]||now-probe_at[channel]>=250){
                probe_at[channel]=now;WPADExtensionType ext=WPAD_EXT_UNKNOWN;
                const WPADError probed=WPADProbe((WPADChan)channel,&ext);
                if(probed==WPAD_ERROR_NO_CONTROLLER)controller_notice_absent((unsigned)channel,now);
                else if(probed==WPAD_ERROR_NONE)cc_pad_notice_seen(&pad_notices[channel],external_kind(ext),now);
                if(probed==WPAD_ERROR_NO_CONTROLLER&&
                    cc_pad_observe(&external_episode[channel],false,0)){
                    external_episode_reset(channel);previous_stick[channel]=0;
                    wiimote_owner_disconnect(&owner,channel);ir_enabled[channel]=false;
                    *track=(WiiPointerTrack){0};*drawer=(WiiDrawerChord){0};
                }
            }
            if(ir_enabled[channel] && now-last_read[channel]>=1200) {
                ir_enabled[channel]=false;
                *track=(WiiPointerTrack){0};
                *drawer=(WiiDrawerChord){0};
            }
            if(owner.channel==channel)remote_drawer=wii_drawer_contact(drawer);
            if(owner.channel==channel && track->cursor.visible && !pointer->visible){*pointer=track->cursor;external_pointer_channel=channel;}
            continue;
        }
        last_read[channel]=now;
        if(pad.error!=WPAD_ERROR_NONE) {
            external_note_held[channel]=external_slider_held[channel]=0;external_visual_held[channel]=external_visual_stick[channel]=0;external_nav_repeat[channel]=(NavRepeat){0};
            (void)wiimote_pointer_read(track,now,false,0,0,false,false);
            if(pad.error==WPAD_ERROR_NO_CONTROLLER) {
                controller_notice_absent((unsigned)channel,now);
                cc_pad_observe(&external_episode[channel],false,0);
                external_lcd_latch[channel]=false;nunchuk_present[channel]=nunchuk_ready[channel]=remote_rest_combined[channel]=false;nunchuk_chords[channel]=(WiiRestChord){0};
                ir_enabled[channel]=false;
                if(rumble_channel==channel)controller_rumble_stop();
                external_plus_lost(channel);remote_plus_taps[channel]=(CcRemotePlusTap){0};external_seen[channel]=0;external_battery[channel].valid=false;external_battery_poll[channel]=0;
                previous_stick[channel]=0;
                wiimote_owner_disconnect(&owner,channel);
                *track=(WiiPointerTrack){0};
                *drawer=(WiiDrawerChord){0};
            }else if(owner.channel==channel)remote_drawer=wii_drawer_contact(drawer);
            continue;
        }
        const unsigned kind_now=external_kind(pad.extensionType);
        if(kind_now==CC_PAD_UNKNOWN){
            if(cc_pad_observe(&external_episode[channel],false,0))external_episode_reset(channel);
            continue;
        }
        cc_pad_observe(&external_episode[channel],true,pad.extensionType);
        if(sampled_generation[channel]!=external_episode[channel].generation){
            sampled_generation[channel]=external_episode[channel].generation;
            external_episode_reset(channel);previous_stick[channel]=0;
            wiimote_owner_disconnect(&owner,channel);ir_enabled[channel]=false;
            *track=(WiiPointerTrack){0};*drawer=(WiiDrawerChord){0};
        }
        const bool is_pro=kind_now==CC_PAD_PRO,is_classic=kind_now==CC_PAD_CLASSIC;
        controller_external_battery(channel,kind_now,is_pro&&pad.pro.charging,now);
        const uint32_t neutral_held=is_pro?(pad.pro.hold|pad.pro.trigger)&~pad.pro.release:
            is_classic?(pad.classic.hold|pad.classic.trigger)&~pad.classic.release:(pad.hold|pad.trigger)&~pad.release;
        const bool ext_nunchuk=pad.extensionType==WPAD_EXT_NUNCHUK||pad.extensionType==WPAD_EXT_MPLUS_NUNCHUK;
        const uint32_t nh=ext_nunchuk?(pad.nunchuk.hold|pad.nunchuk.trigger)&~pad.nunchuk.release:0;
        if(!cc_pad_input(&external_episode[channel],!neutral_held&&!nh))continue;
        external_visual_held[channel]=external_visual_stick[channel]=0;external_note_held[channel]=external_slider_held[channel]=0; /* unknown extensions cannot retain an old D-pad hold */
        concentration_external_confirm[channel]=0;
        bool near_1=false,near_2=false;uint32_t nunchuk_nav=0;
        const bool remote=pad.extensionType==WPAD_EXT_CORE || pad.extensionType==WPAD_EXT_NUNCHUK ||
            pad.extensionType==WPAD_EXT_MPLUS || pad.extensionType==WPAD_EXT_MPLUS_NUNCHUK;
        const bool pointer_owner=remote&&wiimote_owner_accept(&owner,channel,now);
        if(remote) {
            if(!pointer_owner) {
                if(ir_enabled[channel])KPADDisableDPD((KPADChan)channel);
                ir_enabled[channel]=false;
                const WiiRestChord keys=track->rest;
                *track=(WiiPointerTrack){.rest=keys};*drawer=(WiiDrawerChord){0};
            }
            controller_external_battery(channel,CC_PAD_REMOTE,false,now);
            const uint32_t held=(pad.hold|pad.trigger)&~pad.release;
            concentration_external_confirm[channel]=(held&WPAD_BUTTON_A?VPAD_BUTTON_A:0)|(held&WPAD_BUTTON_B?VPAD_BUTTON_B:0);
            external_note_held[channel]=(held&WPAD_BUTTON_UP?VPAD_BUTTON_UP:0)|(held&WPAD_BUTTON_DOWN?VPAD_BUTTON_DOWN:0);
            external_slider_held[channel]=(held&WPAD_BUTTON_LEFT?VPAD_BUTTON_LEFT:0)|(held&WPAD_BUTTON_RIGHT?VPAD_BUTTON_RIGHT:0);
            const bool physical_plus=(held&WPAD_BUTTON_PLUS)!=0;
            const WiiRestKeys cup=wii_rest_keys(&track->rest,physical_plus,(held&WPAD_BUTTON_MINUS)!=0);
            const bool extended=pad.extensionType==WPAD_EXT_NUNCHUK||pad.extensionType==WPAD_EXT_MPLUS_NUNCHUK;
            WiiRestKeys nunchuk={0};
            const uint32_t nh=extended?(pad.nunchuk.hold|pad.nunchuk.trigger)&~pad.nunchuk.release:0;
            external_visual_held[channel]=cc_visual_remote(held,nh,extended);
            if(extended){
                const bool c=(nh&WPAD_NUNCHUK_BUTTON_C)!=0,z=(nh&WPAD_NUNCHUK_BUTTON_Z)!=0;
                if(!nunchuk_present[channel]){nunchuk_ready[channel]=!c&&!z;nunchuk_chords[channel]=(WiiRestChord){0};}
                if(held&(WPAD_BUTTON_A|WPAD_BUTTON_B)){
                    if(nunchuk_chords[channel].previous==3&&!cup.held)external_plus_lost(channel);
                    nunchuk_ready[channel]=false;nunchuk_chords[channel]=(WiiRestChord){0};
                }else if(!c&&!z)nunchuk_ready[channel]=true;
                if(nunchuk_ready[channel])nunchuk=wii_rest_keys(&nunchuk_chords[channel],c,z);
                const bool short_plus=cc_remote_plus_tap(&remote_plus_taps[channel],physical_plus,cup.held||nunchuk.held,now);
                const CcNunchukAction mapped=cc_nunchuk_shortcut(short_plus,cup.minus_tap,cup.held,cup.released,
                    nunchuk.plus_tap,nunchuk.minus_tap,nunchuk.held,nunchuk.released,track->grab.blocked||drawer->blocked,
                    cc_nunchuk_c_alias(layout->resting||layout->now_playing,layout->queue_open,layout->notch_preview_level));
                if(!layout->setup.active)switch(mapped){
                    case CC_NC_NOTCH:external_nunchuk_notch=true;buttons|=VPAD_BUTTON_MINUS;break;
                    case CC_NC_ALT1:near_1=true;break;
                    case CC_NC_ALT2:near_2=true;break; /* C uses the same context-aware action as physical 2. */
                    case CC_NC_DETAIL:buttons|=VPAD_BUTTON_ZR;break;
                    case CC_NC_RAIL:buttons|=VPAD_BUTTON_ZL;break;
                    default:break;
                }
                if(!cup.held&&!nunchuk.held&&!track->grab.blocked&&!drawer->blocked){
                    const uint32_t stick=stick_navigation(pad.nunchuk.stick.x,pad.nunchuk.stick.y,&previous_stick[channel]);
                    external_visual_stick[channel]=cc_visual_gamepad(previous_stick[channel]);
                    if(!(held&(WPAD_BUTTON_UP|WPAD_BUTTON_DOWN|WPAD_BUTTON_LEFT|WPAD_BUTTON_RIGHT))){
                        nunchuk_nav=stick;
                        if(stick)external_action_channel=channel;
                    }
                }else previous_stick[channel]=0;
            }else{
                if(nunchuk_present[channel]&&remote_rest_combined[channel]&&!physical_plus&&!cup.held)external_plus_lost(channel);
                nunchuk_ready[channel]=false;nunchuk_chords[channel]=(WiiRestChord){0};previous_stick[channel]=0;
            }
            nunchuk_present[channel]=extended;
            const bool combined=physical_plus||cup.held||nunchuk.held,previous=remote_rest_combined[channel];
            remote_rest_combined[channel]=combined;
            external_plus_poll(channel,CC_PAD_REMOTE,combined&&!previous,combined,!combined&&previous,now);
            if(!extended){
                const bool short_plus=cc_remote_plus_tap(&remote_plus_taps[channel],physical_plus,cup.held,now);
                if(!layout->setup.active){
                    if(short_plus&&ui_workspace_section(layout)>=0)buttons|=VPAD_BUTTON_ZL;
                    if(cup.minus_tap)buttons|=VPAD_BUTTON_MINUS;
                }
            }
            wiimote_button_activity=pad.trigger!=0 || cup.released || cup.plus_tap || cup.minus_tap||nunchuk.pressed||nunchuk.released||nunchuk.plus_tap||nunchuk.minus_tap;
            if(wiimote_button_activity)external_action_channel=channel;
        } else {
            nunchuk_present[channel]=nunchuk_ready[channel]=remote_rest_combined[channel]=false;nunchuk_chords[channel]=(WiiRestChord){0};
            if(owner.channel==channel && external_plus_kind==CC_PAD_REMOTE)external_plus_lost(channel);
            wiimote_owner_disconnect(&owner,channel);
            *drawer=(WiiDrawerChord){0};
        }
        if(pointer_owner && !ir_enabled[channel]) {
            KPADEnableDPD((KPADChan)channel);
            ir_enabled[channel]=true;
        } else if(!remote)ir_enabled[channel]=false;
        const bool remote_a_released=(pad.release&WPAD_BUTTON_A)!=0;
        const bool remote_b_released=(pad.release&WPAD_BUTTON_B)!=0;
        bool pointer_a=pointer_owner && wiimote_pointer_sample(track,now,pad.posValid>0,
            pad.pos.x,pad.pos.y,(pad.trigger&WPAD_BUTTON_A)!=0,(pad.hold&WPAD_BUTTON_A)!=0,remote_a_released);
        const uint32_t arrows=WPAD_BUTTON_LEFT|WPAD_BUTTON_RIGHT|WPAD_BUTTON_UP|WPAD_BUTTON_DOWN;
        if(!remote)*track=(WiiPointerTrack){0};
        else if(pointer_owner&&wiimote_focus_navigation(track,(pad.trigger&arrows)||nunchuk_nav,
                    (pad.trigger&WPAD_BUTTON_A)!=0,track->grab.blocked||remote_drawer.consumed)) {
            pointer_a=false;
        }
        bool back=remote&&!pointer_owner&&(pad.trigger&WPAD_BUTTON_B);
        if(pointer_owner){
            const bool point=track->cursor.visible;
            const bool tab=!status_only&&point&&ui_drawer_at(layout,track->cursor.x,track->cursor.y);
            const bool a=(pad.hold&WPAD_BUTTON_A)!=0,b=(pad.hold&WPAD_BUTTON_B)!=0;
            const bool down_a=(pad.trigger&WPAD_BUTTON_A)!=0,down_b=(pad.trigger&WPAD_BUTTON_B)!=0;
            wii_drawer_sample(drawer,now,point,tab,track->cursor.x,track->cursor.y,
                a,b,down_a||track->cursor.clicked,down_b,remote_a_released,remote_b_released);
            remote_drawer=wii_drawer_contact(drawer);
            if(remote_drawer.consumed){
                /* The dedicated drawer owns both buttons until release; no
                 * deferred tap, Back or generic scroll may consume its chord. */
                track->grab=(WiiScrollChord){0};
                track->cursor.grabbing=remote_drawer.down&&point;track->cursor.grab_block=true;
                track->cursor.clicked=track->cursor.held=false;pointer_a=true;
            }else{
                bool zone=!status_only && point && (pad.trigger&(WPAD_BUTTON_A|WPAD_BUTTON_B)) &&
                    !layout->now_playing&&!ui_now_playing_toast_at(layout,track->cursor.x,track->cursor.y)&&
                    (tab||ui_scroll_at(layout,track->cursor.x,track->cursor.y));
                back=wiimote_scroll_chord(&track->grab,point,zone,
                    !remote_a_released&&a,!remote_b_released&&b,
                    !remote_a_released&&down_a,!remote_b_released&&down_b);
                track->cursor.grabbing=track->grab.grabbing;track->cursor.grab_block=track->grab.blocked;
                if(track->grab.blocked){track->cursor.clicked=false;track->cursor.held=false;pointer_a=true;}
            }
        }
        if(track->cursor.visible && (!pointer->visible || (track->cursor.clicked && !pointer->clicked))) {
            *pointer=track->cursor;external_pointer_channel=channel;
        }
        if (pad.extensionType == WPAD_EXT_PRO_CONTROLLER || pad.extensionType == WPAD_EXT_CLASSIC || pad.extensionType == WPAD_EXT_MPLUS_CLASSIC) {
            // KPAD Pro and Classic share the same button bit assignments.
            const bool pro=pad.extensionType==WPAD_EXT_PRO_CONTROLLER;
            const unsigned kind=pro?CC_PAD_PRO:CC_PAD_CLASSIC;
            controller_external_battery(channel,kind,pro && pad.pro.charging,now);
            const uint32_t before_buttons=buttons;
            uint32_t in = pro ? pad.pro.trigger : pad.classic.trigger;
            const uint32_t held=pro?pad.pro.hold:pad.classic.hold;
            const uint32_t released=pro?pad.pro.release:pad.classic.release;
            const uint32_t lcdkeys=(held|in)&~released;
            in&=~released;
            external_visual_held[channel]=cc_visual_pro(lcdkeys,pro);
            if(pro&&layout->resting&&rest_lcd_chord_edge(true,!!(lcdkeys&WPAD_PRO_BUTTON_STICK_L),!!(lcdkeys&WPAD_PRO_BUTTON_STICK_R),&external_lcd_latch[channel]))
                external_lcd_request=true;
            if(!pro||!layout->resting)external_lcd_latch[channel]=false;
            if(layout->resting&&external_lcd_latch[channel])in&=~(WPAD_PRO_BUTTON_STICK_L|WPAD_PRO_BUTTON_STICK_R);
            concentration_external_confirm[channel]=((held&~released)&WPAD_PRO_BUTTON_A?VPAD_BUTTON_A:0)|((held&~released)&WPAD_PRO_BUTTON_B?VPAD_BUTTON_B:0);
            external_note_held[channel]=((held&~released)&WPAD_PRO_BUTTON_UP?VPAD_BUTTON_UP:0)|((held&~released)&WPAD_PRO_BUTTON_DOWN?VPAD_BUTTON_DOWN:0);
            external_slider_held[channel]=((held&~released)&WPAD_PRO_BUTTON_LEFT?VPAD_BUTTON_LEFT:0)|((held&~released)&WPAD_PRO_BUTTON_RIGHT?VPAD_BUTTON_RIGHT:0);
            external_plus_poll(channel,kind,(in&WPAD_PRO_BUTTON_PLUS)!=0,
                (lcdkeys&WPAD_PRO_BUTTON_PLUS)!=0,(released&WPAD_PRO_BUTTON_PLUS)!=0,now);
            float x = pad.extensionType == WPAD_EXT_PRO_CONTROLLER ? pad.pro.leftStick.x : pad.classic.leftStick.x;
            float y = pad.extensionType == WPAD_EXT_PRO_CONTROLLER ? pad.pro.leftStick.y : pad.classic.leftStick.y;
            buttons |= stick_navigation(x, y, &previous_stick[channel]);
            if (in & WPAD_PRO_BUTTON_ZL) buttons |= VPAD_BUTTON_ZL;
            if (in & WPAD_PRO_BUTTON_ZR) buttons |= VPAD_BUTTON_ZR;
            if (in & WPAD_PRO_BUTTON_MINUS) buttons |= VPAD_BUTTON_MINUS;
            if (in & WPAD_PRO_BUTTON_LEFT) buttons |= VPAD_BUTTON_LEFT;
            if (in & WPAD_PRO_BUTTON_RIGHT) buttons |= VPAD_BUTTON_RIGHT;
            if (in & WPAD_PRO_BUTTON_UP) buttons |= VPAD_BUTTON_UP;
            if (in & WPAD_PRO_BUTTON_DOWN) buttons |= VPAD_BUTTON_DOWN;
            if (in & WPAD_PRO_BUTTON_A) buttons |= VPAD_BUTTON_A;
            if (in & WPAD_PRO_BUTTON_B) buttons |= VPAD_BUTTON_B;
            if (in & WPAD_PRO_BUTTON_X) buttons |= VPAD_BUTTON_X;
            if (in & WPAD_PRO_BUTTON_Y) buttons |= VPAD_BUTTON_Y;
            if (in & WPAD_PRO_BUTTON_STICK_L) buttons |= VPAD_BUTTON_STICK_L;
            if (in & WPAD_PRO_BUTTON_STICK_R) buttons |= VPAD_BUTTON_STICK_R;
            /* Physical + uses the same hold state as the Wii Remote. */
            if (in & WPAD_PRO_BUTTON_L) buttons |= VPAD_BUTTON_L;
            if (in & WPAD_PRO_BUTTON_R) buttons |= VPAD_BUTTON_R;
            const uint32_t reserved = WPAD_PRO_BUTTON_L | WPAD_PRO_BUTTON_DOWN | WPAD_PRO_BUTTON_MINUS;
            if ((held & reserved) == reserved){buttons &= ~(VPAD_BUTTON_L | VPAD_BUTTON_DOWN | VPAD_BUTTON_MINUS);external_note_held[channel]=0;}
            const uint32_t hn=(held&~released);
            const uint32_t proheld=(hn&WPAD_PRO_BUTTON_UP?VPAD_BUTTON_UP:0)|(hn&WPAD_PRO_BUTTON_DOWN?VPAD_BUTTON_DOWN:0)|
                (hn&WPAD_PRO_BUTTON_LEFT?VPAD_BUTTON_LEFT:0)|(hn&WPAD_PRO_BUTTON_RIGHT?VPAD_BUTTON_RIGHT:0);
            if((held&reserved)!=reserved)buttons|=nav_repeat(&external_nav_repeat[channel],proheld?proheld:previous_stick[channel],
                buttons&~before_buttons,now,nav_repeat_allowed(layout));
            if(in || before_buttons!=buttons || (released&WPAD_PRO_BUTTON_PLUS))external_action_channel=channel;
        } else if(remote) {
            uint32_t in = pad.trigger&~pad.release;
            const uint32_t physical=pad.hold&~pad.release;
            const uint32_t remoteheld=(physical&WPAD_BUTTON_UP?VPAD_BUTTON_UP:0)|(physical&WPAD_BUTTON_DOWN?VPAD_BUTTON_DOWN:0)|
                (physical&WPAD_BUTTON_LEFT?VPAD_BUTTON_LEFT:0)|(physical&WPAD_BUTTON_RIGHT?VPAD_BUTTON_RIGHT:0);
            const uint32_t remoteedge=(in&WPAD_BUTTON_UP?VPAD_BUTTON_UP:0)|(in&WPAD_BUTTON_DOWN?VPAD_BUTTON_DOWN:0)|
                (in&WPAD_BUTTON_LEFT?VPAD_BUTTON_LEFT:0)|(in&WPAD_BUTTON_RIGHT?VPAD_BUTTON_RIGHT:0);
            const uint32_t navheld=remoteheld?remoteheld:nunchuk_present[channel]?previous_stick[channel]:0;
            const uint32_t navedge=remoteedge?remoteedge:nunchuk_nav;
            const uint32_t repeat=nav_repeat(&external_nav_repeat[channel],navheld,navedge,now,
                nav_repeat_allowed(layout)&&!track->grab.blocked&&!remote_drawer.consumed&&!(physical&WPAD_BUTTON_A));
            if(!track->grab.blocked&&!remote_drawer.consumed)buttons|=nunchuk_nav|repeat;
            if(repeat||nunchuk_nav)external_action_channel=channel;
            if(nunchuk_present[channel]){
                external_note_held[channel]=navheld&(VPAD_BUTTON_UP|VPAD_BUTTON_DOWN);
                external_slider_held[channel]=navheld&(VPAD_BUTTON_LEFT|VPAD_BUTTON_RIGHT);
            }

            if(layout->setup.active)buttons|=setup_remote_page_keys(in);
            if (in & WPAD_BUTTON_LEFT) buttons |= VPAD_BUTTON_LEFT;
            if (in & WPAD_BUTTON_RIGHT) buttons |= VPAD_BUTTON_RIGHT;
            if (in & WPAD_BUTTON_UP) buttons |= VPAD_BUTTON_UP;
            if (in & WPAD_BUTTON_DOWN) buttons |= VPAD_BUTTON_DOWN;
            if ((in & WPAD_BUTTON_A) && !pointer_a) buttons |= VPAD_BUTTON_A;
            if (back) buttons |= VPAD_BUTTON_B;
            /* During the updater, physical Remote 1/2 are the installed/
             * selected notes equivalents of L/R. Keep 2 for diagnostics
             * when there is only the installed note card; preserve READY's
             * restart and every other screen's normal X/Y mappings. */
            const bool update_keys=ui_update_sheet(layout)&&!layout->update_layer&&!update_ready_fence();
            const bool gallery_keys=layout->gallery&&layout->gallery_full&&!layout->queue_open&&!layout->offer_open&&!layout->settings_open&&
                !layout->alerts_modal&&!layout->drop_plan&&!layout->delete_dialog&&layout->transfer.page==TRANSFER_NONE;
            /* On the dedicated IP keypad 1 erases and 2 submits; no
             * phantom space or Y action can leak into discovery. */
            const bool account_keys=layout->saved&&layout->save_accounts&&!layout->account_panel&&!layout->queue_open&&
                !layout->settings_open&&!layout->offer_open&&!layout->alerts_modal&&!layout->drop_plan&&layout->transfer.page==TRANSFER_NONE;
            if ((in & WPAD_BUTTON_1)||near_1) buttons |= (layout->lan_ip_open||account_keys)?VPAD_BUTTON_Y:(update_keys||gallery_keys)?VPAD_BUTTON_L:VPAD_BUTTON_X;
            const bool archive_key=layout->history&&!layout->movement_open&&!layout->queue_open&&
                !layout->settings_open&&!layout->offer_open&&!layout->alerts_modal&&!layout->drop_plan;
            if ((in & WPAD_BUTTON_2)||near_2) buttons |= account_keys?VPAD_BUTTON_X:(layout->lan_ip_open||archive_key)?VPAD_BUTTON_PLUS:
                (gallery_keys||(update_keys&&(layout->update_notes_full||update_has_selected_notes(update_view())))||
                layout->update_layer==UPDATE_LAYER_OFFER)?VPAD_BUTTON_R:VPAD_BUTTON_Y;
            /* Plus and minus were resolved together before pointer dispatch. */
        }
    }
    /* A physical Nunchuk minus edge owns this external input frame, including
     * simultaneous stale 1/2 edges. It cannot become a second action. */
    return external_nunchuk_notch?VPAD_BUTTON_MINUS:buttons;
}

/* WHB can process RELEASE and ACQUIRE while the owner is inside a single
 * WHBProcIsRunning call. Polling ProcUIInForeground alone misses that edge. */
static atomic_bool home_audio_released;
static uint32_t home_media_release(void *unused)
{
    (void)unused;
    audio_suspend();video_os_release();
    atomic_store_explicit(&home_audio_released,true,memory_order_release);
    return 0;
}
static bool process_running(void)
{
    if (system_exit) return false;
    system_exit = !WHBProcIsRunning();
    return !system_exit;
}

static UiView view;
/* Slice SD traversal on the owner thread. No worker ever mutates the thumbnail
 * or save caches, and a slow card cannot monopolize a whole directory walk. */
static CcCacheSweep maintenance;
static unsigned maintenance_stage; /* 1 = icons/index inventory, 2 = thumbnails, 3 = approved cleanup */
static int maintenance_group;
static uint64_t maintenance_due,maintenance_wait,maintenance_draw;
static bool maintenance_ok,maintenance_clear_ok,maintenance_cleaning;
static void cache_begin(bool clear)
{
    cc_cache_sweep_close(&maintenance);maintenance=(CcCacheSweep){0};
    maintenance_group=(int)view.cache_group;maintenance_stage=clear?3:1;
    maintenance_ok=true;maintenance_clear_ok=true;maintenance_cleaning=clear;maintenance_due=maintenance_wait=maintenance_draw=0;
    view.cache_processed=0;view.cache_reclaimed=0;view.cache_feedback_until=0;view.cache_failed=false;view.settings_notice[0]=0;
    if(!clear){view.cache=(CacheInventory){0};view.media_cache_count=0;view.media_cache_bytes=0;}
    view.cache_page=clear?4:5;view.settings_selected=0;view.cache_measuring_storage=false;
}
static void cache_storage_measure(void)
{
    if(!maintenance_stage){cache_begin(false);view.cache_page=0;view.cache_measuring_storage=true;}
}
static bool cache_tick(uint64_t now)
{
    if(!maintenance_stage){
        if(view.cache_feedback_until && now>=view.cache_feedback_until){view.cache_feedback_until=0;return view.settings_open && view.cache_page==1;}
        return false;
    }
    if(now<maintenance_due)return false;
    maintenance_due=now+8;
    const int group=maintenance_stage==3?maintenance_group:CC_CACHE_INVENTORY;
    bool media=maintenance_stage==2 || (maintenance_stage==3 && group==4);
    if(!(media?media_cache_slice(&maintenance,group):saves_cache_slice(&maintenance,group))){
        if(!maintenance_wait)maintenance_wait=now+1600;
        if(now<maintenance_wait)return false;
        maintenance.ok=false;cc_cache_sweep_close(&maintenance);
    } else maintenance_wait=0;
    if(maintenance_stage==3){
        view.cache_processed=maintenance.removed;
        view.cache_reclaimed=maintenance.freed;
    }
    if(!maintenance.done){
        if(now<maintenance_draw)return false;
        maintenance_draw=now+120;return true;
    }
    maintenance_ok=maintenance_ok && maintenance.ok;
    if(maintenance_stage==3){
        maintenance_clear_ok=maintenance_ok;maintenance_ok=true;
        maintenance_stage=1;view.cache=(CacheInventory){0};view.media_cache_count=0;view.media_cache_bytes=0;
    } else if(maintenance_stage==1){
        for(unsigned i=0;i<3;++i){view.cache.counts[i]=maintenance.files[i];view.cache.bytes[i]=maintenance.bytes[i];}
        maintenance_stage=2;
    } else {
        view.media_cache_count=maintenance.files[4];view.media_cache_bytes=maintenance.bytes[4];
        view.cache.ready=maintenance_ok;
        if(maintenance_cleaning){
            size_t remaining=maintenance_group==4?view.media_cache_count:maintenance_group==3?
                view.cache.counts[0]+view.cache.counts[1]:view.cache.counts[maintenance_group];
            maintenance_ok=maintenance_ok && maintenance_clear_ok && !remaining;
        }
        view.cache_failed=!maintenance_ok;view.cache_measuring_storage=false;
        if(view.settings_open && (view.cache_page==4 || view.cache_page==5)){
            view.cache_page=1;view.settings_selected=maintenance_cleaning?(size_t)maintenance_group:0;
            view.cache_failed=!maintenance_ok;
            if(maintenance_cleaning){
                view.cache_feedback_until=now+720;
                snprintf(view.settings_notice,sizeof(view.settings_notice),"%s",cc_text(maintenance_ok?
                    CC_TX_CLEANUP_COMPLETE_0576:CC_TX_CLEANUP_INCOMPLETE_CHECK_SD_OR_WAIT_FO_0577));
                audio_play(maintenance_ok?SOUND_SUCCESS:SOUND_ERROR);
            }
        }
        maintenance_stage=0;
    }
    maintenance=(CcCacheSweep){0};maintenance_wait=0;return true;
}

enum { REST_HOLD_MS = 3000, REST_HOLD_AUDIO_DELAY_MS=150, REST_DISPLAY_POLL_MS=160 };
_Static_assert((unsigned)REST_HOLD_MS==(unsigned)CC_REMOTE_REST_MS,"Remote tap and Rest use the same threshold");

/* Only restore a mode this app actually acquired; HOME/exit leave the TV alone. */
static bool rest_wake_gamepad(bool *owned)
{
    if(!*owned)return true;
    VPADLcdMode mode;
    if((VPADGetLcdMode(VPAD_CHAN_0,&mode)==0 && mode==VPAD_LCD_ON) ||
       VPADSetLcdMode(VPAD_CHAN_0,VPAD_LCD_ON)==0) {
        *owned=false;
        return true;
    }
    return false;
}
typedef struct { uint64_t started_ms; unsigned source; bool settled; } RestHold;
typedef struct { unsigned progress,arc_progress; bool mute_plus,short_plus,enter,filling; } RestInput;

static RestInput rest_input(RestHold *hold,uint64_t now,bool allowed,
                            bool plus_pressed,bool plus_held,bool plus_released,
                            bool touch_pressed,bool touch_held)
{
    RestInput result={0};
    /* 1 is physical +; 2 is the cup touch hold target. */
    if(!hold->source && allowed && (plus_pressed || touch_pressed))
        *hold=(RestHold){now,touch_pressed?2u:1u,false};
    if(!hold->source)return result;
    result.mute_plus=true;
    const bool held=hold->source==1?plus_held:touch_held;
    if(!held) {
        result.short_plus=hold->source==1 && plus_released && !hold->settled && allowed;
        hold->source=0;
        return result;
    }
    if(!allowed)hold->settled=true;
    if(hold->settled)return result;
    const uint64_t elapsed=now-hold->started_ms;
    if(elapsed>=REST_HOLD_MS) {
        hold->settled=true;
        result.enter=true;
    } else {
        result.filling=true;
        result.progress=(unsigned)(elapsed*100/REST_HOLD_MS);
        result.arc_progress=(unsigned)(elapsed*2400/REST_HOLD_MS);
    }
    return result;
}
/* A tap still uses the controller's ordinary shortcut. Only a sustained
 * physical, Wiimote or touch press arms the separate existing fill voice;
 * the gesture, fill/ring response, and three-second threshold are unchanged. */
static bool rest_audio_ready(const RestHold *hold,const RestInput *input,uint64_t now)
{
    return input->filling && hold->source && !hold->settled && now>=hold->started_ms &&
        now-hold->started_ms>=REST_HOLD_AUDIO_DELAY_MS;
}
/* Input-owning sheets can bypass rest_input entirely. Consume a hold
 * already in flight until release, so a delayed sound cannot arm behind
 * the sheet or on its dismissal. */
static void rest_abort_hold(RestHold *hold){if(hold->source)hold->settled=true;}
static char saved_search_previous[sizeof(view.query)];
static uint64_t saved_search_feedback_after;

static bool clear_saved_search(void)
{
    if(cc_search_blank(view.query) && cc_search_blank(saved_search_previous))return false;
    view.query[0]=saved_search_previous[0]=0;
    saved_search_feedback_after=0;
    saves_set_filter(view.query);
    view.game_selected=view.save_control=0;
    ++view.search_revision;
    return true;
}

static void finish_saved_search(bool submit)
{
    const CcSearchEdit edit=cc_search_resolve(saved_search_previous,view.query,submit);
    view.save_search=false;
    if(edit==CC_SEARCH_CLEAR){
        clear_saved_search();audio_play(SOUND_BACK);
    }else if(edit==CC_SEARCH_APPLY){
        saves_set_filter(view.query);
        saved_search_feedback_after=OSGetSystemTime()+OSMillisecondsToTicks(200);
        view.game_selected=view.save_control=0;
        memcpy(saved_search_previous,view.query,sizeof(view.query));
        ++view.search_revision;audio_play(SOUND_SEARCH);
    }else{
        memcpy(view.query,saved_search_previous,sizeof(view.query));
        audio_play(SOUND_BACK);
    }
}

static void open_saved_search(void)
{
    memcpy(saved_search_previous,view.query,sizeof(view.query));
    saved_search_feedback_after=0;
    view.save_search=true;
    view.numeric_keys=false;
    view.shift_mode=0;
    view.last_shift=0;
    view.key_selected=0;view.key_pulse_at=0;view.search_suggestions.count=0;
    view.save_control=0;
    audio_play(SOUND_OPEN);
}

static void switch_saved_favorites(void)
{
    saves_switch_favorites(view.query);
    saved_search_feedback_after=0;
    view.game_selected=0;
    audio_play(saves_favorites_only()?SOUND_FAVORITE_ADD:SOUND_FAVORITE_REMOVE);
}

static bool toggle_saved_favorite(void)
{
    const bool removing=saves_game_favorite(view.game_selected);
    if (!saves_toggle_favorite(view.game_selected,view.query)) {
        audio_play(SOUND_ERROR);
        return false;
    }
    audio_play(removing?SOUND_FAVORITE_REMOVE:SOUND_FAVORITE_ADD);
    return true;
}

static bool keyboard_edit(UiView *v,size_t key)
{
    const bool changed=ui_edit_query(v,key);
    if(changed&&(key==UI_KEY_ERASE||key==UI_KEY_CLEAR||key==UI_KEY_SPACE||key<UI_KEY_LAYER)){
        v->key_pulse_at=OSGetSystemTime();v->key_pulse_key=key;
    }
    return changed;
}
static SoundCue keyboard_cue(size_t key)
{
    switch(key) {
        case UI_KEY_SHIFT: return view.shift_mode?SOUND_SHIFT_ON:SOUND_SHIFT_OFF;
        case UI_KEY_CLEAR:
        case UI_KEY_ERASE: return SOUND_ERASE;
        case UI_KEY_SPACE: return SOUND_SPACE;
        default: return SOUND_KEY;
    }
}
static OSTime animation_start;

static void transfer_toast(unsigned direction,const char *label)
{
    if(!update_notification_popups())return;
    view.toast_started=(uint64_t)OSGetSystemTime();
    view.toast_direction=direction;
    snprintf(view.toast_title,sizeof(view.toast_title),"%s",label);
    view.toast_message[0]=0;
}
static unsigned transfer_issue_serial;
static TransferIssue *issue_insert(void){
    /* Preserve durable update records when the ephemeral list fills. */
    unsigned keep=view.issue_count;
    if(keep<ISSUE_LIMIT)++view.issue_count;
    else{keep=ISSUE_LIMIT-1;while(keep&&view.issues[keep].notice_kind==NC_UPDATE)--keep;}
    memmove(view.issues+1,view.issues,keep*sizeof(view.issues[0]));TransferIssue *e=&view.issues[0];
    *e=(TransferIssue){0};e->serial=++transfer_issue_serial;return e;
}
static bool add_transfer_issue(unsigned direction, unsigned key, const char *title, const char *message, AudioNotice tone)
{
    static unsigned seen[ISSUE_LIMIT * 2], next_seen;
    if (key) {
        for (unsigned i = 0; i < ISSUE_LIMIT * 2; ++i)
            if (seen[i] == key) return false;
        seen[next_seen++ % (ISSUE_LIMIT * 2)] = key;
    }
    TransferIssue *issue=issue_insert();
    issue->direction = direction;
    issue->key = key;
    snprintf(issue->title,sizeof(issue->title),"%s",title);
    snprintf(issue->message,sizeof(issue->message),"%s",message);
    transfer_toast(direction,title);
    audio_notice(tone); /* Only after deduplication and real inbox insertion. */
    if(message && strcmp(message,title))snprintf(view.toast_message,sizeof(view.toast_message),"%s",message);
    return true;
}
static void remove_transfer_issue_raw(unsigned index)
{
    if (index >= view.issue_count) return;
    memmove(view.issues+index,view.issues+index+1,(--view.issue_count-index)*sizeof(view.issues[0]));
    if (view.alert_selected >= view.issue_count)
        view.alert_selected = view.issue_count ? view.issue_count-1 : 0;
}

static bool remove_transfer_issue(unsigned index){
    if(index>=view.issue_count)return false;
    const TransferIssue *e=&view.issues[index];
    if(e->notice_kind==NC_UPDATE&&update_ready_available()&&!strcmp(e->update_version,update_view()->version))return false;
    if(e->notice_kind==NC_UPDATE&&!update_notice_flag(e->update_version,CC_UPDATE_NOTICE_DISMISSED,true))return false;
    remove_transfer_issue_raw(index);return true;
}
static bool update_notice_sync(void){
    const CcUpdatePolicy *p=update_policy();bool changed=false;
    const bool ready=update_ready_available();const char *version=update_view()->version;bool ready_found=false;
    for(unsigned j=view.issue_count;j--;){TransferIssue *e=&view.issues[j];if(e->notice_kind!=NC_UPDATE)continue;
        int i=cc_policy_notice_index(p,e->update_version);
        const bool exact_ready=ready&&!strcmp(version,e->update_version);
        if(exact_ready){
            ready_found=true;const char *title=cc_source(CC_TX_UP_BG_READY);
            if(strcmp(e->title,title)){snprintf(e->title,sizeof(e->title),"%s",title);e->read=false;changed=true;}
            const char *message=update_view()->ready_persisted?version:cc_source(CC_TX_UP_BG_RECEIPT_FAILED);
            if(strncmp(e->message,message,sizeof(e->message)-1)){snprintf(e->message,sizeof(e->message),"%s",message);changed=true;}
        }else if(i<0||!update_notice_visible(p->notices+i)){remove_transfer_issue_raw(j);changed=true;}
        else{bool read=(p->notices[i].flags&CC_UPDATE_NOTICE_READ)!=0;if(e->read!=read){e->read=read;changed=true;}}
    }
    for(unsigned i=0;i<p->notice_count;i++){
        const CcUpdateNotice *n=p->notices+i;if(!update_notice_visible(n)||(ready&&!strcmp(version,n->version)))continue;bool found=false;
        for(unsigned j=0;j<view.issue_count;j++)if(view.issues[j].notice_kind==NC_UPDATE&&!strcmp(view.issues[j].update_version,n->version)){found=true;break;}
        if(found)continue;TransferIssue *e=issue_insert();e->direction=ISSUE_GENERAL;e->notice_kind=NC_UPDATE;e->read=(n->flags&CC_UPDATE_NOTICE_READ)!=0;
        snprintf(e->update_version,sizeof(e->update_version),"%s",n->version);
        snprintf(e->title,sizeof(e->title),"%s",cc_source(CC_TX_UP_NEW_TITLE));snprintf(e->message,sizeof(e->message),"%s",n->version);changed=true;
    }
    if(ready&&!ready_found){
        TransferIssue *e=issue_insert();e->direction=ISSUE_GENERAL;e->notice_kind=NC_UPDATE;
        snprintf(e->update_version,sizeof(e->update_version),"%s",version);
        snprintf(e->title,sizeof(e->title),"%s",cc_source(CC_TX_UP_BG_READY));
        snprintf(e->message,sizeof(e->message),"%s",update_view()->ready_persisted?version:cc_source(CC_TX_UP_BG_RECEIPT_FAILED));changed=true;
    }
    return changed;
}
static LanServer visible_target;
static QueueView queue_view;
static bool restore_home_menu, home_menu_locked;

void home_menu_protect(void)
{
    if (!restore_home_menu || home_menu_locked) return;
    OSEnableHomeButtonMenu(FALSE);
    home_menu_locked = true;
}

static void home_menu_update(bool busy)
{
    if (busy) home_menu_protect();
    else if (home_menu_locked) {
        OSEnableHomeButtonMenu(TRUE);
        home_menu_locked = false;
    }
}

static bool network_pump(void)
{
    if (!process_running()) return false;
    if (!ProcUIInForeground()) {
        ui_suspend();
        return false;
    }
    return true;
}

static bool same_device(const LanServer *a, const LanServer *b)
{
    return a->port == b->port && strcmp(a->host, b->host) == 0;
}

static bool nc_same_receipt(const LanNoticeObject *a,const LanNoticeObject *b){
    return a->peer&&a->peer==b->peer&&a->sha[0]&&a->sender[0]&&!strcmp(a->sha,b->sha)
        &&!strcmp(a->name,b->name)&&!strcmp(a->sender,b->sender);
}
static bool nc_heal_peer(const LanServer *p){
    bool changed=false;
    for(unsigned j=view.issue_count;j--;){
        const TransferIssue *e=view.issues+j;const LanServer *other=&e->notice_peer;
        if(e->notice_kind==NC_LINK&&p&&p->port&&same_device(other,p)&&
           !strcmp(other->name,p->name)&&!strcmp(other->type,p->type)){
            remove_transfer_issue(j);changed=true;
        }
    }return changed;
}
static bool nc_reconcile_queue(const QueueView *q){
    bool healed=false;
    for(unsigned j=view.issue_count;j--;){
        const TransferIssue *e=&view.issues[j];
        if(e->notice_kind!=NC_OUT&&e->notice_kind!=NC_REMOTE_FILE_FAIL&&e->notice_kind!=NC_SEND_FAIL)continue;
        const uint64_t key=((uint64_t)e->retry_batch<<32)|(unsigned)e->retry_target;
        bool offered=false,retire=nc_marked(key,q->confirmed,(unsigned)q->confirmed_n);
        if(retire && e->notice_kind!=NC_OUT)healed=true;
        for(size_t k=0;k<q->count&&!retire;++k){
            const SendRow *r=&q->rows[k];
            if(r->batch!=e->retry_batch||r->target!=e->retry_target)continue;
            offered=r->state==OFFERED&&!r->receiver_failed&&r->attempts==e->queue_attempt;
            retire=r->state==SEND_CANCELLED||r->state==SEND_REJECTED||r->interrupted||
                   (r->state==SEND_FAILED&&r->attempts!=e->queue_attempt);
            break;
        }
        if(retire||(e->notice_kind==NC_OUT&&!offered))remove_transfer_issue(j);
    }return healed;
}

static bool receiver(const LanServer *device)
{
    return device && device->port &&
        (!strncmp(device->type, "android", 7) || !strncmp(device->type, "windows", 7) ||
         !strncmp(device->type, "linux", 5) || !strncmp(device->type, "mac", 3) ||
         !strcmp(device->type, "wiiu_app"));
}

static bool includes_device(const LanServer *devices, size_t count, const LanServer *device)
{
    for (size_t i = 0; i < count; ++i)
        if (same_device(&devices[i], device)) return true;
    return false;
}

static void collect_receivers(const LanServer *nearby, size_t count)
{
    UiTransfer *t = &view.transfer;
    LanServer checked[QUEUE_MAX_TARGETS];
    size_t checked_count = 0;
    for (size_t i = 0; i < t->count; ++i)
        if (t->checked & (1u << i)) checked[checked_count++] = t->devices[i];
    t->count = t->checked = 0;
    for (size_t i = 0; i < view.link_count; ++i)
        if (receiver(&view.links[i])) t->devices[t->count++] = view.links[i];
    for (size_t i = 0; i < count; ++i)
        if (receiver(&nearby[i])) {
            bool listed = false;
            for (size_t j = 0; j < t->count; ++j)
                if (same_device(&t->devices[j], &nearby[i])) listed = true;
            if (!listed && t->count < QUEUE_MAX_TARGETS) t->devices[t->count++] = nearby[i];
        }
    for (size_t i = 0; i < t->count; ++i)
        if (includes_device(view.links, view.link_count, &t->devices[i]) &&
            includes_device(checked, checked_count, &t->devices[i])) t->checked |= 1u << i;
    if (t->selected >= t->count) t->selected = t->count ? t->count - 1 : 0;
}

static bool dock_had_live_content;
static void device_notice_record(unsigned kind,const char *title,CcTextId status,const LanServer *peer,
                                 AudioNotice cue,bool quiet,bool error){
    TransferIssue *e=issue_insert();
    e->direction=ISSUE_GENERAL;e->notice_kind=kind;e->notice_error=error;
    if(peer)e->notice_peer=*peer;
    snprintf(e->title,sizeof(e->title),"%s",title);
    snprintf(e->message,sizeof(e->message),"%s",cc_source(status));
    if(!quiet){
        if(!view.toast_started&&update_notification_popups()){
            transfer_toast(ISSUE_GENERAL,title);
            snprintf(view.toast_message,sizeof(view.toast_message),"%s",e->message);
        }
        audio_notice(cue);
    }
}
static void controller_notice_emit(unsigned slot,unsigned kind,unsigned event){
    const CcTextId names[]={CC_TX_WII_U_GAMEPAD_1282,CC_TX_WII_REMOTE_1283,
        CC_TX_WII_U_PRO_CONTROLLER_1284,CC_TX_CLASSIC_CONTROLLER_0591};
    if(kind>=CC_PAD_UNKNOWN||slot>4)return;
    char title[95];
    if(slot<4)snprintf(title,sizeof(title),"%s · P%u",cc_text(names[kind]),slot+1);
    else snprintf(title,sizeof(title),"%s",cc_source(names[kind]));
    const bool lost=event==CC_PAD_NOTICE_LOST;
    device_notice_record(NC_CONTROLLER,title,lost?CC_TX_NOTICE_PAD_LOST:CC_TX_NOTICE_PAD_LOW,NULL,
        lost?AUDIO_NOTICE_DISCONNECTED:AUDIO_NOTICE_ERROR,controller_notice_quiet,lost);
    controller_notice_dirty=true;
}
static void notify_dock(const char *message)
{
    if (!message || !*message) return;
    if (view.issue_count && !strcmp(view.issues[0].message,message)) return;
    add_transfer_issue(ISSUE_GENERAL,0,cc_source(CC_TX_NOTIFICATION_0712),message,AUDIO_NOTICE_INFO);
    view.alert_selected = 0;
    audio_play(SOUND_PROFILE);
}

static void transfer_feedback(SoundCue cue)
{
    static const uint8_t start[15] = {0xff,0xf0};
    static const uint8_t success[15] = {0xff,0,0xff,0xf0};
    static const uint8_t failure[15] = {0xff,0xff,0,0xff,0xff,0xc0};
    audio_play(cue);
    if (!ProcUIInForeground()) return;
    const uint8_t *pattern=cue==SOUND_START ? start : cue==SOUND_SUCCESS ? success : failure;
    unsigned bits=cue==SOUND_START ? 12 : cue==SOUND_SUCCESS ? 28 : cue==SOUND_ERROR ? 42 : 0;
    if(bits)controller_rumble_pulse(pattern,bits,(unsigned)audio_level(2));
}

static bool account_scope_valid(const UiTransfer *t)
{
    if(!t->account || !t->account_scope_count || t->account_scope_count>12 ||
       t->account_scope_selection!=view.account_selected)return false;
    uint32_t ids[12];char names[12][64];
    size_t count=saves_accounts(ids,names);
    return count==t->account_scope_count&&
        !memcmp(ids,t->account_scope_ids,count*sizeof(*ids));
}
/* Save the identity, not just a carousel index: visiting a game can reorder
 * it, and returning from Drive may temporarily rebuild an account filter. */
typedef enum { SAVE_PARENT_NONE,SAVE_PARENT_TRANSFER,SAVE_PARENT_PROFILES,
               SAVE_PARENT_CLOUD,SAVE_PARENT_PENDING } SaveParentKind;
typedef struct {
    SaveParentKind kind;
    uint64_t title;
    bool usb,account_games;
    uint32_t account_id;
    size_t original_index;
    unsigned layer,choice;
    char query[sizeof(view.query)];
} SaveParent;
static SaveParent save_parent;
static void open_section(int section);

static bool save_parent_capture(SaveParent *parent,int action,SaveParentKind kind)
{
    SaveExport game;
    if(!view.saved||!view.save_panel||!saves_export_info(view.game_selected,&game))return false;
    *parent=(SaveParent){.kind=kind,.title=game.title_id,.usb=game.usb,
        .account_games=view.account_games,.original_index=view.game_selected,
        .layer=view.save_panel_layer,.choice=view.save_panel_choice};
    memcpy(parent->query,view.query,sizeof(parent->query));
    if(parent->account_games){
        uint32_t ids[12];char names[12][64];
        const size_t count=saves_accounts(ids,names);
        if(view.account_selected>=count)return false;
        parent->account_id=ids[view.account_selected];
        if(!parent->account_id)return false;
    }
    const int *actions;
    unsigned choices=ui_save_actions(parent->layer,&actions);
    for(unsigned i=0;i<choices;++i)if(actions[i]==action){parent->choice=i;break;}
    return true;
}

static bool save_parent_poll(void)
{
    if(save_parent.kind!=SAVE_PARENT_PENDING||!view.saved||saves_loading()||saves_filter_busy())return false;
    const SaveParent parent=save_parent;
    save_parent=(SaveParent){0}; /* One shot; an unrelated Back can never reopen this game. */
    const size_t count=saves_game_count();
    view.game_selected=count&&parent.original_index>=count?count-1:count?parent.original_index:0;
    for(size_t i=0;i<count;++i){
        SaveExport game;
        if(!parent.title||!saves_export_info(i,&game)||game.title_id!=parent.title||game.usb!=parent.usb)continue;
        view.game_selected=i;
        view.save_panel=true;
        view.save_panel_layer=parent.layer%SAVE_CONTEXT_LAYERS;
        const int *actions;unsigned choices=ui_save_actions(view.save_panel_layer,&actions);
        view.save_panel_choice=choices?parent.choice%choices:0;
        view.save_panel_start=OSGetSystemTime();
        break;
    }
    /* No match means the game vanished or is no longer in this filter. Stay
       on the list without exposing another game's actions or stale target. */
    return true;
}

static void save_parent_return(void)
{
    if(save_parent.kind==SAVE_PARENT_NONE)return;
    SaveParent parent=save_parent;
    if(!view.saved){
        open_section(UI_SAVED);
        const bool query_changed=strcmp(view.query,parent.query)!=0;
        memcpy(view.query,parent.query,sizeof(view.query));
        if(parent.account_games){
            uint32_t ids[12];char names[12][64];
            size_t count=saves_accounts(ids,names);
            view.account_games=false;
            for(size_t i=0;i<count;++i)if(ids[i]==parent.account_id){
                view.account_selected=i;view.account_games=true;break;
            }
            /* If the account disappeared, return to the safe unfiltered
               list without substituting another account or opening a game. */
            saves_filter_account(view.account_games?parent.account_id:0,parent.query);
            if(!view.account_games)parent.title=0;
        }else if(query_changed)saves_set_filter(parent.query);
    }
    view.save_panel=view.account_panel=view.save_detail=false;
    view.save_search=view.save_accounts=view.multi=false;
    view.marked=0;view.save_control=0;
    view.transfer=(UiTransfer){0};
    save_parent=parent;save_parent.kind=SAVE_PARENT_PENDING;
    (void)save_parent_poll();
}

/* The transfer wizard remains a stack of its own steps. Exiting its root
 * returns to the game panel when it originated there, while a transfer from
 * the Profiles page still returns to Profiles. */
static void save_parent_finish_transfer(void)
{
    view.transfer.page=TRANSFER_NONE;
    if(save_parent.kind==SAVE_PARENT_TRANSFER)save_parent_return();
}

static void save_parent_cloud_section(int section)
{
    const SaveParent origin=save_parent;
    open_section(section);
    if(origin.kind!=SAVE_PARENT_NONE&&origin.kind!=SAVE_PARENT_PENDING){
        save_parent=origin;save_parent.kind=SAVE_PARENT_CLOUD;
    }
}

#include "lan_slot_review.inc"

static void enqueue_save(bool sd, bool local)
{
    UiTransfer *t = &view.transfer;
    const char *error = NULL;
    bool queued;
    if(t->scope_required && !t->scope_confirmed) {
        snprintf(t->message,sizeof(t->message),"%s",cc_text(CC_TX_SCOPE_REQUIRED));
        t->page=TRANSFER_RESULT;
        return;
    }
    if(!local&&!t->multimedia&&!t->lan_slot_approved){
        if(!t->checked||t->count>QUEUE_MAX_TARGETS){t->page=TRANSFER_TARGETS;return;}
        if(begin_lan_slot_review(t))audio_play(SOUND_OPEN);else {t->page=TRANSFER_RESULT;snprintf(t->message,sizeof t->message,"%s",cc_text(CC_TX_LAN_SLOT_RETRY));audio_play(SOUND_ERROR);}return;
    }
    if (t->multimedia) {
        if (t->media_many) {
            size_t enqueued = 0, total = media_mark_count();
            for (size_t i = 0; i < media_count(); ++i) if (media_marked(i)) {
                const MediaItem *item = media_item(i);
                if (!send_queue_add_media(item->path, item->name, t->devices, t->count, t->checked, &error)) break;
                media_toggle(i);
                ++enqueued;
            }
            queued = enqueued == total && enqueued;
            if(queued)view.media_multi=false;
            if (enqueued && !queued) {
                snprintf(t->message, sizeof(t->message), cc_text(CC_TX_U_OF_U_ADDED_TO_THE_QUEUE_THE_REST_REM_0025),
                         (unsigned)enqueued, (unsigned)total);
                error = t->message;
            }
        } else queued = send_queue_add_media(t->media_path, t->media_name, t->devices, t->count, t->checked, &error);
        if (!error) error = cc_text(CC_TX_CHOOSE_A_FILE_AND_DEVICE_0398);
    } else if (t->account) {
        uint32_t ids[12];
        char names[12][64];
        size_t total = saves_accounts(ids, names);
        const char *nets[] = {"pretendo", "protarium", "both"};
        const char *net = nets[view.account_network % 3];
        if(!account_online_valid(t->account_online)){
            queued=false;error=cc_text(CC_TX_ACCOUNT_ONLINE_REQUIRED);
        } else if(!account_scope_valid(t)){
            queued=false;error=cc_text(CC_TX_SCOPE_REQUIRED);
        } else if (!total) {
            queued = false;
            error = cc_text(CC_TX_NO_ACCOUNTS_AVAILABLE_0631);
        } else if (view.account_selected >= total) {
            queued = send_queue_add_account(sd ? WHBGetSdCardMountPath() : NULL, "Cuentas Wii U",
                                            ids, names, total, net,t->account_online,
                                            t->devices, t->count, t->checked, local, &error);
        } else {
            char title[96];
            snprintf(title, sizeof(title), "Cuenta %.48s (%08X)", names[view.account_selected], (unsigned)ids[view.account_selected]);
            queued = send_queue_add_account(sd ? WHBGetSdCardMountPath() : NULL, title,
                                            &ids[view.account_selected], &names[view.account_selected], 1, net,t->account_online,
                                            t->devices, t->count, t->checked, local, &error);
        }
    } else if (t->received) {
        BackupInfo selection;
        bool partial = drive_get_selection(&selection);
        const char *path = drive_opened_path();
        queued = send_queue_add_file(path,drive_view()->backup.title,partial ? &selection : NULL,
                                     t->devices,t->count,t->checked,&error);
    } else queued = send_queue_add(sd ? WHBGetSdCardMountPath() : NULL, view.game_selected,
                       view.profile_selected, t->all, t->devices, t->count, t->checked,
                       t->selection && !view.save_detail ? view.marked_games : NULL,
                       t->selection && view.save_detail ? view.marked_profiles : NULL,
                       t->profile_backup, local, &error);
    if (queued) {
        save_parent_finish_transfer();
        view.multi = false;
        view.marked = 0;
        audio_play(SOUND_START);
    } else {
        if (error != t->message) snprintf(t->message, sizeof(t->message), "%s", error ? error : cc_text(CC_TX_COULD_NOT_START_0687));
        t->page = TRANSFER_RESULT;
        transfer_feedback(SOUND_ERROR);
    }
}

static bool viewing_received_file,viewing_browser_file;
static MediaItem resume_clip;

static bool history_pending_entry;
static void open_section(int section)
{
    const bool pending_history=history_pending_entry;history_pending_entry=false;view.diagnostics.speed_return=false;
    drive_leave_game_history();view.game_backup_review_painted=false;view.game_backup_account_count=0;view.game_backup_recovery_first=0;
    /* Any independent navigation abandons a contextual return. Only explicit
       child-section and parent-return helpers carry the identity across it. */
    save_parent=(SaveParent){0};
    if(cc_debug_verbose())cc_runtime_event(CC_LOG_NAVIGATION,section<0?-section:section);
    view.issue_actions=false;
    if(viewing_browser_file){media_close_folder();file_browser_close();viewing_browser_file=false;view.gallery=false;}
    viewing_received_file = false;
    view.received_images = section == UI_RECEIVED_MEDIA;
    view.connections_open = section == UI_LOCAL;
    if(section!=UI_LOCAL) {
        /* A stale, hidden verification panel must not lock other screens. */
        view.target=NULL;
        view.verification=0;
    }
    view.lan_ip_open = view.lan_detail_open = false;
    view.lan_action = section==UI_LOCAL?4:0;view.lan_detail_action=0;
    view.received_actions = view.received_picker = false;
    /* The Drive library does not need the local ACP/save catalog. Restore's
       download completion opens that catalog explicitly when required. */
    if ((section == UI_SAVED || section == UI_RECEIVED) && !view.saved) saves_open();
    if (view.received_images || (section == UI_GALLERY && !view.gallery)) {
        if (view.received_images) media_list_received_images(); else media_list(false);
        view.media_delete[0] = 0;
        view.media_info = view.media_detail = view.media_multi = false;
    }
    view.home = section == UI_HOME;
    view.history = section == UI_HISTORY;
    view.movement_open=view.movement_detail=view.movement_confirm=false;
    view.movement_page=view.movement_cursor=0;
    view.movement_filter=0;view.movement_errors=false;view.movement_filter_focus=-1;
    if(view.history){memset(view.activity_ips,0,sizeof(view.activity_ips));view.activity_ip_slot=0;view.activity_tab=pending_history?HISTORY_PENDING:HISTORY_RECEIVED;view.activity_cursor=0;view.activity_state_filter=0;view.activity_device_filter[0]=0;view.activity_filter_focus=-1;if(!pending_history)drive_show_page(DRIVE_RECEIVED);}
    if(section!=UI_SENT && section!=UI_RECEIVED) view.activity_return=false;
    bool file_section = section == UI_RECEIVED || section == UI_RECEIVED_MEDIA || section == UI_GALLERY ||
                        section == UI_SENT || section == UI_RECEIVED_INCIDENTS;
    view.files_origin = file_section && (view.files_open || view.files_origin);
    if (view.files_open && section != UI_FILES) file_browser_close();
    system_inventory_close();
    view.system_entry=0;view.update_from_system_storage=false;
    view.files_open = section == UI_FILES;
    view.file_delete = view.file_preview = view.file_storage = view.file_storage_focus = false;
    view.storage_action=2;
    if (view.files_open) {
        view.file_storage=true;
        view.storage_reveal=OSGetSystemTime();
        view.files_selected = 0;
        view.file_notice[0] = 0;
        file_browser_open(WHBGetSdCardMountPath());
        cache_storage_measure();
    }
    view.sent_open = section == UI_SENT;
    view.issues_open = section == UI_RECEIVED_INCIDENTS || section == UI_ISSUES_IN || section == UI_ISSUES_OUT;
    if (view.issues_open) {
        view.issue_filter = section == UI_ISSUES_IN ? ISSUE_RECEIVED : section == UI_ISSUES_OUT ? ISSUE_SENT : ISSUE_ALL;
        view.issue_selected = 0;
    }
    if (view.sent_open) {
        view.queue_cursor = view.queue_selected = 0;
        view.queue_detail = false;
    }
    if (view.account_games) {
        view.account_games = view.multi = false;
        view.marked = 0;
        saves_filter_account(0, view.query);
    }
    view.saved = section == UI_SAVED;
    view.save_panel = view.account_panel = false;
    view.save_accounts = false;
    view.save_control = 0;
    view.gallery = section == UI_GALLERY || section == UI_RECEIVED_MEDIA;
    view.gallery_filter_nav=false;view.gallery_action_focus=GF_NONE;
    view.cloud_progress=0;
    view.cloud_inspect=false;
    view.cloud_account_open=view.cloud_account_confirm=false;
    view.cloud_workspace=section==UI_CLOUD;
    view.cloud_column=CLOUD_FOCUS_FILES;
    view.cloud_location=DRIVE_LIB_SAVES;
    view.cloud = section == UI_CLOUD || section == UI_RECEIVED || section == UI_ISSUES_DRIVE || section==UI_SAVE_VERSION_HISTORY;
    if (!view.cloud) {
        if (view.upload_prompt_step || drive_view()->slot_chooser) drive_cancel_upload_prompt();
        view.upload_prompt_step = 0;
        view.drive_rename_open = false;
    }
    if (section == UI_CLOUD) {
        view.cloud_source = true;
        drive_library(DRIVE_LIB_SAVES);
    }
    if (section == UI_RECEIVED) drive_show_page(DRIVE_RECEIVED);
    if (section == UI_ISSUES_DRIVE) drive_show_page(DRIVE_INCIDENTS);
    if (section == UI_LOCAL || section == UI_HOME) view.cloud_source = false;
}

/* Contextual actions select the actual game's profiles asynchronously before
 * showing the scope picker. No account can be implicitly selected as "all". */
static bool begin_save_scope(unsigned action,bool fixed)
{
    SaveExport game;
    if(!saves_export_info(view.game_selected,&game) || !saves_select_game(view.game_selected))return false;
    view.profile_selected=0;
    view.transfer=(UiTransfer){.page=TRANSFER_SCOPE,.fixed_action=fixed,.action=action,
       .scope_required=true,.scope_favorite_pending=true,.scope_title=game.title_id,.scope_usb=game.usb};
    return true;
}

static bool choose_save_scope(UiTransfer *t)
{
    uint32_t id;const char *name;SaveExport game;
    if(!t->scope_choice || saves_loading() || !saves_profile_count() ||
       !saves_export_info(view.game_selected,&game) ||
       (t->scope_required && (t->scope_title!=game.title_id || t->scope_usb!=game.usb)))return false;
    t->scope_title=game.title_id;t->scope_usb=game.usb;t->scope_required=true;
    t->scope_profile_count=saves_profile_count();
    t->all=t->scope_choice==2;
    if(!t->all){
        if(!saves_export_profile(view.profile_selected,&id,&name))return false;
        t->scope_profile_id=id;
    }
    return true;
}

static bool save_scope_valid(const UiTransfer *t)
{
    if(!t->scope_required)return true;
    SaveExport game;uint32_t id;const char *name;
    return t->scope_choice && !saves_loading() && t->scope_profile_count &&
        saves_profile_count()==t->scope_profile_count &&
        saves_export_info(view.game_selected,&game) && game.title_id==t->scope_title &&
        game.usb==t->scope_usb &&
        (t->all || (saves_export_profile(view.profile_selected,&id,&name) && id==t->scope_profile_id));
}

/* Use the existing slot creation/verified upload path, with its automatically
 * unique default name, rather than displaying an empty local Drive browser.
 * All running work remains in Drive when the progress view is dismissed. */
static void start_scoped_cloud_upload(UiTransfer *t)
{
    const DriveView *drive=drive_view();
    if(!t->scope_confirmed || !save_scope_valid(t)){
        snprintf(t->message,sizeof(t->message),"%s",cc_text(CC_TX_SCOPE_REQUIRED));
        t->page=TRANSFER_RESULT;return;
    }
    if(!drive->linked) {
        /* Linking is a distinct action. Never imply a transfer started. */
        snprintf(t->message,sizeof(t->message),"%s",cc_text(CC_TX_SCOPE_LINK_FIRST));
        t->page=TRANSFER_RESULT;return;
    }
    if(drive_upload_save(view.game_selected,view.profile_selected,t->all,
           t->selection&&!view.save_detail?view.marked_games:NULL,
           t->selection&&view.save_detail?view.marked_profiles:NULL,t->profile_backup)){
        save_parent_cloud_section(UI_CLOUD);
        t->page=TRANSFER_NONE;
        audio_play(SOUND_OPEN);
    }else{
        snprintf(t->message,sizeof(t->message),"%s",drive->busy?cc_text(CC_TX_WAIT_FOR_DRIVE_OPERATION_TO_FINISH_0436):
           cc_text(CC_TX_COULD_NOT_PREPARE_UPLOAD_CHECK_SD_AND_0697));
        t->page=TRANSFER_RESULT;audio_play(SOUND_ERROR);
    }
}

static const TransferIssue *issue_at(size_t row)
{
    const bool dock=view.alerts_modal || (view.queue_open && view.dock_tab==DOCK_ALERTS);
    if(!dock && (!view.issues_open || view.queue_open || view.settings_open))return NULL;
    for(unsigned i=0;i<view.issue_count;++i) {
        if(!dock && view.issue_filter && view.issues[i].direction!=view.issue_filter)continue;
        if(!row--)return &view.issues[i];
    }
    return NULL;
}
static bool issue_open_actions(size_t row,unsigned serial)
{
    const TransferIssue *issue=issue_at(row);
    if(!issue || (serial && serial!=issue->serial))return false;
    view.issue_action=*issue;view.issue_actions=true;
    if(view.alerts_modal)view.alerts_cursor=(unsigned)row+(view.offer_pending?1u:0u);
    else if(view.queue_open)view.alert_selected=(unsigned)row;else view.issue_selected=(unsigned)row;
    audio_play(SOUND_OPEN);return true;
}
static bool issue_execute(void)
{
    const TransferIssue issue=view.issue_action;
    if(issue.media.path[0]) {
        struct stat st;
        if(view.resting) {
            notify_dock(cc_source(CC_TX_EXIT_REST_MODE_TO_OPEN_THE_FILE_0914));
            return false;
        }
        if(stat(issue.media.path,&st) || !S_ISREG(st.st_mode) ||
           st.st_size<0 || (uint64_t)st.st_size!=issue.media.bytes || (int64_t)st.st_mtime!=issue.media.date){
            notify_dock(cc_source(CC_TX_RECEIVED_FILE_NO_LONGER_AVAILABLE_0386));
            return false;
        }
        if(!strcmp(media_mime(issue.media.name),"application/zip")) {
            view.queue_open=false;open_section(UI_RECEIVED);
            return drive_open_received_identity(&issue.media);
        }
        view.queue_open=false;open_section(UI_RECEIVED_MEDIA);
        if(!media_open_received(&issue.media))return false;
        viewing_received_file=true;view.gallery=view.received_images=view.media_detail=true;
        view.media_info=view.media_multi=false;return true;
    }
    if(issue.retry_batch) {
        for(size_t i=0;i<queue_view.count;++i){
            const SendRow *r=&queue_view.rows[i];
            if(r->batch==issue.retry_batch && r->target==issue.retry_target && r->state==SEND_FAILED)
                return send_queue_retry(issue.retry_batch,issue.retry_target);
        }
        notify_dock(cc_source(CC_TX_THIS_TRANSFER_NO_LONGER_NEEDS_RETRYING_0432));
    }
    return false;
}
static void submit_drive_keyboard(void)
{
    if (view.upload_prompt_step == 1) {
        snprintf(view.slot_name, sizeof(view.slot_name), "%.40s", view.rename);
        view.rename[0] = 0;
        view.upload_prompt_step = 2;
        return;
    }
    if (view.upload_prompt_step == 2){
        drive_confirm_upload(view.slot_name,view.rename);
        if(drive_view()->transfer){view.cloud_workspace=true;view.cloud_source=true;view.cloud_progress=1;audio_play(SOUND_START);}
    }else drive_rename(view.rename);
    view.upload_prompt_step = 0;
    view.drive_rename_open = false;
}

static void return_to_activity(void)
{
    const unsigned tab=view.activity_tab;
    const size_t cursor=view.activity_cursor;const unsigned state=view.activity_state_filter;
    char device[100];snprintf(device,sizeof(device),"%s",view.activity_device_filter);
    open_section(UI_HISTORY);
    view.activity_tab=tab;view.activity_cursor=cursor;view.activity_state_filter=state;
    snprintf(view.activity_device_filter,sizeof(view.activity_device_filter),"%s",device);
    if(tab==HISTORY_RECEIVED)drive_show_page(DRIVE_RECEIVED);
}

static void return_to_service(void)
{
    open_section(view.cloud_source ? UI_CLOUD : UI_HOME);
}

static bool cloud_selection_is_folder(const DriveView *d)
{
    return d->selected<d->count &&
        (d->kinds[d->selected]==DRIVE_FOLDER || d->kinds[d->selected]==DRIVE_SAVE_FOLDER);
}

static void cloud_row_move(const DriveView *d,int step)
{
    if(step<0 && d->selected)drive_select(-1);
    else if(step>0 && d->selected+1<d->count)drive_select(1);
}

static bool cloud_timezone_input(int hit,uint32_t buttons)
{
    int choice=hit==UI_CLOUD_TZ_CYCLE?0:hit==UI_CLOUD_TZ_DEC?1:hit==UI_CLOUD_TZ_INC?2:-1;
    if(choice<0){
        if(buttons&VPAD_BUTTON_X)choice=0;
        else if(buttons&VPAD_BUTTON_LEFT)choice=1;
        else if(buttons&VPAD_BUTTON_RIGHT)choice=2;
    }
    if(choice<0)return false;
    view.cloud_timezone_unsaved=!drive_timezone_set(cloud_zone_edit(drive_timezone(),(unsigned)choice));
    audio_play(view.cloud_timezone_unsaved?SOUND_ERROR:SOUND_KEY);return true;
}

/* Handle the modern Drive browser before the shared legacy Drive/Recibidos
 * shortcuts. The D-pad only moves focus; a location loads on A or a tap. */
static bool cloud_browser_input(int *input,uint32_t *keys,bool *network,bool *ac)
{
    const DriveView *d=drive_view();
    if(!view.cloud || (!view.cloud_workspace&&!d->slot_chooser) || view.cloud_progress || view.workspace_nav || view.queue_open || view.offer_open ||
       view.settings_open || view.delete_dialog || view.target || view.transfer.page!=TRANSFER_NONE ||
       view.drive_rename_open || view.upload_prompt_step)return false;
    if(d->slot_chooser){
        int hit=*input;uint32_t keys_now=*keys;if(hit==UI_NONE&&!keys_now)return false;
        *input=UI_NONE;*keys=0;
        if(hit==UI_SLOT_PICK_CANCEL||hit==UI_BACK||(keys_now&VPAD_BUTTON_B)){
            drive_slot_back();audio_play(SOUND_BACK);
            if(!d->slot_chooser){if(save_parent.kind==SAVE_PARENT_CLOUD)save_parent_return();else drive_refresh();}
            return true;
        }
        if(d->slot_loading)return true;
        if(!d->slot_confirm){
            if(hit==UI_SLOT_PICK_NEW){drive_slot_choose(0);drive_slot_accept();}
            else if(hit<=UI_SLOT_PICK_ROW0&&hit>UI_SLOT_PICK_ROW0-CC_SLOT_LIMIT){drive_slot_choose((size_t)(UI_SLOT_PICK_ROW0-hit)+1);drive_slot_accept();}
            else if(hit==UI_SLOT_PICK_PREV||(keys_now&VPAD_BUTTON_LEFT)){size_t first=d->slot_choice?((d->slot_choice-1)/3)*3:0;drive_slot_choose(first>=3?first-2:0);}
            else if(hit==UI_SLOT_PICK_NEXT||(keys_now&VPAD_BUTTON_RIGHT)){size_t first=d->slot_choice?((d->slot_choice-1)/3)*3:0;if(first+3<d->slot_choice_count)drive_slot_choose(first+4);}
            else if(keys_now&VPAD_BUTTON_UP)drive_slot_move(-1);
            else if(keys_now&VPAD_BUTTON_DOWN)drive_slot_move(1);
            else if(hit==UI_SLOT_PICK_ACCEPT||(keys_now&VPAD_BUTTON_A))drive_slot_accept();
        }else if(hit==UI_SLOT_PICK_ACCEPT||(keys_now&VPAD_BUTTON_A))drive_slot_accept();
        return true;
    }
    const bool listing=drive_cloud_loading();
    const bool entering=ui_cloud_entrance_active(&view);
    const bool old_workspace=d->linked&&listing&&(d->page!=DRIVE_CLOUD||d->detail)&&
        !d->pending&&!d->slot_source;
    if(!entering&&!old_workspace&&d->page==DRIVE_CLOUD&&!d->linked&&!d->busy&&!d->pending&&!d->auth_error&&
       !d->detail&&!d->slot_source&&!(*keys&VPAD_BUTTON_B)&&*input!=UI_BACK&&cloud_timezone_input(*input,*keys)){
        *input=UI_NONE;*keys=0;return true;
    }
    if(!old_workspace&&!entering&&(d->slot_source || d->detail || d->pending || (d->page==DRIVE_CLOUD && !d->linked)))return false;
    const int hit=*input;
    const uint32_t buttons=*keys;
    if(hit==UI_NONE && !buttons)return false;
    *input=UI_NONE;
    *keys=0;
    const bool back=hit==UI_BACK || (buttons&VPAD_BUTTON_B);
    if(entering||old_workspace) {
        if(back)open_section(UI_HOME);
        return true; /* Never select stale rows beneath a complete skeleton/transition. */
    }
    if(d->page!=DRIVE_CLOUD) {
        if(back)open_section(UI_HOME);
        return back;
    }
    const bool have=!listing&&d->selected<d->count;
    const bool ready=!listing&&!d->busy && !d->transfer && !d->list_error && !d->auth_error;
    if(view.cloud_account_open){
        if(back){if(view.cloud_account_confirm)view.cloud_account_confirm=false;else view.cloud_account_open=false;audio_play(SOUND_BACK);}
        else if(!view.cloud_account_confirm&&cloud_timezone_input(hit,buttons)){}
        else if(!d->busy&&!d->transfer&&(hit==UI_CLOUD_ACCOUNT_CHANGE||(buttons&VPAD_BUTTON_A))){
            if(!view.cloud_account_confirm)view.cloud_account_confirm=true;
            else{
                view.cloud_account_open=view.cloud_account_confirm=view.cloud_inspect=false;
                view.cloud_column=CLOUD_FOCUS_FILES;view.cloud_location=DRIVE_LIB_SAVES;
                drive_unlink();drive_library(DRIVE_LIB_SAVES);
                if(*network||(*network=start_network(ac)))drive_action();
                audio_play(SOUND_ACCEPT);
            }
        }
        return true;
    }
    if(hit==UI_CLOUD_ACCOUNT||(!view.cloud_inspect&&(buttons&VPAD_BUTTON_A)&&view.cloud_column==CLOUD_FOCUS_PROFILE)){
        view.cloud_account_open=true;view.cloud_account_confirm=false;audio_play(SOUND_OPEN);return true;
    }
    if(view.cloud_inspect) {
        if(back || (buttons&VPAD_BUTTON_ZR) || !have) {
            view.cloud_inspect=false;
            return true;
        }
        if(buttons&VPAD_BUTTON_UP)cloud_row_move(d,-1);
        if(buttons&VPAD_BUTTON_DOWN)cloud_row_move(d,1);
        if(ready && (hit==UI_CLOUD_DOWNLOAD || ((buttons&VPAD_BUTTON_X) && d->kinds[d->selected]==DRIVE_SAVE_FOLDER))) {
            if(*network || (*network=start_network(ac)))drive_action();
        } else if(ready && (hit==UI_CLOUD_INSPECT_ACTION || (buttons&VPAD_BUTTON_A))) {
            if(cloud_selection_is_folder(d)) {
                if(drive_open_cloud_folder()) {
                    view.cloud_inspect=false;view.cloud_column=CLOUD_FOCUS_FILES;
                }
            } else if(d->kinds[d->selected]!=DRIVE_FILE && (*network || (*network=start_network(ac))))drive_action();
        }
        return true;
    }
    if(back) {
        if(d->folder[0] && !d->transfer) {
            drive_back();
            view.cloud_column=CLOUD_FOCUS_FILES;
        } else open_section(UI_HOME);
        audio_play(SOUND_BACK);
        return true;
    }
    if(buttons&VPAD_BUTTON_LEFT) {
        if(view.cloud_column>CLOUD_FOCUS_LOCATIONS && --view.cloud_column==CLOUD_FOCUS_LOCATIONS)
            view.cloud_location=drive_cloud_library();
    } else if((buttons&VPAD_BUTTON_RIGHT) && view.cloud_column<CLOUD_FOCUS_PROFILE) {
        ++view.cloud_column;
    }
    if(view.cloud_column==CLOUD_FOCUS_LOCATIONS) {
        /* Follow the displayed order, not the storage IDs: Partidas, Cuentas, Multimedia. */
        if(buttons&VPAD_BUTTON_UP) {
            if(view.cloud_location==DRIVE_LIB_DEBUG)view.cloud_location=DRIVE_LIB_MEDIA;
            else if(view.cloud_location==DRIVE_LIB_MEDIA)view.cloud_location=DRIVE_LIB_ACCOUNTS;
            else if(view.cloud_location==DRIVE_LIB_ACCOUNTS)view.cloud_location=DRIVE_LIB_SAVES;
        } else if(buttons&VPAD_BUTTON_DOWN) {
            if(view.cloud_location==DRIVE_LIB_SAVES)view.cloud_location=DRIVE_LIB_ACCOUNTS;
            else if(view.cloud_location==DRIVE_LIB_ACCOUNTS)view.cloud_location=DRIVE_LIB_MEDIA;
            else if(view.cloud_location==DRIVE_LIB_MEDIA)view.cloud_location=DRIVE_LIB_DEBUG;
        }
    } else if(view.cloud_column==CLOUD_FOCUS_FILES && !listing) {
        if(buttons&VPAD_BUTTON_UP)cloud_row_move(d,-1);
        if(buttons&VPAD_BUTTON_DOWN)cloud_row_move(d,1);
    }
    int location=hit==UI_CLOUD_SAVES?DRIVE_LIB_SAVES:
                 hit==UI_CLOUD_GALLERY?DRIVE_LIB_MEDIA:
                 hit==UI_CLOUD_ACCOUNTS?DRIVE_LIB_ACCOUNTS:hit==UI_CLOUD_DEBUG?DRIVE_LIB_DEBUG:-1;
    if(location<0 && (buttons&VPAD_BUTTON_A) && view.cloud_column==CLOUD_FOCUS_LOCATIONS)
        location=(int)view.cloud_location;
    if(location>=0) {
        view.cloud_location=(unsigned)location;
        view.cloud_column=CLOUD_FOCUS_FILES;
        if(d->folder[0] || d->list_error || (unsigned)location!=drive_cloud_library())
            drive_library((unsigned)location);
        audio_play(SOUND_TAB);
        return true;
    }
    if(have && !d->busy && !d->transfer &&
       (hit==UI_CLOUD_INSPECT || (buttons&VPAD_BUTTON_ZR) ||
         ((buttons&VPAD_BUTTON_A) && view.cloud_column==CLOUD_FOCUS_DETAILS))) {
        view.cloud_inspect=true;
        return true;
    }
    if(!d->busy && !d->transfer && (hit==UI_DRIVE_REFRESH || (buttons&VPAD_BUTTON_X))) {
        if(!*network)*network=start_network(ac);
        drive_refresh();
        return true;
    }
    if(hit>=0 && (size_t)hit<d->count) {
        view.cloud_column=CLOUD_FOCUS_FILES;
        drive_choose((size_t)hit);
        /* Folders open on a touch; files require A or the labeled button. */
        if(ready && cloud_selection_is_folder(d))drive_open_cloud_folder();
        return true;
    }
    if(!ready || !have)return true;
    if(hit==UI_DRIVE_TRASH || ((buttons&VPAD_BUTTON_Y) && view.cloud_column==CLOUD_FOCUS_FILES)) {
        if(drive_trash_available())view.delete_dialog=2;
    } else if(hit==UI_DRIVE_RENAME || ((buttons&VPAD_BUTTON_PLUS) && view.cloud_column==CLOUD_FOCUS_FILES)) {
        if(!drive_cloud_media() && drive_name_available()) {
            view.drive_rename_open=true;
            view.rename[0]=0;
            view.numeric_keys=false;
            view.shift_mode=0;
            view.last_shift=0;
            view.key_selected=0;
        }
    } else if(hit==UI_DRIVE || ((buttons&VPAD_BUTTON_A) && view.cloud_column==CLOUD_FOCUS_FILES)) {
        if(cloud_selection_is_folder(d))drive_open_cloud_folder();
        else if(d->kinds[d->selected]!=DRIVE_FILE && (*network || (*network=start_network(ac))))drive_action();
    }
    return true;
}

static void toggle_mark(size_t index)
{
    uint8_t *selected = view.save_detail ? view.marked_profiles : view.marked_games;
    size_t count = view.save_detail ? saves_profile_count() : saves_game_count();
    if (index >= count) return;
    if (selected[index]) --view.marked;
    else ++view.marked;
    selected[index] ^= 1;
}

/* Long presses on a gallery row must never mark a different file after
 * received-list refresh or a pointer/touch move. */
typedef struct { char path[600];uint64_t bytes;int64_t date;size_t index; } MediaHoldToken;
static bool gallery_can_hold(void)
{
    return view.gallery && !view.resting && !view.media_detail && !view.media_info &&
        !view.media_multi && !view.gallery_filter_nav && !view.workspace_nav &&
        !view.queue_open && !view.settings_open && !view.offer_open && !view.delete_dialog &&
        view.transfer.page==TRANSFER_NONE && media_count()>0;
}
static bool gallery_hold_token(MediaHoldToken *token,size_t index)
{
    const MediaItem *item=media_item(index);*token=(MediaHoldToken){0};
    if(!item || !item->path[0])return false;
    snprintf(token->path,sizeof(token->path),"%s",item->path);
    token->bytes=item->bytes;token->date=item->date;token->index=index;return true;
}
static bool gallery_hold_valid(const MediaHoldToken *token,size_t index)
{
    const MediaItem *item=media_item(index);
    return gallery_can_hold() && token->path[0] && index==token->index && item &&
        token->bytes==item->bytes && token->date==item->date && !strcmp(token->path,item->path);
}
static bool gallery_start_multi(const MediaHoldToken *token)
{
    if(!gallery_hold_valid(token,token->index))return false;
    media_select(token->index);
    if(!media_marked(token->index))media_toggle(token->index);
    view.media_multi=true;
    view.media_delete[0]=0;
    audio_play(SOUND_MARK);
    return true;
}
static uint64_t gallery_delete_signature;
static uint64_t gallery_delete_hash(uint64_t value,const void *data,size_t length)
{
    const uint8_t *p=data;
    while(length--)value=(value^*p++)*UINT64_C(1099511628211);
    return value;
}
static uint64_t gallery_delete_selection_signature(void)
{
    if(view.media_multi && !media_mark_count())return 0;
    uint64_t value=UINT64_C(14695981039346656037);
    size_t total=0;
    for(size_t i=0;i<media_count();++i) {
        if(media_mark_count()?!media_marked(i):i!=media_selected())continue;
        MediaItem item;
        if(!media_screen_file(i,!view.media_multi && view.media_detail && view.gallery_pair_mode==GALLERY_DRC,&item))return 0;
        value=gallery_delete_hash(value,item.path,strlen(item.path)+1);
        value=gallery_delete_hash(value,&item.bytes,sizeof(item.bytes));
        value=gallery_delete_hash(value,&item.date,sizeof(item.date));
        ++total;
    }
    return total?gallery_delete_hash(value,&total,sizeof(total)):0;
}
static void start_multi(size_t index)
{
    view.multi = true;
    view.marked = 0;
    memset(view.marked_games, 0, sizeof(view.marked_games));
    memset(view.marked_profiles, 0, sizeof(view.marked_profiles));
    toggle_mark(index);
    audio_play(SOUND_ACCEPT);
}

typedef struct {
    LanServer device;
    OSTime heartbeat,last_seen,connected_since;
    unsigned retries, misses;
    bool manual_test, disconnected,loss_reported;
    OSTime client_test_start, probe_started, probe_ended;
    int probe_ms, status_ms;
    bool probe_ok, live_measured;
    OSTime probe_reveal;
    unsigned hosted_probe_revision;
    char probe_request[LAN_PROBE_ID_CAP],last_probe_request[LAN_PROBE_ID_CAP];
    OSTime probe_request_time;
} OutboundLink;

static bool lan_loss_announced;
static bool lost_device_same(const LanServer *a,const LanServer *b){
    return !strcmp(a->host,b->host)&&!strcmp(a->name,b->name)&&!strcmp(a->type,b->type);
}
static bool lost_device_alive(const OutboundLink *link,OSTime now){
    if(!link->device.port||link->disconnected)return false;
    if(!link->device.client_only)return !link->retries&&link->last_seen;
    const uint64_t seen=lan_client_seen(&link->device);
    return seen&&now>=seen&&now-seen<=OSSecondsToTicks(60);
}
static bool lost_device_report(OutboundLink *pool,const OutboundLink *lost,OSTime now,bool explicit_close,bool quiet){
    if(!lost->device.port||lost->disconnected||(!lost->last_seen&&!lost->connected_since))return false;
    for(unsigned i=0;i<CONNECTION_LIMIT;++i)if(pool[i].device.port&&lost_device_same(&pool[i].device,&lost->device)){
        if(pool[i].loss_reported)return false;
        if(!explicit_close && &pool[i]!=lost&&lost_device_alive(&pool[i],now))return false;
    }
    for(unsigned i=0;i<CONNECTION_LIMIT;++i)if(pool[i].device.port&&lost_device_same(&pool[i].device,&lost->device))pool[i].loss_reported=true;
    device_notice_record(NC_DEVICE,lost->device.name,CC_TX_NOTICE_DEVICE_LOST,&lost->device,
        AUDIO_NOTICE_DISCONNECTED,quiet,!explicit_close);
    lan_loss_announced=true;
    return true;
}
static OSTime probe_result_time(const OutboundLink *link)
{
    const OSTime earliest=link->probe_started+OSMillisecondsToTicks(PROBE_LEG_MS+PROBE_HOLD_MS);
    const OSTime turn=earliest>link->probe_ended?earliest:link->probe_ended;
    return link->probe_ok?turn+OSMillisecondsToTicks(PROBE_LEG_MS):turn;
}

static size_t slot_for(OutboundLink *links, const LanServer *device)
{
    size_t free_slot = CONNECTION_LIMIT;
    size_t start = device->client_only ? LAN_MAX_SERVERS : 0;
    for (size_t i = start; i < start + LAN_MAX_SERVERS; ++i) {
        if (links[i].device.port && same_device(&links[i].device, device)) return i;
        if (!links[i].device.port && free_slot == CONNECTION_LIMIT) free_slot = i;
    }
    return free_slot;
}

typedef enum { CHECK_LINK, RECOVER_LINK, CONNECT_LINK, TEST_LINK, DISCONNECT_LINK } LinkOperation;
static struct {
    pthread_t thread;
    atomic_bool done, cancel;
    atomic_uint phase;
    bool active, success;
    size_t slot;
    LinkOperation operation;
    LanServer device;
    const char *failure;
    int probe_ms;
    char assist_id[LAN_PROBE_ID_CAP],observed_id[LAN_PROBE_ID_CAP];
} link_job;

static bool link_running(void) { return !atomic_load(&link_job.cancel); }

static void link_progress(LanVerifyPhase phase)
{
    atomic_store(&link_job.phase,phase);
}

static void *run_link(void *unused)
{
    (void)unused;
    if (link_job.operation == DISCONNECT_LINK) {
        lan_notify_disconnect(&link_job.device, link_running);
        atomic_store(&link_job.done, true);
        return NULL;
    }
    if(link_job.operation==CHECK_LINK) {
        link_job.success=lan_poll_probe_request(&link_job.device,link_job.observed_id,link_running,&link_job.probe_ms);
    } else if (link_job.assist_id[0]) {
        link_job.success=lan_measure_probe(&link_job.device,link_running,&link_job.probe_ms);
        link_job.failure=link_job.success?NULL:"Sin respuesta a la prueba asistida.";
        if(link_running()) lan_report_probe_result(&link_job.device,link_job.assist_id,link_job.probe_ms,link_running);
    } else {
        link_job.success=lan_verify_background(&link_job.device,&link_job.failure,link_running,
            link_job.operation==CONNECT_LINK || link_job.operation==TEST_LINK ? link_progress : NULL,&link_job.probe_ms,link_job.operation==CONNECT_LINK);
    }
    atomic_store(&link_job.done, true);
    return NULL;
}

static bool start_link_assisted(LinkOperation operation, size_t slot, const LanServer *device,const char *assist_id)
{
    if (link_job.active) return false;
    link_job.operation = operation;
    link_job.slot = slot;
    link_job.device = *device;
    link_job.failure = NULL;
    snprintf(link_job.assist_id,sizeof(link_job.assist_id),"%s",assist_id?assist_id:"");
    link_job.observed_id[0]=0;
    atomic_store(&link_job.phase,LAN_VERIFY_PING);
    atomic_store(&link_job.done, false);
    atomic_store(&link_job.cancel, false);
    home_menu_protect();
    link_job.active = pthread_create(&link_job.thread, NULL, run_link, NULL) == 0;
    if (link_job.active && (operation == CONNECT_LINK || operation == TEST_LINK)) {
        view.verification_phase = LAN_VERIFY_PING;
        transfer_feedback(SOUND_START);
    }
    return link_job.active;
}

static bool start_link(LinkOperation operation,size_t slot,const LanServer *device)
{
    return start_link_assisted(operation,slot,device,NULL);
}

static void cancel_link(void)
{
    if (!link_job.active) return;
    atomic_store(&link_job.cancel, true);
    pthread_join(link_job.thread, NULL);
    link_job.active = false;
}

// Shared actions: LAN, dock, and transfer destinations all use the same link state.
static bool connection_request_link(OutboundLink *pool, const LanServer *peer, bool interrupt_heartbeat)
{
    if(lan_peer_excluded(peer)&&!inventory_has_host(nearby,nearby_count,peer->host))return false;
    size_t slot=slot_for(pool,peer);
    if (slot==CONNECTION_LIMIT) return false;
    if (interrupt_heartbeat && link_job.active && link_job.operation==CHECK_LINK) cancel_link();
    if (!start_link(CONNECT_LINK,slot,peer)) return false;
    lan_allow_peer(peer);
    pool[slot].disconnected=false;
    return true;
}
static bool connection_queue_probe(OutboundLink *pool, const LanServer *peer, bool permit_reconnect)
{
    const size_t slot=slot_for(pool,peer);
    if (slot==CONNECTION_LIMIT || !pool[slot].device.port) return false;
    OutboundLink *link=&pool[slot];
    if (link->manual_test || link->client_test_start || link->probe_reveal ||
        (link_job.active && link_job.operation==TEST_LINK && link_job.slot==slot)) return false;
    /* A probe never reopens an intentionally disconnected session. */
    (void)permit_reconnect;
    if (link->disconnected || lan_peer_excluded(peer))return false;
    link->manual_test=true;
    return true;
}
static void connection_retire_device(OutboundLink *pool,const LanServer *peer)
{
    if(link_job.active&&link_job.operation!=DISCONNECT_LINK&&!strcmp(link_job.device.host,peer->host))cancel_link();
    if(view.target&&!strcmp(view.target->host,peer->host))view.target=NULL;
    for(size_t i=0;i<CONNECTION_LIMIT;++i)
        if(pool[i].device.port&&!strcmp(pool[i].device.host,peer->host))
            pool[i]=(OutboundLink){0};
    inventory_remove_host(nearby,&nearby_count,peer->host);
    /* Don't resurrect through a scan started before this action. A later
       explicit scan resets this list, but does not reverify or reconnect. */
    if(discovery.started && ignored_during_scan_count<LAN_MAX_SERVERS*2 &&
       !inventory_has_host(ignored_during_scan,ignored_during_scan_count,peer->host))
        ignored_during_scan[ignored_during_scan_count++]=*peer;
}
static void connection_finish_drop(OutboundLink *pool,const LanServer *peer,LanServer *closing,size_t *count)
{
    /* Action callers may point directly at the slot we are about to clear. */
    const LanServer selected=*peer;peer=&selected;
    nc_heal_peer(peer);
    connection_retire_device(pool,peer);
    lan_forget_peer(peer);
    if(!peer->client_only&&*count<LAN_MAX_SERVERS){
        for(size_t i=0;i<*count;++i)if(same_device(&closing[i],peer))return;
        closing[(*count)++]=*peer;
    }
}
static PeerDropPlan drop_pending,drop_check;
static void drop_collect_demo(PeerDropPlan *p){
        unsigned gone=view.notch_preview_cancelled|view.notch_preview_completed;
        unsigned scenario=view.notch_preview_scenario;
        static const CcTextId names[]={CC_TX_TV_SCREENSHOT_PNG_0257,CC_TX_WII_U_ACCOUNT_ZIP_0334,CC_TX_SAMPLE_VIDEO_MP4_1093,
                                      CC_TX_MARIO_KART_8_ZIP_1281,CC_TX_SAMPLE_PROFILE_ZIP_0759,CC_TX_DRC_SCREENSHOT_PNG_0256};
        for(unsigned i=0;i<6;++i)if(!(gone&(1u<<i)) &&
            (scenario==4||(i<3&&scenario==3)||(i>=3&&scenario==2))){
            /* Drive rows in the combined scenario are not LAN operations:
               closing sample LAN must leave both cloud transfers running. */
            if(scenario==4 && i%3==2)continue;
            unsigned id=i%3==1?1u:0u;
            char host[16];snprintf(host,sizeof(host),"192.0.2.%u",id+1);
            size_t peer=drop_peer_index(p,host);
            if(peer==p->peers_n)continue;
            uint64_t ms=view.preview_queue.elapsed[i];
            unsigned active=preview_order_at(&view.preview_queue,i<3?0:3,0,gone,view.notch_preview_paused);
            DropPhase phase=view.notch_preview_paused&(1u<<i)?DP_PAUSED:i!=active?DP_WAITING:DP_NORMAL;
            drop_metrics(drop_append(p,(unsigned)peer,i<3?DROP_RECEIVE:DROP_SEND,i,cc_text(names[i])),(int)(ms*100/preview_duration(i)),ms,phase);
        }
}
static void drop_collect(PeerDropPlan *p){
    p->count=0;p->ambiguous=false;
    if(p->sim){drop_collect_demo(p);return;}
    for(size_t i=0;i<view.connection_count;++i){const LanServer *d=&view.connections[i].device;
        size_t j=drop_peer_index(p,d->host);if(j<p->peers_n&&(p->peers[j].port!=d->port||
          strcmp(p->peers[j].type,d->type)||strcmp(p->peers[j].name,d->name)))p->ambiguous=true;
    }
    send_queue_drop_list(p);
    size_t n=lan_receive_count();for(size_t i=0;i<n;++i){
        LanReceiveInfo r;if(!lan_receive_at(i,&r))continue;size_t j=drop_peer_index(p,r.host);
        if(j==p->peers_n)continue;
        if(r.sender[0]&&p->peers[j].name[0]&&strcmp(r.sender,p->peers[j].name))p->ambiguous=true;
        unsigned kind=view.offer_pending&&!strcmp(view.offer.address,r.host)&&!strcmp(view.offer.file,r.name)?DROP_PERMISSION:
                      (r.key&(UINT64_C(1)<<59))?DROP_RECEIVE_LEGACY:DROP_RECEIVE;
        drop_metrics(drop_append(p,(unsigned)j,kind,r.key,r.name),kind==DROP_PERMISSION?-1:(int)r.progress,r.elapsed_ms,
            r.paused?DP_PAUSED:r.deferred?DP_WAITING:r.reconnecting?DP_RECONNECT:DP_NORMAL);
    }
}
/* Refresh visible telemetry without silently broadening the user's reviewed
   scope. Confirmation still checks the entire operation set under the lock. */
static bool drop_refresh(PeerDropPlan *p){
    if(!p->count)return false;
    drop_check.peers_n=p->peers_n;memcpy(drop_check.peers,p->peers,p->peers_n*sizeof(p->peers[0]));
    drop_check.sim=p->sim;drop_check.demo_id=p->demo_id;drop_collect(&drop_check);
    bool changed=false;
    for(size_t j=p->first;j<p->count&&j<p->first+DROP_VISIBLE;++j){
        DropOperation *a=&p->ops[j];
        for(size_t k=0;k<drop_check.count;++k){
            const DropOperation *b=&drop_check.ops[k];
            if(a->peer!=b->peer||a->kind!=b->kind||a->key!=b->key)continue;
            changed|=a->percent!=b->percent||a->elapsed_ms/1000!=b->elapsed_ms/1000||a->phase!=b->phase;
            drop_metrics(a,b->percent,b->elapsed_ms,b->phase);break;
        }
    }
    return changed;
}
static void drop_open(const LanServer *peer,size_t n,bool stop,unsigned demo_id){
    if(!peer||!n||n>DROP_PEERS||view.drop_plan)return;
    PeerDropPlan *p=&drop_pending;p->peers_n=0;p->count=0;p->first=0;p->yes=p->changed=false;
    p->stop_host=stop;p->sim=demo_id<PREVIEW_PEER_LIMIT||demo_id==PREVIEW_DROP_ALL;p->demo_id=demo_id;
    for(size_t i=0;i<n;++i)if(peer[i].host[0]&&drop_peer_index(p,peer[i].host)==p->peers_n)p->peers[p->peers_n++]=peer[i];
    if(!p->peers_n)return;
    drop_collect(p);view.drop_plan=p;audio_play(SOUND_OPEN);
}
static void demo_drop_open(unsigned id){
    if(id>=preview_peer_total(view.notch_preview_scenario)||(view.notch_preview_disconnected&(1u<<id)))return;
    LanServer p={0};snprintf(p.host,sizeof(p.host),"192.0.2.%u",id+1);
    snprintf(p.name,sizeof(p.name),"%s%s",cc_text(id==1?CC_TX_SAMPLE_PHONE_0620:CC_TX_SAMPLE_PC_0737),id==2?" 2":"");
    drop_open(&p,1,false,id);
}
static void demo_drop_all_open(void){
    /* Same modal and exact peer snapshot as an individual disconnect, but
       entirely backed by the simulation model. The real view is never used. */
    const UiView *demo=ui_inbox_model(&view);
    if(!demo || !demo->notch_demo || !demo->connection_count)return;
    LanServer peers[PREVIEW_PEER_LIMIT];
    size_t n=demo->connection_count<PREVIEW_PEER_LIMIT?demo->connection_count:PREVIEW_PEER_LIMIT;
    for(size_t i=0;i<n;++i)peers[i]=demo->connections[i].device;
    drop_open(peers,n,false,PREVIEW_DROP_ALL);
}
static void connection_request_drop(OutboundLink *pool,const LanServer *peer,LanServer *closing,size_t *count){
    (void)pool;(void)closing;(void)count;drop_open(peer,1,false,PREVIEW_PEER_LIMIT);
}
static void drop_input(int hit,uint32_t buttons,OutboundLink *pool,LanServer *closing,size_t *closing_n,
                       bool *lan_enabled,bool *listener_ready){
    PeerDropPlan *p=&drop_pending;
    if((buttons&VPAD_BUTTON_B)||hit==DROP_NO){view.drop_plan=NULL;audio_play(SOUND_BACK);return;}
    if(buttons&VPAD_BUTTON_LEFT)p->yes=false;
    if(buttons&VPAD_BUTTON_RIGHT)p->yes=true;
    if(((buttons&VPAD_BUTTON_UP)||hit==DROP_PREV)&&p->first)p->first--;
    if(((buttons&VPAD_BUTTON_DOWN)||hit==DROP_NEXT)&&p->first+DROP_VISIBLE<p->count)p->first++;
    if(hit!=DROP_YES&&!(buttons&VPAD_BUTTON_A))return;
    if(hit!=DROP_YES&&!p->yes){view.drop_plan=NULL;audio_play(SOUND_BACK);return;}
    if(!p->sim){
        /* Revalidate displayed endpoint identity before touching any queue
           or connection. A different device may have acquired the IP while
           the confirmation was open. */
        for(size_t i=0;i<p->peers_n;++i){
            const LanServer *a=&p->peers[i];bool present=false;
            for(size_t j=0;j<view.connection_count;++j){
                const LanServer *b=&view.connections[j].device;
                if(same_device(a,b)&&a->client_only==b->client_only&&
                    !strcmp(a->name,b->name)&&!strcmp(a->type,b->type)){present=true;break;}
            }
            if(!present){view.drop_plan=NULL;audio_play(SOUND_ERROR);return;}
        }
    }
    drop_check=*p;drop_collect(&drop_check);
    if(drop_check.ambiguous||!drop_equal(p,&drop_check)||(!p->sim&&!send_queue_drop_apply(p))){
        drop_collect(p);p->changed=true;p->first=0;p->yes=false;audio_play(SOUND_ERROR);return;
    }
    if(p->sim){
        unsigned mask=drop_demo_mask(p);
        view.notch_preview_disconnected|=mask;
        for(size_t i=0;i<p->count;++i)view.notch_preview_cancelled|=1u<<(unsigned)p->ops[i].key;
        if(view.notch_preview_probe_peer<PREVIEW_PEER_LIMIT && (mask&(1u<<view.notch_preview_probe_peer)))view.notch_preview_probe=0;
        view.notch_preview_ips&=~mask;view.notch_preview_focus=-1;
        view.notch_preview_peer=view.notch_preview_transfer=0;
        if(!ui_notch_preview_peer_count(&view)){view.notch_preview_tab=ui_notch_preview_step(&view,1);
            if(!ui_notch_preview_transfer_count(&view))view.notch_preview_level=0;}
        view.notch_preview_changed=OSGetSystemTime();
    }else{
        /* This close was explicitly approved. Keep the operation result in
           Activity, not a new connection/transfer error in Notifications. */
        for(size_t i=0;i<p->peers_n;++i)connection_finish_drop(pool,&p->peers[i],closing,closing_n);
        if(p->stop_host){lan_host_stop();*lan_enabled=*listener_ready=false;view.hosting=false;}
    }
    view.drop_plan=NULL;if(p->sim)audio_play(SOUND_DISCONNECT);else audio_connection_notice(false);
}
#include "notice_input.inc"
/* UI invokes only while composing notification rows, never once per input poll. */
unsigned inbox_row_capabilities(const UiView *m,NoticeRow row,unsigned index){
    const TransferIssue *e=nc_offer_id(row.id)||index<(unsigned)m->offer_pending?NULL:&m->issues[index-(unsigned)m->offer_pending];
    return inbox_capabilities(m->notch_demo,row,e,nearby,nearby_count);
}
/* Reader opened from a real update notification. Restore the original
 * workspace and focus the same durable version, not a stale row number. */
static bool update_return_to_notice(void)
{
    if(!view.update_notice_return[0])return false;
    view.alerts_modal=true;view.alerts_cursor=0;view.inbox=(NoticeNav){.col=NC_MENU};
    for(unsigned i=0;i<view.issue_count;++i)
        if(view.issues[i].notice_kind==NC_UPDATE&&!strcmp(view.issues[i].update_version,view.update_notice_return)){
            view.alerts_cursor=i+(view.offer_pending?1u:0u);break;
        }
    snprintf(view.settings_notice,sizeof(view.settings_notice),"%s",view.update_notice_previous_message);
    view.update_notice_return[0]=view.update_notice_previous_message[0]=view.update_notice_request[0]=0;
    view.update_notice_notes=view.update_notice_started=view.update_notes_full=view.update_notes_current=view.update_notes_from_offer=view.update_confirm=false;
    view.update_scroll=0;return true;
}
static bool update_staging(UpdatePhase phase)
{
    return phase==UPDATE_DOWNLOADING || phase==UPDATE_VERIFYING || phase==UPDATE_INSTALLING;
}

static bool update_input(int hit,uint32_t buttons,bool *network,bool *ac,bool other_work)
{
    const UpdatePhase phase=update_view()->phase;
    if(update_ready_fence()){
        /* A focused controller action or the explicit on-screen return target;
           ignore B/X, stale confirmation actions and all navigation. */
        if(update_exit_requested)return false;
        if(!update_is_recovery()&&(hit==UI_UPDATE_LATER||(buttons&VPAD_BUTTON_B))&&update_park_ready()){
            view.settings_page=0;view.settings_selected=UI_UPDATE_SETTINGS_TILE;view.settings_notice[0]=0;
            view.update_confirm=view.update_notes_full=false;audio_play(SOUND_BACK);return true;
        }
        view.update_notes_full=view.update_confirm=false;
        if(hit==UI_NONE && (buttons&VPAD_BUTTON_A))hit=UI_UPDATE_EXIT;
        else if(hit==UI_NONE && (buttons&VPAD_BUTTON_X)&&update_restart_supported())hit=UI_UPDATE_RESTART;
        if(hit!=UI_UPDATE_EXIT && !(hit==UI_UPDATE_RESTART&&update_restart_supported()))return false;
        buttons=0;
    }
    if(hit==UI_NONE && !buttons)return false; /* No note scans/font work while idle. */
    const bool waiting=phase==UPDATE_CHECKING || update_staging(phase);
    const bool safe_cancel=phase==UPDATE_CHECKING || phase==UPDATE_DOWNLOADING;
    /* Unavailable metadata from a notification cannot expose an unrelated
       cached offer or any install action. Only Back returns to the center. */
    if(view.update_notice_return[0]&&!view.update_notes_full){
        if(hit==UI_BACK||(buttons&VPAD_BUTTON_B)){update_return_to_notice();audio_play(SOUND_BACK);return true;}
        return hit!=UI_NONE||buttons!=0;
    }
    if(view.update_notes_full){
        if(hit==UI_UPDATE_NOTES_INSTALLED || (hit==UI_NONE&&(buttons&(VPAD_BUTTON_L|VPAD_BUTTON_LEFT)))){
            if(!view.update_notes_current){ui_update_notes_reset();view.update_notes_current=true;view.update_scroll=0;audio_play(SOUND_TAB);}return true;
        }
        if((hit==UI_UPDATE_NOTES_FULL || (hit==UI_NONE&&(buttons&(VPAD_BUTTON_R|VPAD_BUTTON_RIGHT)))) && update_has_selected_notes(update_view())){
            if(view.update_notes_current){ui_update_notes_reset();view.update_notes_current=false;view.update_scroll=0;audio_play(SOUND_TAB);}return true;
        }
        if(hit==UI_BACK || (buttons&VPAD_BUTTON_B)){
            ui_update_notes_reset();view.update_notes_full=false;view.update_scroll=0;
            if(!update_return_to_notice()&&view.update_notes_from_offer){
                view.update_notes_from_offer=false;view.home=true;view.settings_open=false;
                view.update_layer=UPDATE_LAYER_OFFER;
            }
            audio_play(SOUND_BACK);
        }else if(hit==UI_UPDATE_NOTES_GO||(hit==UI_NONE&&(buttons&VPAD_BUTTON_A))){
            if(ui_music_custom_is_dirty(&view)){
                update_return_to_notice();view.alerts_modal=false;ui_update_notes_reset();
                return ui_music_custom_request_exit(&view,0);
            }
            ui_update_notes_reset();view.update_notes_full=false;view.update_scroll=0;
            if(view.update_notes_from_offer)(void)update_offer_action(UPDATE_OFFER_OPEN);
            if(view.update_notice_return[0]){
                view.update_notice_return[0]=view.update_notice_previous_message[0]=0;
                open_section(UI_SETTINGS);
            }
            view.update_notes_from_offer=false;view.update_notice_notes=false;
            view.home=false;view.settings_open=true;view.settings_page=UI_UPDATE_PAGE;
            view.workspace_nav=false;view.queue_open=false;view.update_confirm=false;view.settings_selected=0;
            view.settings_notice[0]=0;audio_play(SOUND_OPEN);
        }else if(hit==UI_UPDATE_NOTES_UP||(buttons&VPAD_BUTTON_UP))ui_update_notes_step(&view,-1);
        else if(hit==UI_UPDATE_NOTES_DOWN||(buttons&VPAD_BUTTON_DOWN))ui_update_notes_step(&view,1);
        return hit!=UI_NONE||buttons!=0;
    }
    if(!view.update_confirm&&!waiting&&update_view()->release_count>1){
        /* Catalog indices descend from newest. Visually, time advances
           toward the right: left = older (+index), right = newer (-index). */
        const int direction=hit==UI_UPDATE_VERSION_PREV||(hit==UI_NONE&&(buttons&VPAD_BUTTON_LEFT))?1:
            hit==UI_UPDATE_VERSION_NEXT||(hit==UI_NONE&&(buttons&VPAD_BUTTON_RIGHT))?-1:0;
        if(direction){
            if(update_release_step(direction)){
                view.settings_notice[0]=0;view.settings_selected=0;view.update_scroll=0;
                audio_play(SOUND_TAB);
            }
            return true; /* Browse only; never also process A/install. */
        }
    }
    if(!view.update_confirm){
        const bool have_new=update_has_selected_notes(update_view());
        if(hit==UI_UPDATE_NOTES_INSTALLED || (hit==UI_NONE&&(buttons&VPAD_BUTTON_L)) ||
           (have_new&&(hit==UI_UPDATE_NOTES_FULL || (hit==UI_NONE&&(buttons&VPAD_BUTTON_R))))){
            view.update_notes_current=hit==UI_UPDATE_NOTES_INSTALLED||(hit==UI_NONE&&(buttons&VPAD_BUTTON_L));
            view.update_notes_from_offer=false;view.update_notes_full=true;view.update_scroll=0;
            audio_play(SOUND_OPEN);return true;
        }
    }
    if(hit==UI_BACK || (buttons&VPAD_BUTTON_B)) {
        if(view.update_confirm) {
            view.update_confirm=false;
            view.settings_selected=0;
            audio_play(SOUND_BACK);
        } else if(waiting&&update_background_active()){
            view.settings_page=0;view.settings_selected=UI_UPDATE_SETTINGS_TILE;view.settings_notice[0]=0;
            audio_play(SOUND_BACK);
        } else if(waiting) {
            if(safe_cancel && update_cancel()) {
                snprintf(view.settings_notice,sizeof(view.settings_notice),cc_text(CC_TX_CANCELING_0252));
                audio_play(SOUND_BACK);
            } else if(!safe_cancel) {
                snprintf(view.settings_notice,sizeof(view.settings_notice),cc_text(CC_TX_WAIT_FOR_THIS_STEP_TO_COMPLETE_0434));
            }
        } else {
            view.settings_page=0;
            view.settings_selected=UI_UPDATE_SETTINGS_TILE;
            view.settings_notice[0]=0;
            audio_play(SOUND_BACK);
        }
        return true;
    }
    if(view.update_confirm) {
        if(buttons&(VPAD_BUTTON_LEFT|VPAD_BUTTON_RIGHT)) {
            const unsigned count=update_view()->downgrade?2u:3u;
            if(buttons&VPAD_BUTTON_RIGHT){if(view.settings_selected+1<count)++view.settings_selected;}
            else if(view.settings_selected)--view.settings_selected;
            audio_play(SOUND_MOVE);
        }
    }
    if(hit==UI_NONE && (buttons&VPAD_BUTTON_A))hit=ui_update_primary(&view);
    if(hit==UI_UPDATE_CANCEL) {
        if(view.update_confirm) {
            view.update_confirm=false;
            view.settings_selected=0;
            audio_play(SOUND_BACK);
        } else if(safe_cancel && update_cancel()) {
            snprintf(view.settings_notice,sizeof(view.settings_notice),cc_text(CC_TX_CANCELING_0252));
            audio_play(SOUND_BACK);
        }
    } else if(hit==UI_UPDATE_CHECK && !waiting && !view.update_confirm) {
        view.settings_notice[0]=0;
        view.update_scroll=0;
        if(!*network)*network=start_network(ac);
        if(!*network || !update_check()) {
            snprintf(view.settings_notice,sizeof(view.settings_notice),"%s",
                *network?cc_text(CC_TX_COULD_NOT_START_SEARCH_0683):cc_text(CC_TX_OFFLINE_CHECK_THE_WII_U_CONNECTION_AND_0965));
            audio_play(SOUND_ERROR);
        } else audio_play(SOUND_START);
    } else if(hit==UI_UPDATE_DOWNLOAD_BG && phase==UPDATE_AVAILABLE && view.update_confirm&&!update_view()->downgrade){
        view.update_confirm=false;view.settings_selected=0;view.settings_notice[0]=0;
        if(update_install_background()){
            home_menu_protect();view.settings_page=0;view.settings_selected=UI_UPDATE_SETTINGS_TILE;audio_play(SOUND_START);
        }else{snprintf(view.settings_notice,sizeof(view.settings_notice),"%s",cc_text(CC_TX_COULD_NOT_PREPARE_THE_DOWNLOAD_CHECK_T_0695));audio_play(SOUND_ERROR);}
    } else if(hit==UI_UPDATE_INSTALL && phase==UPDATE_AVAILABLE) {
        view.settings_notice[0]=0;
        if(!view.update_confirm) {
            view.update_confirm=true;
            view.settings_selected=0; /* The first A does not download; default is Cancel. */
            audio_play(SOUND_OPEN);
        } else {
            view.update_confirm=false;
            view.settings_selected=0;
            if(update_view()->downgrade?update_install_older():update_install()) {
                home_menu_protect();
                audio_play(SOUND_START);
            } else {
                snprintf(view.settings_notice,sizeof(view.settings_notice),cc_text(CC_TX_COULD_NOT_PREPARE_THE_DOWNLOAD_CHECK_T_0695));
                audio_play(SOUND_ERROR);
            }
        }
    } else if((hit==UI_UPDATE_EXIT || hit==UI_UPDATE_RESTART) && phase==UPDATE_READY && !view.update_confirm) {
        if(other_work) {
            snprintf(view.settings_notice,sizeof(view.settings_notice),cc_text(CC_TX_WAIT_FOR_TASKS_TO_FINISH_BEFORE_EXITIN_0439));
            audio_play(SOUND_ERROR);
        } else {
            /* Finish all content consumers, then attempt the verified rename.
             * The only optional relaunch is an explicit request via the documented
             * Aroma API after a successful transaction and all consumers stop. */
            if(!update_authorize_apply())return false;
            audio_play(SOUND_ACCEPT);
            if(update_is_recovery())update_recovery_authorize();
            update_restart_requested=hit==UI_UPDATE_RESTART&&update_restart_supported();
            update_exit_requested=true;
            system_exit=true;
        }
    }
    return hit!=UI_NONE || buttons!=0;
}

#include "concentration_input.inc"
int main(int argc, char **argv)
{
    WHBProcInit();
    ProcUIRegisterCallback(PROCUI_CALLBACK_RELEASE,home_media_release,NULL,100);
    restore_home_menu = OSIsHomeButtonMenuEnabled();
    home_menu_protect();
    KPADInit();controller_support_enable();
    lan_set_pump(network_pump);
    BOOL sd = WHBMountSdCard();
    const char *setup_mount=sd?WHBGetSdCardMountPath():NULL;
    if(sd)prepare_sd_layout(setup_mount);
    SetupWizard startup_setup={0};unsigned setup_kind=setup_probe(setup_mount,&startup_setup);
    /* Create the draft or migrate BEFORE generating this run's evidence. */
    if(setup_mount && setup_kind!=SETUP_RESUME)
        (void)setup_store(setup_mount,&startup_setup,setup_kind==SETUP_EXISTING);
    if(sd)cc_runtime_init(setup_mount);
    cc_language_init(sd ? WHBGetSdCardMountPath() : NULL);
    update_init(sd ? WHBGetSdCardMountPath() : NULL);
    drive_init(sd ? WHBGetSdCardMountPath() : NULL, argc>0 ? argv[0] : NULL);
    saves_catalog_preferences(sd ? WHBGetSdCardMountPath() : NULL);
    media_init(sd ? WHBGetSdCardMountPath() : NULL);
    send_queue_load_interrupted(sd ? WHBGetSdCardMountPath() : NULL);
    lan_permission_init(sd ? WHBGetSdCardMountPath() : NULL);
    const bool graphics = ui_init(sd ? WHBGetSdCardMountPath() : NULL);
    if (!graphics) {
        WHBLogConsoleInit();
        WHBLogPrint(cc_text(CC_TX_X_SEARCH_A_VERIFY_Y_SAVES_SERVER_SHUTD_1124));
    }

    bool touched = false, touch_started_in_saves = false, long_touch = false, dirty = true;
    MediaHoldToken gallery_a={0};
    OSTime gallery_a_started=0;
    bool gallery_a_pending=false,gallery_a_long=false;
    OSTime touch_begin = 0, a_begin = 0;
    bool a_pending = false, a_long = false;
    RestHold rest_hold={0},remote_rest_hold={0};
    int ir_hold_target=UI_NONE,ir_hold_x=0,ir_hold_y=0;
    uint64_t ir_hold_started=0;
    bool vpad_plus_held=false,touch_rest_held=false;
    bool rest_lcd_owned=false,rest_lcd_chord_latched=false;
    RestSensorAuto sensor_auto={0};uint64_t sensor_poll_at=0;
    uint64_t rest_display_query=0;
    OSTime last_vpad_read=0;
    int touch_x = 0, touch_y = 0, last_touch_x = 0, last_touch_y = 0;
    unsigned touch_issue_serial=0;
    char own_ip[16] = {0};
    char notice[120] = "Iniciando red local…";
    static LanServer manual = {0};
    static LanServer links[LAN_MAX_SERVERS * 2] = {0};
    static LanServer visible[QUEUE_MAX_TARGETS] = {0};
    static OutboundLink outbound[CONNECTION_LIMIT] = {0};
    static LanServer closing[LAN_MAX_SERVERS] = {0};
    size_t closing_count = 0;
    unsigned test_ok = 0, test_failed = 0;
    bool test_batch = false;
    SoundCue lan_result_cue = SOUND_CUE_COUNT;
    view = (UiView){.home = true,.gamepad_control=true, .notice = notice, .own_ip = own_ip, .devices = visible, .links = links, .queue = &queue_view};
    lan_read_connection_prefs(&view.lan_private_ips,&view.lan_live_status);
    view.rest_disconnect_on_sleep=rest_disconnect_preference(sd?WHBGetSdCardMountPath():NULL);
    rest_entry_preference(sd?WHBGetSdCardMountPath():NULL,&view.rest_entry_enabled,&view.rest_entry_keep);
    view.sensor_bar_auto=rest_sensor_preference(sd?WHBGetSdCardMountPath():NULL);
    view.online_sharing=rest_read_power_bool(sd?WHBGetSdCardMountPath():NULL,"online-sharing.cfg");
    if(setup_kind!=SETUP_EXISTING){
        view.setup=startup_setup;view.setup.first=view.setup.active=true;
        if(setup_kind!=SETUP_RESUME){
            view.setup.prefs=ui_setup_current(view.lan_private_ips,view.lan_live_status);
            view.setup.prefs.lang=CC_LANG_SYSTEM;
            if(setup_mount && !setup_store(setup_mount,&view.setup,false))view.setup.error=1;
        }
        if(!setup_mount)view.setup.error=2;
    }
    if (graphics) {
        ui_draw(&view);
        audio_init(sd ? WHBGetSdCardMountPath() : NULL);
    }
    if(view.setup.active){
        ui_setup_refresh_notices(&view.setup.prefs);
        if(view.setup.step==SETUP_REVIEW)view.setup.focus=setup_rows(SETUP_REVIEW);
    }
    if (drive_view()->restore.pending) notify_dock(cc_source(CC_TX_RECOVERY_PENDING_REVIEW_NOTIFICATIONS_0863));

    char test_path[256] = {0};
    bool has_manual = sd && find_manual_host(&manual, test_path, sizeof(test_path));
    bool ac = false;
    bool network = start_network(&ac);
    // A phone can find this app even when it starts its search first.
    // The explicit host control still lets the user stop advertising and serving LAN.
    bool listener_ready = network && start_host(own_ip);
    bool lan_enabled = true;
    OSTime next_listener_retry = OSGetSystemTime() + OSMillisecondsToTicks(2000);
    bool search = false;
    bool audio_paused = false;
    OSTime resumed_presence=0;
    uint32_t previous_vpad_stick = 0;
    UpdatePhase update_previous=update_view()->phase;
    bool update_ready_presented=false,update_ready_touch=false,update_entry_pending=false;
    bool update_layer_touch=false,update_layer_drain=false,update_first_draw=false,update_mark_attempted=false;
    uint64_t update_poll_at=OSTicksToMilliseconds(OSGetSystemTime())+3000,update_cue_at=0;
    unsigned update_cue_bucket=0;

    while (process_running()) {
        if (!ProcUIInForeground()) {
            if(!audio_paused)controller_rumble_stop();
            const uint64_t display_now=OSTicksToMilliseconds(OSGetSystemTime());
            if(!rest_lcd_owned || display_now>=rest_display_query) {
                rest_display_query=display_now+REST_DISPLAY_POLL_MS;
                if(rest_wake_gamepad(&rest_lcd_owned))view.rest_display=(RestDisplay){0};
            }
            rest_hold=remote_rest_hold=(RestHold){0};
            audio_rest_fill(false);
            ir_hold_target=UI_NONE;ir_hold_started=0;
            touch_fx_suspend(&view.touch_fx);
            view.controller_pointer=(WiiPointerCursor){0};
            touched=touch_started_in_saves=false;
            view.rest_progress=view.rest_arc_progress=0;
            vpad_plus_held=touch_rest_held=false;
            video_background(true);
            if (graphics) ui_suspend();
            if (!audio_paused) audio_suspend();
            audio_paused = true;
            dirty = true;
            OSSleepTicks(OSMillisecondsToTicks(16));
            continue;
        }
        if(cache_tick(OSTicksToMilliseconds(OSGetSystemTime())))dirty=true;
        if(online_job.active){
            unsigned bytes=atomic_load(&online_bytes);
            if(bytes!=view.online_export_bytes){view.online_export_bytes=bytes;dirty=true;}
            unsigned phase=atomic_load(&online_phase);
            if(phase!=view.online_export_phase){view.online_export_phase=phase;dirty=true;}
            if(atomic_load_explicit(&online_done,memory_order_acquire)){
                pthread_join(online_job.thread,NULL);online_job.active=false;
                view.online_export_receipt=online_job.receipt;
                view.online_export_bytes=atomic_load(&online_bytes);
                view.online_export_phase=online_result_phase(online_job.ok&&online_job.receipt.valid,atomic_load(&online_stop));
                view.online_export_cancel_requested=false;
                snprintf(view.online_export_message,sizeof(view.online_export_message),"%s",online_job.notice);
                audio_play(view.online_export_phase==ONLINE_OK?SOUND_SUCCESS:view.online_export_phase==ONLINE_CANCELED?SOUND_BACK:SOUND_ERROR);
                dirty=true;
            }
        }
        if(speed_tick() && view.settings_open && view.settings_page==12)dirty=true;
        const bool reacquired=atomic_exchange_explicit(&home_audio_released,false,memory_order_acq_rel);
        if (audio_paused || reacquired) {
            controller_support_enable();
            controller_notice_suspend();
            resumed_presence=OSGetSystemTime();
            for(unsigned ch=0;ch<4;++ch)if(cc_pad_observe(&external_episode[ch],false,0))external_episode_reset(ch);
            video_os_resume();audio_resume();dirty=true;
        }
        cc_runtime_tick((unsigned)video_status(), video_decoder_backend(), video_decoder_fallbacks(), video_status()==VIDEO_LOADING || video_status()==VIDEO_PLAYING,
                        audio_clip_pending(), (unsigned)discovery.started + link_job.active +
                        (unsigned)(queue_view.active || queue_view.pending) + (unsigned)drive_view()->busy + (unsigned)media_work_active(),
                        OSTicksToMilliseconds(OSGetSystemTime()));
        audio_paused = false;
        /* Navigation happens after the input dispatcher. Close the startup
           window before joining a just-finished worker on the next frame. */
        if((!view.home||view.settings_open||view.update_notice_return[0])&&!view.update_notes_from_offer&&!view.update_layer)
            update_startup_abandon();
        if(update_tick()) {
            const UpdatePhase phase=update_view()->phase;
            const bool watching=view.settings_open && view.settings_page==UI_UPDATE_PAGE;
            if(watching && !view.queue_open && phase!=update_previous) {
                if(phase==UPDATE_AVAILABLE) audio_play(SOUND_RESULTS);
                else if(phase==UPDATE_CURRENT || phase==UPDATE_READY) audio_play(SOUND_SUCCESS);
                else if(phase==UPDATE_ERROR) audio_play(SOUND_ERROR);
                else if(phase==UPDATE_VERIFYING || phase==UPDATE_INSTALLING) audio_play(SOUND_TAB);
                if(view.settings_notice[0])view.settings_notice[0]=0;
            }
            if(watching && phase==UPDATE_DOWNLOADING){
                unsigned bucket=update_view()->progress/25;
                uint64_t ms=OSTicksToMilliseconds(OSGetSystemTime());
                if(bucket>update_cue_bucket && ms>=update_cue_at){
                    audio_play(SOUND_TAB);update_cue_at=ms+650;
                }
                update_cue_bucket=bucket;
            }else if(phase!=UPDATE_DOWNLOADING)update_cue_bucket=0;
            if(watching||update_background_active()||update_ready_available()||
               update_staging(update_previous))dirty=true;
            if(phase==UPDATE_READY&&update_previous!=UPDATE_READY&&update_ready_available()&&!update_ready_fence()&&!update_ready_prompt_pending()&&update_notification_popups()){
                transfer_toast(ISSUE_GENERAL,cc_source(CC_TX_UP_BG_READY));
                snprintf(view.toast_message,sizeof(view.toast_message),"%s",update_view()->version);audio_play(SOUND_SUCCESS);
            }
            if(phase!=update_previous)cc_runtime_event(CC_LOG_UPDATE,phase);
            update_previous=phase;
        }
        if(update_notice_sync())dirty=true;
        char discovered_update[32];
        if(update_take_notice_toast(discovered_update)){
            transfer_toast(ISSUE_GENERAL,cc_source(CC_TX_UP_NEW_TITLE));
            snprintf(view.toast_message,sizeof(view.toast_message),"%s",discovered_update);
            audio_play(SOUND_RESULTS);dirty=true;
        }
#ifdef CREAM_PERF
        OSTime logic_begin = OSGetSystemTime();
#endif
        if (lan_enabled && network && !listener_ready && OSGetSystemTime() >= next_listener_retry) {
            listener_ready = start_host(own_ip);
            next_listener_retry = OSGetSystemTime() + OSMillisecondsToTicks(2000);
        }
        lan_host_poll();
        LanServer remote_close;
        while(lan_take_closed_peer(&remote_close)){
            /* The peer ended its real session. Report locally once, but never
               send a second close request. Our own retired slots are absent. */
            for(unsigned j=0;j<CONNECTION_LIMIT;++j)if(outbound[j].device.port&&
                !strcmp(outbound[j].device.host,remote_close.host)&&
                lost_device_report(outbound,&outbound[j],OSGetSystemTime(),true,
                    view.setup.active||view.update_layer||update_view()->phase==UPDATE_READY)){dirty=true;break;}
            drop_check.peers[0]=remote_close;drop_check.peers[0].port=0;drop_check.peers_n=1;drop_check.count=0;drop_check.ambiguous=false;
            send_queue_drop_list(&drop_check);(void)send_queue_drop_apply(&drop_check);
            lan_forget_peer(&remote_close);connection_retire_device(outbound,&remote_close);dirty=true;
        }
        if (view.lan_error_until && OSGetSystemTime() >= view.lan_error_until) {
            view.lan_error_until = 0;
            dirty = true;
        }
        bool receiving;
        int receive_progress=lan_progress(&receiving);
        if (view.lan_receive_progress!=receive_progress || view.lan_incoming!=receiving) {
            view.lan_receive_progress=receive_progress;
            view.lan_incoming=receiving;
            dirty=true;
        }
        const char *received_notice = lan_take_receive_notice();
        if (received_notice) {
            const LanNoticeObject *object=lan_last_notice_object();
            bool received=object->stored;
            /* LAN transfer history remains in Recibidos/Enviados. The bell
               surfaces failures only; a success heals this exact sender/file. */
            bool was_failed=false;
            for(unsigned j=view.issue_count;j--;){
                TransferIssue *e=&view.issues[j];
                if(e->notice_kind==NC_RECEIVE_FAIL && nc_same_receipt(&e->notice_object,object)){
                    remove_transfer_issue(j);was_failed=true;
                }
            }
            if(was_failed&&received)audio_notice(AUDIO_NOTICE_RESOLVED);
            if(!received){
                add_transfer_issue(ISSUE_RECEIVED,0,cc_source(CC_TX_LAN_RECEPTION_0534),received_notice,AUDIO_NOTICE_ERROR);
                media_record_transfer_error(ISSUE_RECEIVED,object->name[0]?object->name:cc_source(CC_TX_LAN_RECEPTION_0534),
                    "LAN",object->sender,"Wii U",NULL,received_notice);
                view.issues[0].notice_kind=NC_RECEIVE_FAIL;view.issues[0].notice_object=*object;
            }
            if (!received) view.lan_error_until = OSGetSystemTime() + OSSecondsToTicks(3);
            transfer_feedback(received ? SOUND_SUCCESS : SOUND_ERROR);
            dirty = true;
        }
        const LanOffer *offer = lan_pending_offer();
        if (view.offer_pending != (offer != NULL) || (offer && offer->serial!=view.offer.serial)) {
            view.offer_read=view.offer_chosen=false;
            view.offer_pending = offer != NULL;
            if (offer) {
                view.offer = *offer;
                /* A real offer remains pending and reviewable; a simulator
                   never opens a real consent prompt over its sample rows. */
                view.offer_open = !view.alerts_modal && !(view.settings_open && view.settings_page==UI_NOTCH_PREVIEW_PAGE);
                view.offer_selected = 0;
                char incoming[128];
                snprintf(incoming,sizeof(incoming),"Solicitud · %.45s · %.60s",offer->device,offer->file);
                transfer_toast(ISSUE_RECEIVED,incoming);
                audio_notice(AUDIO_NOTICE_INCOMING); /* Edge: unique offer serial. */
                audio_play(SOUND_OPEN);
            }
            else view.offer_open = false;
            dirty = true;
        }
        if (link_job.active && (link_job.operation == CONNECT_LINK || link_job.operation == TEST_LINK)) {
            LanVerifyPhase phase = atomic_load(&link_job.phase);
            if (phase != view.verification_phase) {
                view.verification_phase = phase;
                if (!atomic_load(&link_job.done)) audio_play(SOUND_KEY);
                dirty = true;
            }
        }
        if (link_job.active && atomic_load(&link_job.done)) {
            pthread_join(link_job.thread, NULL);
            link_job.active = false;
            OutboundLink *link = &outbound[link_job.slot];
            const LinkOperation operation = link_job.operation;
            if(cc_debug_verbose()||!link_job.success)cc_runtime_event(CC_LOG_CONNECTION,link_job.success?1+(int)operation:-1-(int)operation);
            const bool checking = operation == CHECK_LINK;
            const bool assisted = link_job.assist_id[0] != 0;
            const OSTime probe_started = link->probe_started;
            char previous_probe[LAN_PROBE_ID_CAP];
            snprintf(previous_probe,sizeof(previous_probe),"%s",link->last_probe_request);
            if(checking && link_job.success && link_job.observed_id[0] &&
               strcmp(link_job.observed_id,link->last_probe_request) && !link->disconnected) {
                snprintf(link->probe_request,sizeof(link->probe_request),"%s",link_job.observed_id);
                link->probe_request_time=OSGetSystemTime();
            }
            if(checking && !link_job.observed_id[0]) link->probe_request[0]=0;
            if(checking) {
                link->live_measured=link_job.success && link_job.probe_ms>=0;
                if(link->live_measured)link->status_ms=link_job.probe_ms;
            }
            if (view.target && !view.verification && (operation == CONNECT_LINK || operation == TEST_LINK)) {
                visible_target = link_job.device;
                view.verification = link_job.success ? 1 : 2;
                snprintf(view.verification_message, sizeof(view.verification_message), "%s",
                         link_job.success ? cc_text(CC_TX_PING_AND_PACKAGE_VERIFIED_0765) : link_job.failure ? link_job.failure : cc_text(CC_TX_NO_RESPONSE_0972));
                view.activity = UI_IDLE;
                dirty = true;
            }
            if (operation != DISCONNECT_LINK && link_job.success) {
                if((!checking || link_job.probe_ms>=0) && nc_heal_peer(&link_job.device)){audio_notice(AUDIO_NOTICE_RESOLVED);dirty=true;}
                link->misses = 0;
                if (!checking) {
                    lan_register_verified(&link_job.device);
                    *link = (OutboundLink){.device = link_job.device};
                    // Linking and recovering already measure a real ping. Keep that
                    // sample for both the compact notch and the LAN map.
                    if (operation != TEST_LINK && link_job.probe_ms>=0)
                        *link=(OutboundLink){.device=link_job.device,.probe_ended=OSGetSystemTime(),
                            .probe_ok=true,.probe_ms=link_job.probe_ms};
                    snprintf(link->last_probe_request,sizeof(link->last_probe_request),"%s",previous_probe);
                    if (operation == CONNECT_LINK) {
                        snprintf(notice, sizeof(notice), cc_text(CC_TX_CONNECTED_TO_75S_0293), link->device.name);
                        lan_result_cue = SOUND_SUCCESS;
                    } else if (operation == RECOVER_LINK) {
                        snprintf(notice, sizeof(notice), cc_text(CC_TX_CONNECTED_TO_75S_0293), link->device.name);
                    }
                    dirty = true;
                }
            } else if (operation == TEST_LINK || operation == CONNECT_LINK) {
                if (!assisted && (operation == CONNECT_LINK || link->retries)) {
                    link->device = link_job.device;
                    link->retries = 4;
                    lan_clear_verified(&link->device);
                }
                if (operation == CONNECT_LINK) {
                    snprintf(notice, sizeof(notice), cc_text(CC_TX_S_USE_TEST_TO_RECONNECT_0010),
                             link_job.failure ? link_job.failure : cc_text(CC_TX_COULD_NOT_VERIFY_0702));
                    view.lan_error_until = OSGetSystemTime() + OSSecondsToTicks(3);
                    lan_result_cue = SOUND_ERROR;
                    nc_heal_peer(&link_job.device); /* replace this peer's old failure */
                    add_transfer_issue(ISSUE_GENERAL,0,link_job.device.name,notice,AUDIO_NOTICE_ERROR);view.issues[0].notice_kind=NC_LINK;view.issues[0].notice_peer=link_job.device;
                }
                dirty = true;
            } else if ((checking && ++link->misses >= 2) || operation == RECOVER_LINK) {
                lan_clear_verified(&link->device);
                ++link->retries;
                if (link->retries == 1) transfer_feedback(SOUND_ERROR);
                if(link->retries==4&&lost_device_report(outbound,link,OSGetSystemTime(),false,
                    view.setup.active||view.update_layer||update_view()->phase==UPDATE_READY))dirty=true;
                snprintf(notice, sizeof(notice), link->retries <= 3 ?
                    cc_text(CC_TX_RECONNECTING_TO_75S_0858) : cc_text(CC_TX_NO_RESPONSE_FROM_70S_0971), link->device.name);
                dirty = true;
            }
            if (operation == TEST_LINK && probe_started) {
                link->probe_started = probe_started;
                link->probe_ended = OSGetSystemTime();
                link->probe_ok = link_job.success;
                link->probe_ms = link_job.probe_ms;
                link->probe_reveal=probe_result_time(link);
            }
            if (operation == CONNECT_LINK && view.transfer.page == TRANSFER_TARGETS) {
                snprintf(view.transfer.message,sizeof(view.transfer.message),"%s", link_job.success ?
                    cc_text(CC_TX_VERIFIED_PRESS_A_TO_MARK_THE_DEVICE_1057) :
                    link_job.failure ? link_job.failure : cc_text(CC_TX_COULD_NOT_VERIFY_DEVICE_0701));
            }
            if(operation!=DISCONNECT_LINK&&link_job.success)link->last_seen=OSGetSystemTime();
            if (operation != DISCONNECT_LINK)
                link->heartbeat = OSGetSystemTime() + OSMillisecondsToTicks(link->retries ? 1800 * link->retries :
                    view.lan_live_status || !strncmp(link->device.type,"windows",7) || !strncmp(link->device.type,"android",7) ? 1500 : HEARTBEAT_MS);
        }
        if (view.target && !view.verification)
            view.animation_ms = (unsigned)OSTicksToMilliseconds(OSGetSystemTime() - animation_start);

        LanServer remaining[CONNECTION_LIMIT] = {0};
        LanServer inbound[LAN_MAX_SERVERS];
        size_t inbound_count = lan_host_peers(inbound);
        size_t connected_count = 0;
        bool reconnecting = false;
        for (size_t i = 0; i < inbound_count; ++i) {
            size_t slot = slot_for(outbound, &inbound[i]);
            if (slot == CONNECTION_LIMIT) for (size_t j = LAN_MAX_SERVERS; j < CONNECTION_LIMIT; ++j) {
                if (!outbound[j].client_test_start && !outbound[j].manual_test && !outbound[j].disconnected &&
                    !lan_client_seen(&outbound[j].device)) { slot = j; break; }
            }
            if (slot < CONNECTION_LIMIT) {
                OutboundLink *link=&outbound[slot];
                if (link->device.port && (!same_device(&link->device,&inbound[i]) ||
                    strcmp(link->device.name,inbound[i].name) || strcmp(link->device.type,inbound[i].type)))
                    *link=(OutboundLink){0};
                link->device=inbound[i];
            }
        }
        UiConnection managed[CONNECTION_LIMIT] = {0};
        size_t managed_count = 0;
        OSTime now = OSGetSystemTime();
        if(view.settings_open&&view.settings_page==UI_NOTCH_PREVIEW_PAGE){
            unsigned s=view.notch_preview_scenario,previous=view.notch_preview_completed;
            preview_advance(&view.preview_queue,OSTicksToMilliseconds(now),view.preview_halted?0u:s==4?9u:s==2?8u:s==3?1u:0u,
                            view.notch_preview_paused,view.notch_preview_cancelled,&view.notch_preview_completed);
            if(previous!=view.notch_preview_completed){
                if((view.notch_preview_tab==DOCK_DOWNLOADS||view.notch_preview_tab==DOCK_TRANSFERS)&&!ui_notch_preview_transfer_count(&view)){
                    view.notch_preview_transfer=0;view.notch_preview_focus=-1;view.notch_preview_tab=ui_notch_preview_step(&view,1);
                    if(!ui_notch_preview_transfer_count(&view)&&!ui_notch_preview_peer_count(&view))view.notch_preview_level=0;
                }else if(view.notch_preview_transfer>=ui_notch_preview_transfer_count(&view))view.notch_preview_transfer=0;
                dirty=true;
            }
        }
        for (size_t i = 0; i < CONNECTION_LIMIT; ++i) {
            OutboundLink *link = &outbound[i];
            if (!link->device.port || link->disconnected) continue;
            bool client = link->device.client_only;
            uint64_t seen = client ? lan_client_seen(&link->device) : 0;
            if(client&&(!seen||(now>=seen&&now-seen>OSSecondsToTicks(60)))){
                /* Match lan_host_peers' existing 60s liveness window.
                   Keep the policy/credentials: this is not a manual drop. */
                if(lan_enabled&&(!resumed_presence||(seen&&seen>=resumed_presence))&&lost_device_report(outbound,link,now,false,
                    view.setup.active||view.update_layer||update_view()->phase==UPDATE_READY))dirty=true;
                *link=(OutboundLink){0};continue;
            }
            if(!client && link->retries>3 && !link->manual_test && !link->probe_reveal)continue;
            bool connected = !link->disconnected && (client ? seen != 0 : link->retries == 0);
            if(connected&&(client?seen!=0:link->last_seen!=0)){
                if(!link->connected_since){link->connected_since=now?now:1;link->loss_reported=false;}
            }else link->connected_since=0;
            bool running_test = !client && link_job.active && link_job.slot == i && link_job.operation == TEST_LINK;
            if (client && !link->disconnected) {
                LanHostedProbe remote={0};
                bool has_result=lan_host_probe_state(&link->device,&remote);
                if (link->client_test_start) {
                    const bool answered=has_result && remote.requested_by_host && remote.phase!=LAN_PROBE_RUNNING;
                    if (answered || now-link->client_test_start>=OSSecondsToTicks(14)) {
                        if(!answered)lan_host_probe_expire(&link->device);
                        link->probe_ended=now;
                        link->probe_ms=answered && remote.phase==LAN_PROBE_MEASURED?remote.ms:-1;
                        link->probe_ok=link->probe_ms>=0;
                        link->probe_reveal=probe_result_time(link);
                        link->client_test_start=0;
                        link->hosted_probe_revision=remote.revision;
                        dirty=true;
                    }
                } else if (has_result && remote.revision!=link->hosted_probe_revision) {
                    link->hosted_probe_revision=remote.revision;
                    if(!remote.requested_by_host &&
                       (remote.phase==LAN_PROBE_MEASURED || remote.phase==LAN_PROBE_FAILED)) {
                        // A phone/PC running its own test reports a measured RTT.
                        // Consume the snapshot, never infer an RTT from heartbeats.
                        link->probe_started=0;
                        link->probe_ended=now;
                        link->probe_ms=remote.phase==LAN_PROBE_MEASURED?remote.ms:-1;
                        link->probe_ok=link->probe_ms>=0;
                        if(link->probe_ok && nc_heal_peer(&link->device))audio_notice(AUDIO_NOTICE_RESOLVED);
                        link->probe_reveal=0;
                        dirty=true;
                    }
                }
            }
            if (link->probe_reveal && now>=link->probe_reveal) {
                link->probe_reveal=0;
                inbox_probe_job(&link->device,true,link->probe_ok,link->probe_ms);
                if (!link->disconnected) {
                    lan_result_cue=link->probe_ok?SOUND_SUCCESS:SOUND_ERROR;
                    if(link->probe_ok) {
                        if(nc_heal_peer(&link->device))audio_notice(AUDIO_NOTICE_RESOLVED);
                        ++test_ok;
                        if(link->probe_ms>=0)snprintf(notice,sizeof(notice),"%.62s: %d ms.",link->device.name,link->probe_ms);
                        else notice[0]=0;
                    } else {
                        ++test_failed;
                        snprintf(notice,sizeof(notice),cc_text(CC_TX_63S_DID_NOT_RESPOND_TO_TEST_0006),link->device.name);
                        view.lan_error_until=now+OSSecondsToTicks(3);
                        nc_heal_peer(&link->device);
                        add_transfer_issue(ISSUE_GENERAL,0,link->device.name,notice,AUDIO_NOTICE_ERROR);view.issues[0].notice_kind=NC_LINK;view.issues[0].notice_peer=link->device;
                    }
                    dirty=true;
                }
            }
            size_t duplicate=managed_count;
            for (size_t j=0;client && j<managed_count;++j) {
                const LanServer *direct=&managed[j].device;
                if(!direct->client_only && !strcmp(direct->host,link->device.host) &&
                    !strcmp(direct->name,link->device.name) && !strcmp(direct->type,link->device.type)) {
                    duplicate=j;
                    break;
                }
            }
            if(duplicate<managed_count) {
                bool direct_ready=false;
                for(size_t j=0;j<connected_count;++j)
                    if(same_device(&managed[duplicate].device,&remaining[j]) &&
                        !remaining[j].client_only)direct_ready=true;
                if(direct_ready || !connected)continue;
            }
            reconnecting |= !client && link->retries && link->retries <= 3;
            if (connected) remaining[connected_count++] = link->device;
            bool probing = running_test || link->client_test_start || link->probe_reveal;
            if(duplicate==managed_count)++managed_count;
            managed[duplicate] = (UiConnection){
                .device = link->device,
                .status = probing ? "Probando…" : link->manual_test ? "En cola" :
                    link->disconnected ? "Desconectado" : connected ? (client ? "Cliente conectado" : "Conectado") :
                    !client && link->retries <= 3 ? "Reconectando…" : "Sin respuesta",
                .probe_started = (probing || link->probe_ended) ? (uint64_t)link->probe_started : 0,
                .last_seen=client?seen:(uint64_t)link->last_seen,.connected_since=(uint64_t)link->connected_since,
                .probe_ended = (uint64_t)link->probe_ended, .probe_ms=probing?-1:link->probe_ms, .probe_ok = link->probe_ok,
                .live_measured=view.lan_live_status && connected && link->live_measured,.status_ms=link->status_ms};
        }
        bool managed_changed = managed_count != view.connection_count;
        for (size_t i = 0; !managed_changed && i < managed_count; ++i) {
            const UiConnection *a = &view.connections[i], *b = &managed[i];
            managed_changed = !same_device(&a->device, &b->device) || strcmp(a->status, b->status) ||
                strcmp(a->device.name, b->device.name) || strcmp(a->device.type, b->device.type) ||
                a->device.client_only != b->device.client_only || a->probe_started != b->probe_started ||
                (view.lan_detail_open&&a->last_seen!=b->last_seen) || a->connected_since!=b->connected_since || a->probe_ended != b->probe_ended || a->probe_ok != b->probe_ok || a->probe_ms != b->probe_ms ||
                a->live_measured != b->live_measured || (b->live_measured && a->status_ms != b->status_ms);
        }
        if (managed_changed) {
            memcpy(view.connections, managed, managed_count * sizeof(*managed));
            view.connection_count = managed_count;
            const size_t visible_count=managed_count+view.count;
            if (view.connection_selected >= visible_count) view.connection_selected = visible_count ? visible_count - 1 : 0;
            dirty = true;
        }
        if (test_batch) {
            bool pending = link_job.active && link_job.operation == TEST_LINK;
            for (size_t i = 0; i < CONNECTION_LIMIT; ++i)
                pending |= outbound[i].manual_test || outbound[i].client_test_start || outbound[i].probe_reveal;
            if (!pending) {
                snprintf(notice, sizeof(notice), cc_text(CC_TX_TEST_FINISHED_U_RESPONDED_U_NO_RESPONS_0800), test_ok, test_failed);
                test_batch = false;
                dirty = true;
            }
        }
        bool links_changed = connected_count != view.link_count ||
                             memcmp(links, remaining, connected_count * sizeof(*links)) != 0;
        if (links_changed) {
            if(connected_count>view.link_count)audio_connection_notice(true);
            else if(connected_count<view.link_count&&!lan_loss_announced)audio_connection_notice(false);
            memcpy(links, remaining, connected_count * sizeof(*links));
            view.link_count = connected_count;
            dirty = true;
        }
        lan_loss_announced=false;
        view.peer = connected_count ? &links[0] : NULL;
        if (links_changed && view.transfer.page == TRANSFER_TARGETS) collect_receivers(nearby, nearby_count);
        static uint64_t detail_second;
        if(view.lan_detail_open){
            const uint64_t elapsed=OSTicksToMilliseconds(now)/1000;
            if(detail_second!=elapsed){detail_second=elapsed;dirty=true;}
        }
        bool active = view.hosting || connected_count || reconnecting || view.target;
        size_t old_sent = queue_view.sent, old_failed = queue_view.failed;
        if (send_queue_snapshot(&queue_view)) {
            if(nc_reconcile_queue(&queue_view))audio_notice(AUDIO_NOTICE_RESOLVED);
            if(queue_view.sent>old_sent)cc_runtime_event(CC_LOG_QUEUE,(int)(queue_view.sent-old_sent));
            if(queue_view.failed>old_failed)cc_runtime_event(CC_LOG_QUEUE,-(int)(queue_view.failed-old_failed));
            for (size_t i = 0; i < queue_view.count; ++i) {
                const SendRow *row = &queue_view.rows[i];
                if ((row->state != SEND_FAILED && row->state!=OFFERED) || row->interrupted || !row->batch) continue;
                unsigned key = row->batch * 65537u + (unsigned)row->target * 257u + row->attempts;
                if(row->state==OFFERED&&!row->receiver_failed)key^=0x80000000u;
                char title[95];
                snprintf(title,sizeof(title),"LAN · %.46s · %.34s",row->game,row->device);
                const bool failed=row->state==SEND_FAILED||row->receiver_failed;
                const bool fresh_issue=add_transfer_issue(ISSUE_SENT,key,title,row->error,
                    failed?AUDIO_NOTICE_ERROR:AUDIO_NOTICE_INFO);
                if(fresh_issue&&failed)
                    media_record_transfer_error(ISSUE_SENT,row->game,row->local_copy?"SD":"LAN","Wii U",
                        row->local_copy?"SD":row->device,row->type,row->error);
                if(view.issue_count && view.issues[0].key==key) {
                    view.issues[0].notice_kind=row->state==OFFERED?(row->receiver_failed?NC_REMOTE_FILE_FAIL:NC_OUT):NC_SEND_FAIL;view.issues[0].queue_attempt=row->attempts;
                    view.issues[0].retry_batch=row->batch;
                    view.issues[0].retry_target=row->target;
                }
            }
            if (queue_view.failed > old_failed) {
                view.lan_error_until = OSGetSystemTime() + OSSecondsToTicks(3);
                transfer_feedback(SOUND_ERROR);

            }
            else if (queue_view.sent > old_sent) {
                transfer_feedback(SOUND_SUCCESS);
                /* A named, confirmed event is drained from the media journal below. */
            }
            if (view.queue_selected >= queue_view.count)
                view.queue_selected = queue_view.count ? queue_view.count - 1 : 0;
            dirty = true;
        }

        if (discovery.started && atomic_load(&discovery.done)) {
            pthread_join(discovery.thread, NULL);
            discovery.started = false;
            if(discovery.setup_kind){
                setup_lan_complete(&view.setup);
            }else if (!atomic_load(&discovery.cancel)) {
                nearby_count = discovery.count;
            if(cc_debug_verbose())cc_runtime_event(CC_LOG_DISCOVERY,(int)nearby_count);
                memcpy(nearby, discovery.found, nearby_count * sizeof(*nearby));
                for(size_t j=0;j<ignored_during_scan_count;++j)inventory_remove_host(nearby,&nearby_count,ignored_during_scan[j].host);
                if (view.transfer.page == TRANSFER_TARGETS) collect_receivers(nearby, nearby_count);
                if (nearby_count && !view.peer) snprintf(notice, sizeof(notice), cc_text(CC_TX_A_VERIFY_DEVICE_0089));
            }
            if (view.activity == UI_SCANNING) view.activity = UI_IDLE;
            dirty = true;
        }

        LanServer combined[QUEUE_MAX_TARGETS];
        size_t visible_count = view.connections_open ? 0 : view.link_count;
        memcpy(combined, links, visible_count * sizeof(*combined));
        for (size_t i = 0; i < nearby_count; ++i) {
            bool registered = false;
            if (view.connections_open) for (size_t j = 0; j < view.connection_count; ++j)
                if (same_device(&view.connections[j].device,&nearby[i])) registered = true;
            if (!registered && !includes_device(combined,visible_count,&nearby[i])) combined[visible_count++] = nearby[i];
        }
        if (visible_count != view.count || memcmp(visible, combined, visible_count * sizeof(*visible)) != 0) {
            LanServer previous = view.selected < view.count ? visible[view.selected] : (LanServer){0};
            memcpy(visible, combined, visible_count * sizeof(*visible));
            view.count = visible_count;
            view.selected = 0;
            for (size_t i = 0; i < view.count; ++i)
                if (same_device(&visible[i], &previous)) view.selected = i;
            dirty = true;
        }

        if(!update_notification_popups()&&view.toast_started){view.toast_started=0;dirty=true;}
        if(view.toast_started) {
            static unsigned previous_toast_frame;
            unsigned elapsed=(unsigned)OSTicksToMilliseconds(OSGetSystemTime()-view.toast_started);
            if(elapsed>=UI_TOAST_MS) {
                view.toast_started=0;
                previous_toast_frame=0;
                dirty=true;
            } else if(elapsed<244 || elapsed>=2380) {
                unsigned frame=elapsed/34;
                if(frame!=previous_toast_frame){previous_toast_frame=frame;dirty=true;}
            }
        }
        if (view.gallery_full && view.gallery_controls_until &&
            (uint64_t)OSGetSystemTime() >= view.gallery_controls_until) {
            view.gallery_controls_until = 0;
            if (view.gallery && view.media_detail) dirty = true;
        }
        if (!view.gallery || !view.media_detail) view.gallery_full = false;
        VPADStatus pad;
        VPADReadError error=VPAD_READ_NO_SAMPLES;
        bool fresh_touch=false;
        WiiPointerCursor ir;
        controller_notice_quiet=view.setup.active||view.update_layer||update_view()->phase==UPDATE_READY||rest_lcd_owned;
        const CcAsymMode split_drawn=ui_asym_presented_mode();
        uint32_t external_buttons=controller_buttons(&ir,&view);
        static bool asym_external_fence;
        bool external_held=ir.held||ir.grabbing||wiimote_plus_held;
        for(unsigned ch=0;ch<4;++ch)external_held|=external_visual_held[ch]!=0||external_visual_stick[ch]!=0;
        dirty|=ui_asym_status_pointer(split_drawn==CC_ASYM_TV_STATUS?ir:(WiiPointerCursor){0});
        if(split_drawn==CC_ASYM_TV_STATUS||asym_external_fence){
            if(split_drawn==CC_ASYM_TV_STATUS){
                if(external_buttons&VPAD_BUTTON_LEFT)dirty|=ui_asym_status_nav(-1);
                else if(external_buttons&VPAD_BUTTON_RIGHT)dirty|=ui_asym_status_nav(1);
                if(ir.visible&&ir.clicked&&!ir.grab_block)dirty|=ui_asym_status_touch(ir.x,ir.y);
            }
            // Never deliver a contact that began on the read-only screen to
            // a primary modal or newly mirrored screen.
            asym_external_fence=external_held;
            external_buttons=0;ir=(WiiPointerCursor){0};remote_drawer=(WiiDrawerContact){0};
            if(external_plus_channel>=0)external_plus_lost(external_plus_channel);
            wiimote_plus_held=wiimote_plus_pressed=wiimote_plus_released=wiimote_button_activity=false;
            external_action_channel=external_pointer_channel=-1;
            external_nunchuk_notch=external_lcd_request=false;
            for(unsigned ch=0;ch<4;++ch){
                external_note_held[ch]=external_slider_held[ch]=concentration_external_confirm[ch]=0;
                remote_plus_taps[ch].eligible=false;
            }
            ui_scroll_abort(2);
        }
        bool gamepad_action=false,remote_current=false,gamepad_focus_contact=false;
        uint32_t buttons=external_buttons,gamepad_stick=0;
#ifdef CREAM_PERF
        bool profile_modifier = (buttons & VPAD_BUTTON_B) != 0;
#endif
        int hit = UI_NONE;
        bool action_plus = false;
        const uint64_t scroll_now=OSTicksToMilliseconds(OSGetSystemTime());
        uint64_t controller_now=scroll_now;
        const bool pad_sample=VPADRead(VPAD_CHAN_0, &pad, 1, &error)>0 && error==VPAD_READ_SUCCESS;
        if(rest_lcd_owned)cc_pad_notice_suspend(&pad_notices[4]);
        else if(pad_sample){
            if(cc_pad_notice_seen(&pad_notices[4],CC_PAD_GAMEPAD,scroll_now)&&
                cc_pad_notice_battery(&pad_notices[4],cc_gamepad_battery(pad.battery),scroll_now))
                controller_notice_emit(4,CC_PAD_GAMEPAD,CC_PAD_NOTICE_LOW);
        }else if(error==VPAD_READ_INVALID_CONTROLLER)controller_notice_absent(4,scroll_now);
        if(controller_notice_dirty){dirty=true;controller_notice_dirty=false;}
        if(ui_update_sheet(&view)!=1)ui_update_notes_reset();
        if(pad_sample){gamepad_seen=scroll_now;gamepad_battery=cc_gamepad_battery(pad.battery);
            gamepad_visual_held=cc_visual_gamepad((pad.hold|pad.trigger)&~pad.release);
            gamepad_note_held=(pad.hold&~pad.release)&(VPAD_BUTTON_UP|VPAD_BUTTON_DOWN);
            gamepad_slider_held=(pad.hold&~pad.release)&(VPAD_BUTTON_LEFT|VPAD_BUTTON_RIGHT);}
        else if(!gamepad_seen||scroll_now-gamepad_seen>=REST_INPUT_STALE_MS)gamepad_note_held=gamepad_slider_held=gamepad_visual_held=0;
        dirty|=ui_asym_gamepad_seen(pad_sample||(gamepad_seen&&scroll_now>=gamepad_seen&&scroll_now-gamepad_seen<=2500));
        static bool asym_pad_touch_fence,asym_pad_down;
        if(pad_sample){
            const bool raw=pad.tpNormal.touched!=0;
            if(split_drawn==CC_ASYM_PAD_STATUS){
                if(raw&&!asym_pad_down&&graphics&&ui_touch_enabled()){
                    VPADTouchData point={0};
                    VPADGetTPCalibratedPointEx(VPAD_CHAN_0,VPAD_TP_854X480,&point,&pad.tpNormal);
                    dirty|=ui_asym_status_touch(point.x,point.y);
                }
                asym_pad_down=raw;
                if(raw)asym_pad_touch_fence=true;
            }else if(!raw){asym_pad_down=false;asym_pad_touch_fence=false;}
            if(split_drawn==CC_ASYM_PAD_STATUS||asym_pad_touch_fence){
                pad.tpNormal.touched=0;
                touched=touch_started_in_saves=long_touch=false;
                touch_fx_suspend(&view.touch_fx);ui_scroll_abort(1);
            }
        }

        /* Wizard and terminal updater intercept the normal controller-selection
           block; still update physical display source before they can return. */
        if(view.setup.active||update_ready_fence()||view.update_layer){
            if(pad_sample&&(pad.trigger||pad.tpNormal.touched||(view.setup.active&&
                (pad.leftStick.x>.58f||pad.leftStick.x<-.58f||pad.leftStick.y>.58f||pad.leftStick.y<-.58f))))controller_select(CC_PAD_GAMEPAD,-1);
            else if(ir.clicked&&external_pointer_channel>=0)controller_select(CC_PAD_REMOTE,external_pointer_channel);
            else if(external_action_channel>=0)controller_select(external_battery[external_action_channel].kind,external_action_channel);
            const bool remote=active_controller_kind==CC_PAD_REMOTE;
            const bool extended=remote&&active_controller_channel>=0&&active_controller_channel<4&&nunchuk_present[active_controller_channel];
            if(view.controller_kind!=active_controller_kind||view.wiimote_control!=remote||view.nunchuk_control!=extended||view.gamepad_control!=(active_controller_kind==CC_PAD_GAMEPAD))dirty=true;
            view.controller_kind=active_controller_kind;
            view.wiimote_control=remote;view.nunchuk_control=extended;view.gamepad_control=active_controller_kind==CC_PAD_GAMEPAD;
        }
        if(!gamepad_note_held)gamepad_notes_hold_fenced=false;
        else if(view.update_notes_full)gamepad_notes_hold_fenced=true;
#include "setup_input.inc"
#include "update_startup_input.inc"
        if(!update_ready_fence())update_ready_presented=false;
        if(update_ready_fence()){
            /* Intercept input BEFORE the notch, notifications, rest mode, rail,
               swipe recognizer and global shortcuts. Background work still ticks. */
            const bool down=pad_sample && pad.tpNormal.touched!=0;
            const bool first=!update_ready_presented;
            if(first){
                view.settings_open=true;view.settings_page=UI_UPDATE_PAGE;view.cache_page=0;
                view.queue_open=view.workspace_nav=view.resting=view.alerts_modal=false;
                view.update_notes_full=view.update_confirm=false;view.settings_notice[0]=0;
                ui_scroll_abort(1);ui_scroll_abort(2);touch_fx_suspend(&view.touch_fx);
                update_ready_presented=true;dirty=true;
            }
            int requested=UI_NONE;
            const uint32_t a=(pad_sample?pad.trigger:0)|(ir.visible?0u:external_buttons);
            if(!first && !update_exit_requested){
                if(a&VPAD_BUTTON_A)requested=UI_UPDATE_EXIT;
                else if((a&VPAD_BUTTON_X)&&update_restart_supported())requested=UI_UPDATE_RESTART;
                else if((a&VPAD_BUTTON_B)&&(update_is_recovery()||update_ready_available()))requested=update_is_recovery()?UI_UPDATE_CANCEL:UI_UPDATE_LATER;
                if(graphics && ir.visible && ir.clicked && !ir.grab_block){
                    const int point=ui_touch(ir.x,ir.y,&view);
                    if(point==UI_UPDATE_EXIT||point==UI_UPDATE_RESTART||point==UI_UPDATE_LATER||(point==UI_UPDATE_CANCEL&&update_is_recovery()))requested=point;
                }
                if(graphics && down && !update_ready_touch && ui_touch_enabled()){
                    VPADTouchData point={0};
                    VPADGetTPCalibratedPointEx(VPAD_CHAN_0,VPAD_TP_854X480,&point,&pad.tpNormal);
                    const int chosen=ui_touch(point.x,point.y,&view);
                    if(chosen==UI_UPDATE_EXIT||chosen==UI_UPDATE_RESTART||chosen==UI_UPDATE_LATER||(chosen==UI_UPDATE_CANCEL&&update_is_recovery()))requested=chosen;
                }
            }
            if(pad_sample)update_ready_touch=down;
            view.controller_pointer=ir;
            if(requested==UI_UPDATE_CANCEL&&update_is_recovery()){
                update_recovery_abort();update_ready_presented=false;dirty=true;audio_play(SOUND_BACK);
            }else if(requested==UI_UPDATE_LATER){
                dirty|=update_input(requested,0,&network,&ac,false);update_ready_presented=false;
            }else if(requested==UI_UPDATE_EXIT||requested==UI_UPDATE_RESTART){
                const bool busy=drive_view()->busy || lan_transfer_active() || send_queue_busy() ||
                    file_browser_view()->loading || saves_background_busy() || audio_picker_busy();
                dirty|=update_input(requested,0,&network,&ac,busy);
            }
            rest_abort_hold(&rest_hold);rest_abort_hold(&remote_rest_hold);audio_rest_fill(false);
            if(view.rest_progress||view.rest_arc_progress){view.rest_progress=view.rest_arc_progress=0;dirty=true;}
            /* The return action has fenced all further input. Leave the tick
             * immediately so the terminal screen is painted before any more
             * work or worker joins. */
            if(update_exit_requested)break;
            goto update_input_finished;
        }
        /* The raw action test owns input before ordinary shortcuts, without
           intercepting setup or the terminal update fence above. */
        {
            CcDiagnostics *d=&view.diagnostics;
            const bool page=view.settings_open&&!view.cache_page&&view.settings_page==UI_DIAGNOSTICS_PAGE;
            const bool clear=page&&!view.queue_open&&!view.offer_open&&!view.alerts_modal&&!view.alerts_motion_closing&&
                !view.update_layer&&!view.drop_plan&&!view.workspace_nav&&!view.now_playing&&!view.resting&&view.transfer.page==TRANSFER_NONE;
            if(!clear&&d->capture){d->capture=false;d->escape_since=0;dirty=true;}
            if(page){
                CcDiagPad pads[5]={0};
                pads[0]=cc_diag_pad(gamepad_battery,error==VPAD_READ_INVALID_CONTROLLER?0:gamepad_seen,scroll_now,gamepad_visual_held|(pad_sample&&pad.tpNormal.touched?CC_PAD_BIT(PAD_STYLUS):0),false);
                for(unsigned j=0;j<4;j++)pads[j+1]=cc_diag_pad(external_battery[j],external_seen[j],scroll_now,external_visual_held[j],nunchuk_present[j]);
                for(unsigned j=0;j<5;j++){
                    CcDiagPad *p=&d->pads[j],q=pads[j];
                    if(p->live!=q.live||p->nunchuk!=q.nunchuk||p->buttons!=q.buttons||p->battery.kind!=q.battery.kind||
                       p->battery.level!=q.battery.level||p->battery.max!=q.battery.max||p->battery.valid!=q.battery.valid||p->battery.charging!=q.battery.charging){*p=q;dirty=true;}
                }
                CcDiagPerformance perf=cc_runtime_performance();
                if(memcmp(&d->perf,&perf,sizeof(perf))){d->perf=perf;dirty=true;}
                if(d->drive_result!=drive_diagnostic_state()){d->drive_result=drive_diagnostic_state();dirty=true;}
            }
            static bool capture_touch,capture_drain;
            bool b=false;
            for(unsigned j=0;j<5;j++)b|=(d->pads[j].buttons&CC_PAD_BIT(PAD_B))!=0;
            if(!page)capture_drain=false;
            if(clear&&(d->capture||capture_drain)){
                capture_drain=b&&!d->capture;
                bool back=false;
                if(d->capture){
                    if(b){if(!d->escape_since)d->escape_since=scroll_now;back=scroll_now-d->escape_since>=1000;}
                    else d->escape_since=0;
                    if(graphics&&ir.visible&&ir.clicked&&!ir.grab_block&&ui_touch(ir.x,ir.y,&view)==UI_BACK)back=true;
                    if(graphics&&pad_sample&&pad.tpNormal.touched&&!capture_touch&&ui_touch_enabled()){
                        VPADTouchData point={0};VPADGetTPCalibratedPointEx(VPAD_CHAN_0,VPAD_TP_854X480,&point,&pad.tpNormal);
                        if(ui_touch(point.x,point.y,&view)==UI_BACK)back=true;
                    }
                    if(back){d->capture=false;capture_drain=true;d->escape_since=0;dirty=true;}
                }
                if(pad_sample)capture_touch=pad.tpNormal.touched!=0;
                view.controller_pointer=ir;
                rest_abort_hold(&rest_hold);rest_abort_hold(&remote_rest_hold);audio_rest_fill(false);
                controller_rumble_tick(scroll_now);hit=UI_NONE;buttons=0;goto update_input_finished;
            }
            capture_touch=pad_sample&&pad.tpNormal.touched;
        }
        const uint32_t scroll_nav=VPAD_BUTTON_UP|VPAD_BUTTON_DOWN|VPAD_BUTTON_LEFT|VPAD_BUTTON_RIGHT|
            VPAD_BUTTON_L|VPAD_BUTTON_R|VPAD_BUTTON_B|VPAD_BUTTON_A|VPAD_BUTTON_ZL|VPAD_BUTTON_ZR;
        uint32_t sc_keys=(pad_sample?pad.trigger:0)|(ir.visible?(external_buttons&~VPAD_BUTTON_A):external_buttons);
        if(ui_drawer_frame(&view,scroll_now))dirty=true;
        if(ui_scroll_frame(&view,scroll_now,(sc_keys&scroll_nav)!=0 &&
             !(ui_drawer_enabled() && (sc_keys&VPAD_BUTTON_ZL))))dirty=true;
        if(pad_sample) {
#ifdef CREAM_PERF
            profile_modifier |= (pad.hold & VPAD_BUTTON_B) != 0;
#endif
            action_plus = (pad.hold & VPAD_BUTTON_ZL) != 0;
            last_vpad_read=OSGetSystemTime();
            gamepad_seen=OSTicksToMilliseconds(last_vpad_read);gamepad_battery=cc_gamepad_battery(pad.battery);
            vpad_plus_held=(pad.hold & VPAD_BUTTON_PLUS)!=0;
            touch_rest_held=false;
            gamepad_stick=stick_navigation(pad.leftStick.x,pad.leftStick.y,&previous_vpad_stick);
            buttons|=pad.trigger|gamepad_stick;
            const uint32_t aroma_combo = VPAD_BUTTON_L | VPAD_BUTTON_DOWN | VPAD_BUTTON_MINUS;
            OSTime input_now = OSGetSystemTime();
            const uint32_t arrows=VPAD_BUTTON_UP|VPAD_BUTTON_DOWN|VPAD_BUTTON_LEFT|VPAD_BUTTON_RIGHT;
            uint32_t held=(pad.hold&~pad.release)&arrows;
            if(!held)held=previous_vpad_stick&arrows;
            buttons|=nav_repeat(&gamepad_nav_repeat,held,buttons&arrows,
                OSTicksToMilliseconds(input_now),nav_repeat_allowed(&view)&&!gamepad_notes_hold_fenced);
            /* Stick edges and held-D-pad repeats are synthesized after sc_keys.
             * Transfer focus from the actual scrolled viewport before stepping. */
            if((buttons&arrows)&&!(sc_keys&scroll_nav)&&ui_scroll_frame(&view,scroll_now,true))dirty=true;
            if ((pad.hold & aroma_combo) == aroma_combo){buttons &= ~aroma_combo;gamepad_note_held=0;}
            unsigned focus_pad=(concentration_pad.active||(pad.trigger&VPAD_BUTTON_A))?concentration_poll(&view,&concentration_pad,concentration_target(&view,0,true),
                (pad.trigger&VPAD_BUTTON_A)!=0,(pad.hold&VPAD_BUTTON_A)!=0,
                (pad.hold&VPAD_BUTTON_B)!=0||(buttons&arrows)!=0||pad.tpNormal.touched!=0,-1,-1,scroll_now,&dirty):CC_FOCUS_IGNORE;
            if(focus_pad!=CC_FOCUS_IGNORE){
                gamepad_focus_contact=true;
                buttons&=~VPAD_BUTTON_A;if(focus_pad==CC_FOCUS_SHORT)buttons|=VPAD_BUTTON_A;
                a_pending=gallery_a_pending=false;
            }
            if(focus_pad==CC_FOCUS_IGNORE && !view.now_playing && !view.concentration.target.kind){
            bool can_hold = !view.resting && view.saved && !view.workspace_nav && !view.save_panel && !view.account_panel && !view.queue_open && !view.settings_open &&
                            !view.save_search && !view.multi && view.transfer.page == TRANSFER_NONE;
            if (can_hold && (pad.trigger & VPAD_BUTTON_A)) {
                a_pending = true;
                a_long = false;
                a_begin = OSGetSystemTime();
                buttons &= ~VPAD_BUTTON_A;
            }
            if (a_pending) {
                if (!(pad.hold & VPAD_BUTTON_A)) {
                    a_pending = false;
                    if (!a_long && can_hold) buttons |= VPAD_BUTTON_A;
                } else if (can_hold && OSGetSystemTime() - a_begin >= (OSTime)OSMillisecondsToTicks(525)) {
                    size_t count = view.save_detail ? saves_profile_count() : saves_game_count();
                    if (count) {
                        a_long = true;
                        start_multi(view.save_detail ? view.profile_selected : view.game_selected);
                        dirty = true;
                    }
                }
            }
            if(gallery_can_hold() && (pad.trigger&VPAD_BUTTON_A) &&
               gallery_hold_token(&gallery_a,media_selected())) {
                gallery_a_pending=true;gallery_a_long=false;gallery_a_started=OSGetSystemTime();
                buttons&=~VPAD_BUTTON_A;
            }
            if(gallery_a_pending) {
                buttons&=~VPAD_BUTTON_A;
                bool valid=gallery_hold_valid(&gallery_a,media_selected());
                if(!(pad.hold&VPAD_BUTTON_A)) {
                    gallery_a_pending=false;
                    if(valid && !gallery_a_long)buttons|=VPAD_BUTTON_A;
                } else if(!gallery_a_long && valid && OSGetSystemTime()-gallery_a_started>=OSMillisecondsToTicks(525)) {
                    gallery_a_long=gallery_start_multi(&gallery_a);dirty|=gallery_a_long;
                } else if(!gallery_a_long && !valid) {
                    /* Consume eventual release after a selection/modal change. */
                    gallery_a_long=true;
                }
            }
            }
            const bool touch_enabled=graphics && ui_touch_enabled();
            const bool raw_touch=graphics && view.rest_display.phase==REST_DISPLAY_LIVE && pad.tpNormal.touched!=0;
            VPADTouchData touch={0};
            if(raw_touch && touch_enabled)
                VPADGetTPCalibratedPointEx(VPAD_CHAN_0, VPAD_TP_854X480, &touch, &pad.tpNormal);
            const bool touch_active=touch_fx_poll(&view.touch_fx,touch_enabled,raw_touch,touch.x,touch.y,
                                                OSTicksToMilliseconds(input_now));
            /* The visible toast and player own DOWN through UP before a
             * Settings slider, Cloud scroll or drawer may claim this tap. */
            static NpContact np_pad_contact;
            bool np_pad_activate=false;
            const bool np_pad_owns=np_contact(&np_pad_contact,touch_active&&!touched,raw_touch,
                touch_active&&(view.now_playing||ui_now_playing_toast_at(&view,touch.x,touch.y)),&np_pad_activate);
            if(np_pad_owns){
                if(touch_active){last_touch_x=touch.x;last_touch_y=touch.y;}
                hit=np_pad_activate?ui_touch(touch.x,touch.y,&view):UI_NONE;
                fresh_touch=np_pad_activate;touched=touch_active;touch_started_in_saves=false;touch_rest_held=false;long_touch=true;
                concentration_touch=(CcFocusHold){0};focus_touch_click=(CcFocusClick){0};
                ui_scroll_abort(1);(void)ui_drawer_pointer(&view,1,false,false,true,0,0,scroll_now);
                buttons&=~VPAD_BUTTON_A;
            }else{
            const bool slider_touch=audio_slider_contact(&view,0,touch_active&&!touched,touch_active,
                !touch_enabled||(raw_touch&&!touch_active),touch.x,touch.y,OSTicksToMilliseconds(input_now),&dirty);
            const bool drawer_contact=!slider_touch&&ui_drawer_pointer(&view,1,touch_active&&!touched,touch_active,
                !touch_enabled||(raw_touch&&!touch_active),touch.x,touch.y,OSTicksToMilliseconds(input_now));
            if(slider_touch){touched=touch_active;touch_started_in_saves=false;touch_rest_held=false;fresh_touch=touch_active;hit=UI_NONE;long_touch=true;ui_scroll_abort(1);}
            else if(drawer_contact){touched=touch_active;touch_started_in_saves=false;fresh_touch=touch_active;ui_scroll_abort(1);if(!touch_active)dirty=true;}
            else {
            /* No deferred tap, hold or swipe can escape when touch is disabled. */
            if(!touch_enabled || (raw_touch && !touch_active)) {
                touched=touch_started_in_saves=false;
                long_touch=false;
            }
            static MediaHoldToken touch_gallery;
            static unsigned contact_sheet;
            static bool scroll_touch,notice_contact;static int notice_start;static uint64_t notice_id;
            bool scroll_owns=false;
            if(!touch_enabled || (raw_touch&&!touch_active)){ui_scroll_abort(1);scroll_touch=false;}
            const int focus_x=touch_active?touch.x:last_touch_x,focus_y=touch_active?touch.y:last_touch_y;
            const bool focus_modal=view.concentration.target.kind!=0;
            const bool initial=touch_active&&!touched;
            const int focus_initial_hit=initial?ui_touch(focus_x,focus_y,&view):UI_NONE;
            const bool pre_block=!touch_enabled||(raw_touch&&!touch_active)||ui_scroll_handle_at(&view,focus_x,focus_y);
            unsigned focus_touch=CC_FOCUS_IGNORE;
            if(initial)focus_touch=concentration_poll(&view,&concentration_touch,concentration_target(&view,focus_initial_hit,false),true,true,pre_block,focus_x,focus_y,scroll_now,&dirty);
            if(!view.now_playing&&!view.concentration.target.kind&&initial&&focus_initial_hit!=UI_NOW_OPEN)
                scroll_touch=ui_scroll_begin(&view,1,touch.x,touch.y,OSTicksToMilliseconds(input_now));
            if(scroll_touch&&touch_active)scroll_owns=ui_scroll_drag(1,touch.x,touch.y,OSTicksToMilliseconds(input_now));
            if(scroll_owns)long_touch=true;
            const bool focus_block=pre_block||scroll_owns;
            if(!initial&&concentration_touch.active)focus_touch=concentration_poll(&view,&concentration_touch,
                (CcFocusTarget){0},false,touch_active,focus_block,focus_x,focus_y,scroll_now,&dirty);
            const bool focus_contact=focus_modal||focus_touch_click.active||focus_touch!=CC_FOCUS_IGNORE;
            if(focus_contact){
                if(touch_active){last_touch_x=focus_x;last_touch_y=focus_y;fresh_touch|=!touched;}
                if(!touch_active&&scroll_touch){(void)ui_scroll_release(1,scroll_now,ui_notice_reduced_motion());scroll_touch=false;}
                if(focus_touch==CC_FOCUS_SHORT)hit=concentration_touch.target.short_hit;
                else if(focus_touch==CC_FOCUS_IGNORE)
                    hit=concentration_click(&focus_touch_click,&view,touch_active&&!touched,touch_active,focus_block,focus_x,focus_y);
                else hit=UI_NONE;
                touch_started_in_saves=false;long_touch=true;touched=touch_active;touch_rest_held=false;
                notice_contact=false;
            }else{
            if(touch_active) {
                last_touch_x=touch.x;
                last_touch_y=touch.y;
                int rest_touch=scroll_owns?UI_NONE:ui_touch(last_touch_x,last_touch_y,&view);
                touch_rest_held=!scroll_touch && (rest_touch==UI_REST_HOLD || rest_touch==UI_REST_RESUME);
                if (!touched) {
                    fresh_touch = true;
                    contact_sheet=ui_update_sheet(&view);
                    notice_contact=view.alerts_modal&&!view.offer_open;notice_start=rest_touch;notice_id=notice_contact?inbox_hit_id(rest_touch):0;
                    /* Distinct tactile response, respecting the global vibration level.
                     * A disabled touch never reaches this branch. No repeated rumble during a hold. */
                    unsigned haptic=ui_touch_vibration();
                    if(haptic && ProcUIInForeground()){
                        uint8_t pattern[15]={0};
                        const unsigned pulses=(haptic*8+99)/100;
                        for(unsigned j=0;j<pulses;++j)pattern[0]|=0x80u>>j;
                        VPADControlMotor(VPAD_CHAN_0,pattern,8);
                    }
                    /* Touch switches back to content/control focus immediately. */
                    if(view.workspace_nav&&!ui_drawer_enabled()){view.workspace_nav=false;dirty=true;}
                    buttons &= ~VPAD_BUTTON_ZL;
                    /* Cup and on-screen + own the full contact; moving off
                     * cancels the hold, never turns into a page tap or swipe. */
                    touch_started_in_saves = !view.now_playing && rest_touch!=UI_NOW_OPEN && !touch_rest_held && !view.resting && (view.saved || view.issues_open || view.gallery || view.queue_open || view.settings_open || view.cloud || view.sent_open || view.files_open);
                    if(view.resting && view.queue_open && !touch_rest_held)touch_started_in_saves=true;
                    touch_begin = OSGetSystemTime();
                    long_touch = false;
                    touch_x = last_touch_x;
                    touch_y = last_touch_y;
                    touch_issue_serial=0;
                    if((view.queue_open && view.dock_tab==DOCK_ALERTS) || view.issues_open) {
                        int issue_hit=ui_touch(touch_x,touch_y,&view);
                        const TransferIssue *issue=issue_hit>=0?issue_at((size_t)issue_hit):NULL;
                        if(issue)touch_issue_serial=issue->serial;
                    }
                    touch_gallery=(MediaHoldToken){0};
                    if(gallery_can_hold()) {
                        int initial=ui_touch(touch_x,touch_y,&view);
                        if(initial>=0)gallery_hold_token(&touch_gallery,(size_t)initial);
                    }
                    if (!notice_contact && !touch_started_in_saves && !scroll_touch) hit = ui_touch(touch_x, touch_y, &view);
                } else if(!notice_contact && !long_touch && touch_gallery.path[0] && gallery_can_hold() &&
                           abs(last_touch_x-touch_x)<24 && abs(last_touch_y-touch_y)<24 &&
                           OSGetSystemTime()-touch_begin>=OSMillisecondsToTicks(525)) {
                    const int row=ui_touch(touch_x,touch_y,&view);
                    if(row>=0 && (size_t)row==touch_gallery.index && gallery_start_multi(&touch_gallery))dirty=true;
                    long_touch=true;
                } else if(!notice_contact && !long_touch && touch_issue_serial && !view.issue_actions &&
                           ((view.queue_open && view.dock_tab==DOCK_ALERTS) || view.issues_open) &&
                           abs(last_touch_x-touch_x)<22 && abs(last_touch_y-touch_y)<22 &&
                           OSGetSystemTime()-touch_begin>=OSMillisecondsToTicks(525)) {
                    int row=ui_touch(touch_x,touch_y,&view);
                    if(row>=0 && issue_open_actions((size_t)row,touch_issue_serial)){long_touch=true;dirty=true;}
                } else if (!notice_contact && !long_touch && !view.resting && view.saved && !view.queue_open && !view.settings_open &&
                           !view.save_search && !view.multi && view.transfer.page == TRANSFER_NONE &&
                           abs(last_touch_x - touch_x) < 24 && abs(last_touch_y - touch_y) < 24 &&
                           OSGetSystemTime() - touch_begin >= (OSTime)OSMillisecondsToTicks(525)) {
                    int card_hit = ui_touch(touch_x, touch_y, &view);
                    if (card_hit >= 0) {
                        if (view.save_detail) view.profile_selected = (size_t)card_hit;
                        else view.game_selected = (size_t)card_hit;
                        start_multi((size_t)card_hit);
                        long_touch = true;
                        dirty = true;
                    }
                }
            } else if(touched && (contact_sheet||ui_update_sheet(&view))) {
                /* Neither a press that opened the sheet nor a finger held while
                   B closed it may click a newly exposed action on release. */
                const bool drag=scroll_touch&&ui_scroll_release(1,OSTicksToMilliseconds(input_now),ui_notice_reduced_motion());
                int end=ui_touch(last_touch_x,last_touch_y,&view);
                hit=!drag&&!long_touch&&contact_sheet==ui_update_sheet(&view)&&notice_start==end&&
                    abs(last_touch_x-touch_x)<12&&abs(last_touch_y-touch_y)<12?end:UI_NONE;
                contact_sheet=0;scroll_touch=notice_contact=false;
            } else if(touched && notice_contact) {
                bool drag=scroll_touch&&ui_scroll_release(1,OSTicksToMilliseconds(input_now),ui_notice_reduced_motion());
                if(!drag&&!long_touch&&view.alerts_modal&&!view.offer_open&&abs(last_touch_x-touch_x)<12&&abs(last_touch_y-touch_y)<12)
                    hit=inbox_safe_release(notice_start,notice_id,ui_touch(last_touch_x,last_touch_y,&view));
                else hit=UI_NONE;
                notice_contact=scroll_touch=false;
            } else if(touched && scroll_touch && ui_scroll_release(1,OSTicksToMilliseconds(input_now),ui_notice_reduced_motion())){
                hit=UI_NONE;scroll_touch=false;
            } else if(touched && scroll_touch && !long_touch && abs(last_touch_x-touch_x)<12 && abs(last_touch_y-touch_y)<12){
                hit=ui_touch(last_touch_x,last_touch_y,&view);scroll_touch=false;
            } else if(touched && scroll_touch && ui_saved_grid_active(&view) && !view.queue_open && !view.settings_open && !view.save_panel) {
                /* Neither a tap nor a horizontal drag: don't open a card on a vertical gesture. */
                hit=UI_NONE;scroll_touch=false;
            } else if (graphics && touched && !long_touch && (!view.resting || view.queue_open) && touch_started_in_saves && (view.saved || view.issues_open || view.gallery || view.queue_open || view.settings_open || view.cloud || view.sent_open || view.files_open)) {
                int dx = last_touch_x - touch_x;
                int dy = last_touch_y - touch_y;
                const SwipeMove sw=swipe_move(dx,dy);
                const MediaItem *swipe_item=view.gallery && view.media_detail?media_item(media_selected()):NULL;
                const bool capture_swipe=swipe_item && !media_playable(swipe_item->name) && (swipe_item->capture || swipe_item->screen!=MEDIA_SCREEN_NONE || swipe_item->drc_path[0]);
                const bool media_swipe=view.gallery && !view.resting && !view.queue_open &&
                    !view.settings_open && !view.offer_open && !view.delete_dialog &&
                    !view.media_info && view.transfer.page==TRANSFER_NONE &&
                    touch_x>=(capture_swipe?0:view.media_detail || view.received_images?80:164) &&
                    touch_y>=(capture_swipe?(view.gallery_full?49:109):view.gallery_full?98:view.media_detail?109:158) &&
                    touch_y<=(capture_swipe?(view.gallery_full?415:366):view.gallery_full?415:view.media_detail?366:402);
                const int start_hit=media_swipe?ui_touch(touch_x,touch_y,&view):UI_NONE;
                const bool playback_control=start_hit==UI_VIDEO_PLAY || start_hit==UI_VIDEO_BACK ||
                    start_hit==UI_VIDEO_FORWARD || start_hit==UI_VIDEO_RESUME || start_hit==UI_VIDEO_RESTART ||
                    start_hit==UI_MEDIA_FULL || start_hit==UI_GALLERY_PAIR;
                const bool demo_rows=view.settings_open&&view.settings_page==UI_NOTCH_PREVIEW_PAGE&&view.notch_preview_level;
                if(sw.dy&&(view.queue_open||demo_rows)&&!view.offer_open&&!view.dock_close_confirm&&touch_y>=104&&touch_y<409&&touch_x>=36&&touch_x<=823
                   &&(!view.queue_open||view.dock_tab!=DOCK_ALERTS)){
                    unsigned tab=demo_rows?view.notch_preview_tab:view.dock_tab;
                    size_t *cursor=tab==DOCK_LINKS?(demo_rows?&view.notch_preview_peer:&view.dock_peer):(demo_rows?&view.notch_preview_transfer:&view.dock_transfer);
                    size_t count=tab==DOCK_LINKS?(demo_rows?ui_notch_preview_peer_count(&view):view.connection_count):(demo_rows?ui_notch_preview_transfer_count(&view):ui_dock_transfer_count(&view));
                    *cursor=swipe_advance(*cursor,count,sw.dy,sw.steps);
                    view.dock_transfer_focus=view.notch_preview_focus=view.dock_link_focus=-1;
                    hit=UI_NONE;dirty=true;
                }else if(media_swipe && !playback_control && (sw.dx || (sw.dy && !view.media_detail))) {
                    size_t count=media_count(),selected=media_selected();
                    const int direction=sw.dx?sw.dx:sw.dy;
                    const size_t step=view.media_detail?1:sw.steps*(sw.dy?3u:1u);
                    const size_t next=swipe_advance(selected,count,direction,step);
                    if(next!=selected) {
                        media_select(next);
                        view.media_delete[0]=0;
                        view.gallery_controls_until=(uint64_t)(OSGetSystemTime()+OSMillisecondsToTicks(1500));
                        audio_play(SOUND_MOVE);
                        dirty=true;
                    }
                    hit=UI_NONE;
                } else if ((view.sent_open && !view.queue_open) && !view.queue_detail &&
                    touch_y >= 150 && touch_y < 386 && abs(dy) >= 36 && abs(dy) > abs(dx)) {
                    size_t count = queue_view.count + ui_queue_live_rows(&view);
                    size_t steps = 1 + (size_t)(abs(dy) - 36) / 59;
                    if (dy > 0) view.queue_cursor = steps > view.queue_cursor ? 0 : view.queue_cursor - steps;
                    else if (count) {
                        size_t next = view.queue_cursor + steps;
                        view.queue_cursor = next < count ? next : count - 1;
                    }
                    dirty = true;
                } else if(view.settings_open && !view.settings_page && !view.cache_page && !view.queue_open &&
                          touch_x>=167 && touch_y>=142 && touch_y<430 && sw.dy) {
                    ui_settings_scroll(&view,sw.dy);dirty=true;hit=UI_NONE;
                } else if(view.settings_open && view.settings_page==UI_SAVE_LAYOUT_PAGE && !view.queue_open &&
                          touch_x>=(ui_drawer_enabled()?48:168) && touch_y>=140 && touch_y<401 && abs(dx)>42 && abs(dx)>abs(dy))
                    hit=dx<0?UI_NEXT:UI_PREVIOUS;
                else if ((view.cloud || view.queue_open || view.settings_open || view.files_open) && abs(dy)>=36 && abs(dy)>abs(dx))
                    buttons |= dy<0 ? VPAD_BUTTON_DOWN : VPAD_BUTTON_UP;
                else if (view.saved && view.save_panel && !view.queue_open && touch_y >= 118 && touch_y <= 436 &&
                         abs(dx) > 42 && abs(dx) > abs(dy)) hit = dx<0?UI_SAVE_LAYER:UI_SAVE_LAYER_PREVIOUS;
                else if (view.saved && !view.queue_open && !view.save_search && !view.settings_open &&
                         !view.offer_open && !view.delete_dialog && view.transfer.page == TRANSFER_NONE &&
                         touch_x>=169 && touch_y>=139 && touch_y<=395 && sw.dx) {
                    if(ui_saved_grid_active(&view))hit=sw.dx>0?UI_NEXT:UI_PREVIOUS;
                    else if(!view.save_detail && !view.save_accounts && !view.account_games && !view.multi &&
                            !view.save_panel && !view.account_panel) {
                        const size_t old=view.game_selected;
                        view.game_selected=swipe_advance(old,saves_game_count(),sw.dx,sw.steps);
                        view.save_control=0;
                        if(old!=view.game_selected){dirty=true;audio_scroll_step(true,sw.dx>0?1:-1);}
                    } else hit=sw.dx>0?UI_NEXT:UI_PREVIOUS;
                }
                else if (dx > -28 && dx < 28 && dy > -28 && dy < 28)
                    hit = ui_touch(touch_x, touch_y, &view);
            }
            }
            if(!touch_active)scroll_touch=false;
            touched=touch_active;
            }
            } /* non-overlay touch */
        } else if(OSGetSystemTime()-last_vpad_read>=OSMillisecondsToTicks(REST_INPUT_STALE_MS)) {
            concentration_pad=(CcFocusHold){0};concentration_touch=(CcFocusHold){0};focus_touch_click=(CcFocusClick){0};
            gallery_a_pending=gallery_a_long=false;
            vpad_plus_held=touch_rest_held=false;
            if(ui_drawer_pointer(&view,1,false,false,true,0,0,scroll_now))dirty=true;
            if(view.touch_fx.raw){ui_scroll_abort(1);touch_fx_suspend(&view.touch_fx);touched=touch_started_in_saves=false;}
        }
        const bool gamepad_touch_hit=hit!=UI_NONE;
        const bool gamepad_a=pad_sample && (pad.trigger&VPAD_BUTTON_A)!=0;
        const uint32_t lcd_chord=VPAD_BUTTON_STICK_L|VPAD_BUTTON_STICK_R;
        const bool gamepad_chord=rest_lcd_chord_edge(pad_sample,!!(pad.hold&VPAD_BUTTON_STICK_L),!!(pad.hold&VPAD_BUTTON_STICK_R),&rest_lcd_chord_latched);
        const bool gamepad_plus=pad_sample && (pad.trigger&VPAD_BUTTON_PLUS)!=0;
        const bool gamepad_plus_release=pad_sample && (pad.release&VPAD_BUTTON_PLUS)!=0;
        gamepad_action=gamepad_focus_contact || gamepad_touch_hit || fresh_touch || gamepad_stick ||
            (pad_sample && (pad.trigger || (pad.hold&(VPAD_BUTTON_UP|VPAD_BUTTON_DOWN|VPAD_BUTTON_LEFT|VPAD_BUTTON_RIGHT|VPAD_BUTTON_PLUS)) ||
              (view.rest_display.phase==REST_DISPLAY_LIVE && pad.tpNormal.touched)));
        const bool ir_moved=ir.visible && (!view.controller_pointer.visible ||
            abs(ir.x-view.controller_pointer.x)>2 || abs(ir.y-view.controller_pointer.y)>2);
        controller_now=OSTicksToMilliseconds(OSGetSystemTime());
        static uint64_t last_explicit_input;
        const bool gamepad_live=gamepad_seen && controller_now>=gamepad_seen && controller_now-gamepad_seen<=2500;
        if(!view.sensor_bar_auto){
            sensor_auto.attempted=false;sensor_poll_at=0;
            if(view.sensor_bar_status!=REST_SENSOR_DISABLED){view.sensor_bar_status=REST_SENSOR_DISABLED;dirty=true;}
        }else if(!sensor_poll_at || controller_now<sensor_poll_at || controller_now-sensor_poll_at>=750u){
            sensor_poll_at=controller_now;
            const bool remote=controller_preview_remote(controller_now)>=0;
            unsigned status=view.sensor_bar_status;
            if(!gamepad_live||!remote)status=REST_SENSOR_WAITING;
            if(rest_sensor_should_enable(&sensor_auto,true,gamepad_live,remote))
                status=VPADSetSensorBar(VPAD_CHAN_0,TRUE)==0?REST_SENSOR_REQUESTED:REST_SENSOR_FAILED;
            if(status!=view.sensor_bar_status){view.sensor_bar_status=status;dirty=true;}
        }
        const bool active_external_live=active_controller_channel>=0 && active_controller_channel<4 &&
            external_seen[active_controller_channel] && controller_now>=external_seen[active_controller_channel] &&
            controller_now-external_seen[active_controller_channel]<=2500;
        if(gamepad_action){controller_select(CC_PAD_GAMEPAD,-1);last_explicit_input=controller_now;}
        else if(ir.clicked && external_pointer_channel>=0){
            controller_select(CC_PAD_REMOTE,external_pointer_channel);last_explicit_input=controller_now;
        } else if(external_action_channel>=0){
            controller_select(external_battery[external_action_channel].kind,external_action_channel);
            last_explicit_input=controller_now;
        } else if(ir_moved && external_pointer_channel>=0 &&
                  controller_now-last_explicit_input>=150)controller_select(CC_PAD_REMOTE,external_pointer_channel);
        else if((active_controller_kind==CC_PAD_GAMEPAD && !gamepad_live && gamepad_seen) ||
                (active_controller_kind!=CC_PAD_GAMEPAD && !active_external_live)){
            controller_select(gamepad_live?CC_PAD_GAMEPAD:CC_PAD_UNKNOWN,-1);
        }
        audio_remote_preview_channel(view.settings_open && !view.cache_page && view.settings_page==2?controller_preview_remote(controller_now):-1);
        const bool gamepad_current=active_controller_kind==CC_PAD_GAMEPAD;
        remote_current=active_controller_kind==CC_PAD_REMOTE;
        if(view.gamepad_control!=gamepad_current || view.wiimote_control!=remote_current)dirty=true;
        view.gamepad_control=gamepad_current;view.wiimote_control=remote_current;
        const bool nunchuk_current=remote_current&&active_controller_channel>=0&&active_controller_channel<4&&nunchuk_present[active_controller_channel];
        if(view.nunchuk_control!=nunchuk_current){view.nunchuk_control=nunchuk_current;dirty=true;}
        controller_rumble_tick(controller_now);
        CcBattery reading=gamepad_current?gamepad_battery:
            active_controller_channel>=0?external_battery[active_controller_channel]:(CcBattery){CC_PAD_UNKNOWN,0,0,false,false};
        const uint64_t seen=gamepad_current?gamepad_seen:
            active_controller_channel>=0?external_seen[active_controller_channel]:0;
        if(!seen || controller_now<seen || controller_now-seen>2500)reading.valid=false;
        if(!reading.valid)reading.charging=false;
        if(view.controller_kind!=active_controller_kind || view.controller_battery!=reading.level ||
            view.controller_battery_max!=reading.max || view.controller_battery_valid!=reading.valid ||
            view.controller_charging!=reading.charging) {
            if(view.resting)dirty=true;
            view.controller_kind=active_controller_kind;view.controller_battery=reading.level;
            view.controller_battery_max=reading.max;view.controller_battery_valid=reading.valid;
            view.controller_charging=reading.valid && reading.charging;
        }
        static uint64_t clock_poll;
        if(controller_now>=clock_poll){
            clock_poll=controller_now+1000;
            OSCalendarTime calendar={0};
            OSTicksToCalendarTime(OSGetTime(),&calendar);
            bool valid=calendar.tm_hour>=0 && calendar.tm_hour<24 && calendar.tm_min>=0 && calendar.tm_min<60;
            if(view.clock_valid!=valid || (valid && (view.clock_hour!=(unsigned)calendar.tm_hour ||
               view.clock_minute!=(unsigned)calendar.tm_min))){
                view.clock_valid=valid;view.clock_hour=valid?(unsigned)calendar.tm_hour:0;
                view.clock_minute=valid?(unsigned)calendar.tm_min:0;dirty=true;
            }
        }
        static unsigned ir_issue_serial;
        static int ir_issue_row;
        static uint64_t ir_issue_started;
        static MediaHoldToken ir_gallery;
        static uint64_t ir_gallery_started;
        static int ir_gallery_x,ir_gallery_y;
        static bool ir_scroll,ir_defer,ir_grip,ir_rail_grip;
        static int ir_start_x,ir_start_y,ir_start_target;static uint64_t ir_notice_id;static bool ir_notice;
        static NpContact np_remote_contact;
        bool np_remote_activate=false;
        const bool np_remote_owns=np_contact(&np_remote_contact,!gamepad_action&&ir.visible&&ir.clicked,
            ir.held||ir.grab_block||ir.grabbing,view.now_playing||ui_now_playing_toast_at(&view,ir.x,ir.y),&np_remote_activate);
        bool ir_drawer_grip=false;
        if(np_remote_owns){
            /* Latch the actual rendered tile before the pre-existing scroll,
             * drawer, or account/setting touch paths. Release never retargets
             * if the toast moved or the compact modal closed meanwhile. */
            if(!gamepad_action){hit=np_remote_activate?ui_touch(ir.x,ir.y,&view):UI_NONE;buttons&=~VPAD_BUTTON_A;}
            ir.clicked=np_remote_activate&&!gamepad_action; /* modal seek/volume need this edge */
            ir.grabbing=false;ir_hold_target=UI_NONE;ir_issue_serial=0;ir_gallery.path[0]=0;
            ir_scroll=ir_defer=ir_grip=ir_rail_grip=false;
            concentration_ir=(CcFocusHold){0};focus_ir_click=(CcFocusClick){0};
            ui_scroll_abort(2);(void)ui_drawer_pointer(&view,2,false,false,true,0,0,controller_now);
        }else{
        /* Capture from the first physical contact, not from the later
         * A+B packet (the pointer may already have moved past the tab).
         * An intermittent IR loss freezes at the last confirmed point; an
         * explicit release settles using that position, not a stale click. */
        if(remote_drawer.began&&!ir_grip&&!ir_rail_grip&&!gamepad_action)
            (void)ui_drawer_pointer(&view,2,true,true,false,remote_drawer.anchor_x,remote_drawer.anchor_y,controller_now);
        if(remote_drawer.released&&!gamepad_action)
            (void)ui_drawer_pointer(&view,2,false,true,false,remote_drawer.x,remote_drawer.y,controller_now);
        const bool drawer_owned=ui_drawer_pointer(&view,2,false,remote_drawer.down,
            gamepad_action||remote_drawer.cancelled||(!remote_drawer.down&&!remote_drawer.released),
            remote_drawer.x,remote_drawer.y,controller_now);
        const bool ir_drawer=drawer_owned||remote_drawer.consumed;
        ir_drawer_grip=drawer_owned&&remote_drawer.down&&ir.visible&&!gamepad_action;
        const bool slider_ir=audio_slider_contact(&view,1,ir.clicked&&!ir_drawer&&!gamepad_action,
            ir.held||ir.grabbing,!ir.visible||ir_drawer||gamepad_action,ir.x,ir.y,controller_now,&dirty);
        if(slider_ir){buttons&=~VPAD_BUTTON_A;ir.clicked=false;ir.grabbing=false;ir_defer=false;
            ir_hold_target=UI_NONE;ir_issue_serial=0;ir_gallery.path[0]=0;ui_scroll_abort(2);ir_scroll=ir_grip=ir_rail_grip=false;}
        if(ir_drawer){
            if(drawer_owned&&!remote_drawer.down)dirty=true;
            if(!gamepad_action)buttons&=~(VPAD_BUTTON_A|VPAD_BUTTON_B);
            ir.clicked=ir.held=ir.grabbing=false;ir.grab_block=true;
            ir_hold_target=UI_NONE;ir_issue_serial=0;ir_gallery.path[0]=0;ir_defer=false;
        }
        if(gamepad_action||!ir.visible||ir_drawer||slider_ir){
            if(ir_scroll)ui_scroll_abort(2);
            ir_scroll=ir_defer=ir_grip=false;
        }else if(ir.grab_block && !ir_rail_grip){
            if(ir.grabbing && !ir_grip){
                ir_scroll=!view.now_playing&&ui_touch(ir.x,ir.y,&view)!=UI_NOW_OPEN&&ui_scroll_begin(&view,2,ir.x,ir.y,controller_now);ir_grip=true;
            }
            if(ir.grabbing && ir_scroll){
                ui_scroll_lock_pointer(2,&ir.x,&ir.y);
                (void)ui_scroll_drag(2,ir.x,ir.y,controller_now);
            }else if(ir_scroll){(void)ui_scroll_release(2,controller_now,ui_notice_reduced_motion());ir_scroll=false;}
            ir_hold_target=UI_NONE;ir_issue_serial=0;ir_gallery.path[0]=0;ir_defer=false;
        }else if(ir_grip){
            if(ir_scroll)(void)ui_scroll_release(2,controller_now,ui_notice_reduced_motion());
            ir_scroll=ir_defer=ir_grip=false;
        }
        if(gamepad_action || !ir.visible || ir_drawer||slider_ir) {
            if(ir_rail_grip)ui_scroll_abort(2);
            ir_rail_grip=false;
        }else if(!ir_grip && ir.clicked && ir.held && ui_scroll_handle_at(&view,ir.x,ir.y)){
            ir_rail_grip=!view.now_playing&&ui_touch(ir.x,ir.y,&view)!=UI_NOW_OPEN&&ui_scroll_begin(&view,2,ir.x,ir.y,controller_now);
        }
        if(ir_rail_grip){
            buttons&=~(VPAD_BUTTON_A|VPAD_BUTTON_B);ir.clicked=false;ir_defer=false;
            ir_hold_target=UI_NONE;ir_issue_serial=0;ir_gallery.path[0]=0;
            /* A-first then B transfers into the physical A+B chord without
             * creating a second capture or release. A retired owner still
             * consumes this contact until the buttons are actually lifted. */
            if(ir.held || ir.grabbing){
                if(ui_scroll_lock_pointer(2,&ir.x,&ir.y))
                    (void)ui_scroll_drag(2,ir.x,ir.y,controller_now);
            }
            else {(void)ui_scroll_release(2,controller_now,ui_notice_reduced_motion());ir_rail_grip=false;}
        }
        const int remote_target=graphics && ir.visible && !gamepad_action && !ir.grab_block && !ir_rail_grip && !slider_ir &&
            (ir.clicked || ir.held || ir_hold_target>=0 || ir_issue_serial || ir_gallery.path[0] || concentration_ir.active || focus_ir_click.active)?
            ui_touch(ir.x,ir.y,&view):UI_NONE;
        if(!gamepad_action && ir.clicked && remote_target!=UI_NONE && remote_current){
            static const uint8_t tap[]={0xff};
            controller_rumble_pulse(tap,8,ui_touch_vibration());
        }
        /* Delay actual row activation for a real A hold, including rows that
           are not ordinarily inside a draggable region. Chords and rails
           permanently consume the captured contact, without emitting a tap. */
        const bool focus_ir_block=gamepad_action||!ir.visible||ir.grab_block||ir_drawer||ir_grip||ir_rail_grip||slider_ir;
        unsigned focus_ir=(concentration_ir.active||ir.clicked)?concentration_poll(&view,&concentration_ir,concentration_target(&view,remote_target,false),
            ir.clicked,ir.held||ir.clicked,focus_ir_block,ir.x,ir.y,controller_now,&dirty):CC_FOCUS_IGNORE;
        const bool focus_remote_modal=view.concentration.target.kind||focus_ir_click.active;
        if(focus_ir!=CC_FOCUS_IGNORE||focus_remote_modal){
            if(focus_ir==CC_FOCUS_SHORT)hit=concentration_ir.target.short_hit;
            else if(focus_ir==CC_FOCUS_IGNORE&&!gamepad_action){int clicked=concentration_click(&focus_ir_click,&view,ir.clicked,ir.held,focus_ir_block,ir.x,ir.y);
                if(clicked!=UI_NONE)hit=clicked;}
            if(!gamepad_action)buttons&=~VPAD_BUTTON_A;
            ir.clicked=false;ir_defer=false;ir_hold_target=UI_NONE;ir_issue_serial=0;ir_gallery.path[0]=0;
        }
        if(ir.visible&&!gamepad_action&&ir.clicked){
            ir_defer=false;
            ir_start_x=ir.x;ir_start_y=ir.y;ir_start_target=remote_target;
            ir_notice=view.alerts_modal&&!view.offer_open;ir_notice_id=ir_notice?inbox_hit_id(remote_target):0;
        }
        if(ir_defer&&!ir.held){
            if(abs(ir.x-ir_start_x)<24&&abs(ir.y-ir_start_y)<24){
                int end=ui_touch(ir.x,ir.y,&view);
                if(end==ir_start_target)hit=ir_notice?(view.alerts_modal?inbox_safe_release(ir_start_target,ir_notice_id,end):UI_NONE):end;
            }
            ir_defer=false;
        }
        const bool ir_hold_allowed=!view.now_playing && !view.resting && view.saved && !view.workspace_nav && !view.save_panel &&
            !view.account_panel && !view.save_accounts && !view.account_games && !view.queue_open &&
            !view.settings_open && !view.offer_open && !view.delete_dialog && !view.save_search &&
            !view.multi && view.transfer.page==TRANSFER_NONE;
        size_t ir_hold_count=ir_hold_allowed?(view.save_detail?saves_profile_count():saves_game_count()):0;
        if(ir_hold_target>=0) {
            if(!ir.visible || remote_target!=ir_hold_target || !ir_hold_count ||
               (size_t)ir_hold_target>=ir_hold_count || ir.pressed_ms!=ir_hold_started ||
               abs(ir.x-ir_hold_x)>=24 || abs(ir.y-ir_hold_y)>=24)ir_hold_target=UI_NONE;
            else if(!ir.held) {
                hit=ir_hold_target;ir_hold_target=UI_NONE;
            } else if(OSTicksToMilliseconds(OSGetSystemTime())-ir_hold_started>=525) {
                if(view.save_detail)view.profile_selected=(size_t)ir_hold_target;
                else view.game_selected=(size_t)ir_hold_target;
                start_multi((size_t)ir_hold_target);
                ir_hold_target=UI_NONE;dirty=true;
            }
        }
        if(ir_gallery.path[0]) {
            if(gamepad_action || !ir.visible || remote_target<0 ||
               !gallery_hold_valid(&ir_gallery,(size_t)remote_target) || ir.pressed_ms!=ir_gallery_started ||
               abs(ir.x-ir_gallery_x)>=24 || abs(ir.y-ir_gallery_y)>=24)ir_gallery.path[0]=0;
            else if(!ir.held){hit=(int)ir_gallery.index;ir_gallery.path[0]=0;}
            else if(OSTicksToMilliseconds(OSGetSystemTime())-ir_gallery_started>=525) {
                if(gallery_start_multi(&ir_gallery))dirty=true;
                ir_gallery.path[0]=0;
            }
        }
        if(ir_issue_serial) {
            const TransferIssue *target=remote_target>=0?issue_at((size_t)remote_target):NULL;
            if(gamepad_action || !ir.visible || !target || target->serial!=ir_issue_serial ||
               remote_target!=ir_issue_row || ir.pressed_ms!=ir_issue_started || view.issue_actions)
                ir_issue_serial=0;
            else if(!ir.held){hit=ir_issue_row;ir_issue_serial=0;}
            else if(OSTicksToMilliseconds(OSGetSystemTime())-ir_issue_started>=525) {
                if(issue_open_actions((size_t)ir_issue_row,ir_issue_serial))dirty=true;
                ir_issue_serial=0;
            }
        }
        if(graphics && ir.clicked && !gamepad_action) {
            if(ui_drawer_enabled()&&view.workspace_nav)buttons&=~VPAD_BUTTON_A; /* backdrop is inert */
            const int click=remote_target;
            /* IR shares hit-tested UI actions, not the physically present GamePad privileges. */
            if(click!=UI_REST_HOLD && click!=UI_REST_RESUME && click!=UI_REST_SLEEP &&
                !(view.settings_open && view.settings_page==UI_INPUT_SETTINGS_PAGE && click==CONTROL_TOUCH_OPTION)) {
                const TransferIssue *alert=click>=0?issue_at((size_t)click):NULL;
                if(alert && ir.held && !view.issue_actions) {
                    ir_issue_serial=alert->serial;ir_issue_started=ir.pressed_ms;ir_issue_row=click;
                } else if(click>=0 && ir.held && gallery_can_hold() &&
                          gallery_hold_token(&ir_gallery,(size_t)click)) {
                    ir_gallery_started=ir.pressed_ms;ir_gallery_x=ir.x;ir_gallery_y=ir.y;
                } else if(click>=0 && (size_t)click<ir_hold_count && ir.held) {
                    ir_hold_target=click;ir_hold_started=ir.pressed_ms;
                    ir_hold_x=ir.x;ir_hold_y=ir.y;
                } else if(ir.held && (ir_notice || ui_scroll_at(&view,ir.x,ir.y) || ui_drawer_at(&view,ir.x,ir.y))) {
                    /* Wait for A release in draggable regions so A-first
                     * A+B can still claim the gesture without selecting. */
                    ir_defer=true;
                } else hit=click;
                if(click!=UI_NONE)buttons&=~VPAD_BUTTON_A;
            }
        }
        } /* non-overlay IR */
        if(!np_remote_owns&&(concentration_external.active||(!gamepad_action&&!ir.visible&&active_controller_channel>=0&&(external_buttons&VPAD_BUTTON_A)))){
            if(!concentration_external.active)concentration_external_channel=active_controller_channel;
            const int channel=concentration_external_channel;
            const bool valid=channel>=0&&channel<4&&external_seen[channel]&&controller_now-external_seen[channel]<REST_INPUT_STALE_MS;
            const unsigned held=valid?concentration_external_confirm[channel]:0;
            unsigned focus=concentration_poll(&view,&concentration_external,concentration_target(&view,0,true),
                !gamepad_action&&!ir.visible&&(external_buttons&VPAD_BUTTON_A)!=0,(held&VPAD_BUTTON_A)!=0,
                !valid||channel!=active_controller_channel||gamepad_action||ir.visible||(held&VPAD_BUTTON_B)!=0||(buttons&(VPAD_BUTTON_UP|VPAD_BUTTON_DOWN|VPAD_BUTTON_LEFT|VPAD_BUTTON_RIGHT))!=0,
                -1,-1,controller_now,&dirty);
            if(focus!=CC_FOCUS_IGNORE&&!gamepad_action){buttons&=~VPAD_BUTTON_A;if(focus==CC_FOCUS_SHORT)buttons|=VPAD_BUTTON_A;}
        }
        if(gamepad_action)ir=(WiiPointerCursor){0};
        ir.grabbing=ir_drawer_grip || ir_rail_grip || (ir_scroll && ir.grabbing && !gamepad_action);
        view.controller_pointer=ir;
        /* The notch shortcut is exclusive for this Remote; a coincident
         * retained pointer click cannot activate a hidden cloud action. */
        if(external_nunchuk_notch&&!gamepad_action){buttons=VPAD_BUTTON_MINUS;hit=UI_NONE;}
        if(view.alerts_motion_closing||view.alerts_motion_drain){
            const bool ext_held=active_controller_channel>=0&&active_controller_channel<4&&external_seen[active_controller_channel]&&
                controller_now-external_seen[active_controller_channel]<REST_INPUT_STALE_MS&&
                (concentration_external_confirm[active_controller_channel]&(VPAD_BUTTON_A|VPAD_BUTTON_B));
            const bool contact=(pad_sample&&(pad.tpNormal.touched||(pad.hold&(VPAD_BUTTON_A|VPAD_BUTTON_B))))||ir.held||ir.grab_block||ext_held;
            if(contact)view.alerts_motion_drain=true;else if(!view.alerts_motion_closing)view.alerts_motion_drain=false;
            touched=false;a_pending=gallery_a_pending=false;hit=UI_NONE;buttons=0;goto update_input_finished;
        }
        if(view.concentration.target.kind){
            CcFocusModal *m=&view.concentration;CcFocusTarget latest=concentration_revalidate(&view,m->target);
            if(!latest.kind||!cc_focus_available(latest)){
                view.concentration=(CcFocusModal){0};audio_play(SOUND_BACK);dirty=true;hit=UI_NONE;buttons=0;goto update_input_finished;
            }
            const bool reduced=ui_notice_reduced_motion();
            if(!m->closing&&(hit==UI_CONCENTRATION_CLOSE||(buttons&VPAD_BUTTON_B))){
                cc_focus_close(m,controller_now,-1,reduced);audio_play(SOUND_BACK);dirty=true;
            }
            if(!m->closing){
                bool change=false;
                for(unsigned i=0;i<m->target.count;i++)if((m->target.actions[i].enabled!=latest.actions[i].enabled||m->target.actions[i].label!=latest.actions[i].label)){m->target.actions[i]=latest.actions[i];change=true;}
                if(!m->target.actions[m->selected].enabled){m->selected=cc_focus_step(m->target,m->selected,1);change=true;}
                if(cc_focus_interactive(m,controller_now,reduced)){
                    if(buttons&(VPAD_BUTTON_LEFT|VPAD_BUTTON_RIGHT|VPAD_BUTTON_UP|VPAD_BUTTON_DOWN)){
                        const int dx=(buttons&VPAD_BUTTON_LEFT)?-1:(buttons&VPAD_BUTTON_RIGHT)?1:0;
                        const int dy=(buttons&VPAD_BUTTON_UP)?-1:(buttons&VPAD_BUTTON_DOWN)?1:0;
                        unsigned next=cc_focus_move(m->target,m->selected,dx,dy);
                        if(next!=m->selected){m->selected=next;audio_play(SOUND_MOVE);change=true;}
                    }
                    int choice=hit<=UI_CONCENTRATION_ACTION0&&hit>UI_CONCENTRATION_ACTION0-CC_FOCUS_MAX?UI_CONCENTRATION_ACTION0-hit:
                        (buttons&VPAD_BUTTON_A)?(int)m->selected:-1;
                    if(choice>=0&&(unsigned)choice<m->target.count&&m->target.actions[choice].enabled){
                        if(m->target.kind==CC_FOCUS_EFFECT){int ignored=UI_NONE;concentration_execute(&view,(unsigned)choice,&ignored);}
                        else cc_focus_close(m,controller_now,choice,reduced);
                        change=true;
                    }
                }
                dirty|=change;
            }
            hit=UI_NONE;buttons=0;
            if(cc_focus_closed(m,controller_now,reduced)){
                const int choice=m->close_choice;
                if(choice>=0){if(!concentration_execute(&view,(unsigned)choice,&hit))view.concentration=(CcFocusModal){0};}
                else view.concentration=(CcFocusModal){0};
                dirty=true;
                if(hit!=UI_NONE)goto concentration_dispatch;
            }
            goto update_input_finished;
        }
concentration_dispatch:
        if(view.rest_controller_menu){
            if(!view.settings_open||view.settings_page!=UI_INPUT_SETTINGS_PAGE){
                view.rest_controller_menu=false;view.rest_preferred_enabling=false;view.rest_disconnect_target=view.rest_power_stage=0;dirty=true;
            }else {
                rest_abort_hold(&rest_hold);rest_abort_hold(&remote_rest_hold);audio_rest_fill(false);
                if(view.rest_progress||view.rest_arc_progress){view.rest_progress=view.rest_arc_progress=0;dirty=true;}
                if(hit!=UI_NONE||buttons)dirty=true;
                static uint64_t last_controller_poll;
                if(controller_now-last_controller_poll>=300u){
                    unsigned old=rest_controller_signature(view.rest_controller_mask,view.rest_nunchuk_mask,view.rest_controller_kinds);
                    last_controller_poll=controller_now;rest_probe_controllers(&view);
                    dirty|=old!=rest_controller_signature(view.rest_controller_mask,view.rest_nunchuk_mask,view.rest_controller_kinds);
                }
                if(view.rest_gamepad_live!=gamepad_live){view.rest_gamepad_live=gamepad_live;dirty=true;}
                const unsigned preferred_choices=rest_preferred_choices(&view,controller_now);
                const bool keeper_live=rest_entry_keeper_valid(view.rest_entry_keep,view.rest_entry_keep_generation,
                    view.rest_controller_mask,gamepad_live,external_episode,external_seen,controller_now);
                if(view.rest_entry_choices!=preferred_choices||view.rest_entry_keeper_live!=keeper_live){
                    view.rest_entry_choices=preferred_choices;view.rest_entry_keeper_live=keeper_live;dirty=true;
                }
                if(view.rest_disconnect_target&&!rest_power_unchanged(&view)){
                    view.rest_preferred_enabling=false;view.rest_disconnect_target=view.rest_power_stage=0;
                    snprintf(view.settings_notice,sizeof(view.settings_notice),"%s",cc_text(CC_TX_POWER_CHANGED));audio_play(SOUND_ERROR);dirty=true;
                }else if(view.rest_power_stage==1){
                    /* Preferred keeper selection never disconnects a device.
                       Manual Keep still requires a separate confirmation. */
                    const bool preferred=view.rest_disconnect_target==REST_POWER_PREFERRED;
                    const unsigned choices=preferred?view.rest_entry_choices:view.rest_controller_mask;
                    const unsigned total=preferred?5:4;
                    if(hit==UI_REST_DISCONNECT_CANCEL||(buttons&VPAD_BUTTON_B)){
                        view.rest_power_stage=view.rest_disconnect_target=0;view.rest_preferred_enabling=false;
                    }else{
                        const bool direct=hit<=UI_POWER_KEEP0&&hit>UI_POWER_KEEP0-(int)total;
                        if(direct)view.rest_power_keep=(unsigned)(UI_POWER_KEEP0-hit);
                        if(buttons&(VPAD_BUTTON_UP|VPAD_BUTTON_LEFT|VPAD_BUTTON_DOWN|VPAD_BUTTON_RIGHT)){
                            for(unsigned i=0;i<total;++i){
                                view.rest_power_keep=(view.rest_power_keep+((buttons&(VPAD_BUTTON_UP|VPAD_BUTTON_LEFT))?total-1:1))%total;
                                if(choices&(1u<<view.rest_power_keep))break;
                            }
                        }
                        if((buttons&VPAD_BUTTON_A)||direct){
                            const unsigned keep=view.rest_power_keep;
                            if(keep>=total||!(choices&(1u<<keep)))audio_play(SOUND_ERROR);
                            else if(preferred){
                                const unsigned mask=rest_probe_controllers(&view);
                                const uint32_t generation=keep==REST_KEEP_GAMEPAD?0:external_episode[keep-1].generation;
                                if(rest_power_unchanged(&view)&&rest_entry_keeper_valid(keep,generation,mask,gamepad_live,external_episode,external_seen,controller_now)){
                                    view.rest_entry_keep=keep;view.rest_entry_keep_generation=generation;view.rest_entry_keeper_live=true;
                                    if(view.rest_preferred_enabling)view.rest_entry_enabled=true;
                                    const bool ok=rest_save_entry_preference(sd?WHBGetSdCardMountPath():NULL,view.rest_entry_enabled,keep);
                                    snprintf(view.settings_notice,sizeof(view.settings_notice),"%s",cc_text(ok?CC_TX_PREFERENCE_SAVED_0775:CC_TX_APPLIED_FOR_THIS_SESSION_ONLY_COULD_NO_0172));
                                    view.rest_power_stage=view.rest_disconnect_target=0;view.rest_preferred_enabling=false;
                                    audio_play(SOUND_ACCEPT);
                                }else{
                                    view.rest_power_stage=view.rest_disconnect_target=0;view.rest_preferred_enabling=false;
                                    snprintf(view.settings_notice,sizeof(view.settings_notice),"%s",cc_text(CC_TX_POWER_CHANGED));audio_play(SOUND_ERROR);
                                }
                            }else{
                                unsigned drop=0;
                                if(rest_controller_plan(REST_POWER_KEEP,view.rest_controller_mask,(int)keep,gamepad_live,true,&drop)){
                                    view.rest_power_stage=2;audio_play(SOUND_OPEN);
                                }else audio_play(SOUND_ERROR);
                            }
                        }
                    }
                }else if(view.rest_disconnect_target){
                    const bool lcd=view.rest_disconnect_target==REST_POWER_LCD;
                    bool cancel=hit==UI_REST_DISCONNECT_CANCEL||(buttons&VPAD_BUTTON_B);
                    bool confirm=hit==UI_REST_DISCONNECT_ACCEPT||(buttons&VPAD_BUTTON_A);
                    if(lcd){
                        const bool before=view.rest_lcd_consent_yes;
                        if(!gamepad_live)view.rest_lcd_consent_yes=false;
                        const RestLcdConsent choice=rest_lcd_consent(&view.rest_lcd_consent_yes,
                            (buttons&(VPAD_BUTTON_LEFT|VPAD_BUTTON_UP))!=0,
                            gamepad_live&&(buttons&(VPAD_BUTTON_RIGHT|VPAD_BUTTON_DOWN))!=0,
                            (buttons&VPAD_BUTTON_A)!=0,(buttons&VPAD_BUTTON_B)!=0,
                            hit==UI_REST_DISCONNECT_ACCEPT,hit==UI_REST_DISCONNECT_CANCEL);
                        cancel=choice==REST_LCD_DECLINE;confirm=choice==REST_LCD_ENTER;
                        if(before!=view.rest_lcd_consent_yes){audio_play(SOUND_KEY);dirty=true;}
                    }
                    if(cancel){
                        view.rest_disconnect_target=view.rest_power_stage=0;
                        view.rest_lcd_consent_yes=false;
                        if(lcd)audio_play(SOUND_BACK);
                    }else if(confirm){
                        unsigned action=view.rest_disconnect_target,drop=0;
                        unsigned mask=rest_probe_controllers(&view);
                        bool unchanged=rest_power_unchanged(&view);
                        const bool fresh_gamepad=gamepad_live&&gamepad_seen&&controller_now>=gamepad_seen&&controller_now-gamepad_seen<=750;
                        bool allowed=unchanged&&rest_controller_plan(action,mask,(int)view.rest_power_keep,fresh_gamepad,
                            !view.resting&&view.rest_display.phase==REST_DISPLAY_LIVE,&drop)&&
                            rest_remaining_input(mask,drop,fresh_gamepad,external_episode,external_seen,controller_now);
                        if(allowed&&action==REST_POWER_KEEP)
                            allowed=cc_pad_recent(&external_episode[view.rest_power_keep],view.rest_power_generations[view.rest_power_keep],external_seen[view.rest_power_keep],controller_now);
                        if(allowed&&action==REST_POWER_LCD){
                            /* Only the existing Rest LCD ownership/wake path is
                               used. The console and all external controllers remain live. */
                            VPADLcdMode mode;
                            allowed=!view.queue_open&&!view.offer_open&&view.transfer.page==TRANSFER_NONE&&VPADGetLcdMode(VPAD_CHAN_0,&mode)==0&&mode==VPAD_LCD_ON;
                            if(allowed){
                                view.rest_controller_menu=false;view.workspace_nav=false;view.resting=true;
                                view.rest_started=OSGetSystemTime();view.rest_sleep_disconnect=false;view.rest_display_error=false;
                                view.rest_seek_open=view.rest_volume_open=view.rest_rockola=false;view.rest_order_phase=0;
                                audio_rest_mode(true);rest_display_close(&view.rest_display,controller_now);
                            }
                        }else if(allowed){
                            for(unsigned ch=0;ch<4;++ch)if(drop&(1u<<ch)){
                                const unsigned current=rest_probe_controllers(&view);unsigned safe=0;
                                if(!rest_controller_plan(action,current,(int)view.rest_power_keep,fresh_gamepad,true,&safe)||
                                   !(safe&(1u<<ch))||view.rest_power_generations[ch]!=external_episode[ch].generation||
                                   !rest_remaining_input(current,safe,fresh_gamepad,external_episode,external_seen,controller_now))continue;
                                if(action==REST_POWER_KEEP&&!cc_pad_recent(&external_episode[view.rest_power_keep],view.rest_power_generations[view.rest_power_keep],external_seen[view.rest_power_keep],controller_now))break;
                                rest_disconnect_controller(ch,fresh_gamepad);
                            }
                            snprintf(view.settings_notice,sizeof(view.settings_notice),"%s",cc_text(CC_TX_POWER_REQUESTED));
                            last_controller_poll=0; /* poll actual new connection states next frame */
                        }
                        if(!allowed)snprintf(view.settings_notice,sizeof(view.settings_notice),"%s",cc_text(unchanged?CC_TX_REST_KEEP_CONTROLLER:CC_TX_POWER_CHANGED));
                        audio_play(allowed?SOUND_ACCEPT:SOUND_ERROR);
                        view.rest_disconnect_target=view.rest_power_stage=0;view.rest_controller_cursor=0;
                        view.rest_lcd_consent_yes=false;
                    }
                }else if(hit==UI_REST_CONTROLLER_CLOSE || (buttons&VPAD_BUTTON_B)){
                    view.rest_controller_menu=false;audio_play(SOUND_BACK);
                }else{
                    if(hit<=UI_REST_CONTROLLER_0&&hit>UI_REST_CONTROLLER_0-5)view.rest_controller_cursor=(unsigned)(UI_REST_CONTROLLER_0-hit);
                    if(hit==UI_POWER_ALL)view.rest_controller_cursor=REST_POWER_ALL;
                    if(hit==UI_POWER_KEEP)view.rest_controller_cursor=REST_POWER_KEEP;
                    if(hit==UI_POWER_LCD)view.rest_controller_cursor=REST_POWER_LCD;
                    if(hit==UI_POWER_PREFERRED)view.rest_controller_cursor=REST_POWER_PREFERRED;
                    if(buttons&(VPAD_BUTTON_LEFT|VPAD_BUTTON_RIGHT))
                        view.rest_controller_cursor=(buttons&VPAD_BUTTON_RIGHT)?(gamepad_live&&view.rest_controller_mask?REST_POWER_ALL:(view.rest_controller_mask&(view.rest_controller_mask-1u))?REST_POWER_KEEP:gamepad_live?REST_POWER_LCD:0):0;
                    if(buttons&(VPAD_BUTTON_UP|VPAD_BUTTON_DOWN)){
                        for(unsigned i=0;i<9;++i){
                            view.rest_controller_cursor=(view.rest_controller_cursor+((buttons&VPAD_BUTTON_UP)?8:1))%9;
                            const unsigned cursor=view.rest_controller_cursor;
                            if(!cursor||(cursor<=4&&(view.rest_controller_mask&(1u<<(cursor-1))))||
                               (cursor==REST_POWER_ALL&&gamepad_live&&view.rest_controller_mask)||
                               (cursor==REST_POWER_KEEP&&(view.rest_controller_mask&(view.rest_controller_mask-1u)))||
                               (cursor==REST_POWER_LCD&&gamepad_live)||(cursor==REST_POWER_PREFERRED&&view.rest_entry_choices))break;
                        }
                    }
                    const bool direct=(hit<=UI_REST_CONTROLLER_0&&hit>UI_REST_CONTROLLER_0-5)||hit==UI_POWER_ALL||hit==UI_POWER_KEEP||hit==UI_POWER_LCD||hit==UI_POWER_PREFERRED;
                    if((buttons&VPAD_BUTTON_A)||direct){
                        unsigned cursor=view.rest_controller_cursor;
                        if(!cursor||cursor==REST_POWER_PREFERRED){
                            const bool choose=cursor==REST_POWER_PREFERRED||(!view.rest_entry_enabled&&!view.rest_entry_keeper_live);
                            if(choose){
                                rest_probe_controllers(&view);
                                view.rest_entry_choices=rest_preferred_choices(&view,controller_now);
                                if(view.rest_entry_choices){
                                    view.rest_power_keep=view.rest_entry_keep<REST_KEEP_UNSELECTED&&
                                        (view.rest_entry_choices&(1u<<view.rest_entry_keep))?view.rest_entry_keep:0;
                                    while(view.rest_power_keep<5&&!(view.rest_entry_choices&(1u<<view.rest_power_keep)))++view.rest_power_keep;
                                    view.rest_preferred_enabling=!cursor&&!view.rest_entry_enabled;
                                    view.rest_disconnect_target=REST_POWER_PREFERRED;view.rest_power_stage=1;
                                    rest_power_capture(&view);view.settings_notice[0]=0;audio_play(SOUND_OPEN);
                                }else audio_play(SOUND_ERROR);
                            }else{
                                view.rest_entry_enabled=!view.rest_entry_enabled;
                                const bool ok=rest_save_entry_preference(sd?WHBGetSdCardMountPath():NULL,view.rest_entry_enabled,view.rest_entry_keep);
                                snprintf(view.settings_notice,sizeof(view.settings_notice),"%s",cc_text(ok?CC_TX_PREFERENCE_SAVED_0775:CC_TX_APPLIED_FOR_THIS_SESSION_ONLY_COULD_NO_0172));
                                audio_play(ok?SOUND_TAB:SOUND_KEY);
                            }
                        }else{
                            unsigned mask=rest_probe_controllers(&view),drop=0;
                            view.rest_power_keep=0;while(view.rest_power_keep<4&&!(mask&(1u<<view.rest_power_keep)))view.rest_power_keep++;
                            if(rest_controller_plan(cursor,mask,(int)view.rest_power_keep,gamepad_live,true,&drop)){
                                view.rest_disconnect_target=cursor;view.rest_power_stage=cursor==REST_POWER_KEEP?1:2;
                                view.rest_lcd_consent_yes=false; /* every LCD prompt starts on No */
                                rest_power_capture(&view);
                                view.settings_notice[0]=0;audio_play(SOUND_OPEN);
                            }else{snprintf(view.settings_notice,sizeof(view.settings_notice),"%s",cc_text(CC_TX_REST_KEEP_CONTROLLER));audio_play(SOUND_ERROR);}
                        }
                    }
                }
                hit=UI_NONE;buttons=0;goto update_input_finished;
            }
        }
        if(view.online_plan_stage){
            rest_abort_hold(&rest_hold);rest_abort_hold(&remote_rest_hold);audio_rest_fill(false);
            if(view.rest_progress||view.rest_arc_progress){view.rest_progress=view.rest_arc_progress=0;dirty=true;}
            if(hit!=UI_NONE||buttons)dirty=true;
            if(hit==UI_ONLINE_PLAN_BACK||(buttons&VPAD_BUTTON_B)){
                if(view.online_plan_stage==2){view.online_plan_stage=1;view.online_plan.confirmed=false;}
                else {view.online_plan_stage=0;view.online_plan=(OnlineExportPlan){0};}
                audio_play(SOUND_BACK);
            }else if(view.online_plan_stage==1){
                if(buttons&VPAD_BUTTON_UP&&view.online_plan_cursor)view.online_plan_cursor--;
                if(buttons&VPAD_BUTTON_DOWN&&view.online_plan_cursor< (view.online_sharing?2u:1u))view.online_plan_cursor++;
                if(hit==UI_ONLINE_DUMP)view.online_plan_cursor=0;
                else if(hit==UI_ONLINE_ACTIVE)view.online_plan_cursor=1;
                else if(hit==UI_ONLINE_TARGET&&view.online_sharing)view.online_plan_cursor=2;
                if(hit==UI_ONLINE_DUMP||hit==UI_ONLINE_ACTIVE||hit==UI_ONLINE_TARGET||(buttons&VPAD_BUTTON_A)){
                    if(view.online_plan_cursor==2){
                        if(view.online_sharing)view.online_plan.manual=!view.online_plan.manual;
                        audio_play(SOUND_TAB);
                    }else{
                        view.online_plan.scope=view.online_plan_cursor==0?ONLINE_SCOPE_DUMPLING:ONLINE_SCOPE_ACTIVE;
                        view.online_plan.profile=0;view.online_plan_profile[0]=0;
                        if(view.online_plan.scope==ONLINE_SCOPE_ACTIVE){
                            view.online_plan.profile=online_current_profile();
                            if(view.online_plan.profile)saves_account_label(view.online_plan.profile,view.online_plan_profile,sizeof(view.online_plan_profile));
                        }
                        if(view.online_plan.scope==ONLINE_SCOPE_ACTIVE&&!view.online_plan.profile){
                            snprintf(view.settings_notice,sizeof(view.settings_notice),"%s",cc_text(CC_TX_ONLINE_ACTIVE_UNAVAILABLE));
                            audio_play(SOUND_ERROR);
                        }else{
                            view.online_plan_stage=2;view.settings_notice[0]=0;audio_play(SOUND_OPEN);
                        }
                    }
                }
            }else if(hit==UI_ONLINE_CONFIRM||(buttons&VPAD_BUTTON_A)){
                const char *mount=sd?WHBGetSdCardMountPath():NULL;
                view.online_plan.confirmed=true;
                home_menu_protect();
                bool ok=online_export_start(mount,view.online_plan,view.online_sharing);
                view.online_exporting=true;view.online_export_bytes=0;view.online_export_phase=ok?ONLINE_PREPARE:ONLINE_FAILED;
                view.online_export_cancel_requested=false;view.online_export_receipt=(OnlineExportReceipt){0};
                view.online_plan_stage=0;view.online_plan=(OnlineExportPlan){0};
                view.online_export_message[0]=0;view.settings_notice[0]=0;
                if(!ok)snprintf(view.online_export_message,sizeof(view.online_export_message),"%s",cc_text(mount?CC_TX_ONLINE_START_FAILED:CC_TX_COULD_NOT_MOUNT_THE_SD_CARD_0693));
                audio_play(ok?SOUND_ACCEPT:SOUND_ERROR);
            }
            hit=UI_NONE;buttons=0;goto update_input_finished;
        }
        const uint32_t now_shortcut=VPAD_BUTTON_L|VPAD_BUTTON_R;
        const bool now_chord=pad_sample&&(pad.hold&now_shortcut)==now_shortcut&&(pad.trigger&now_shortcut)!=0;
        const bool now_allowed=ui_now_playing_allowed(&view);
        const bool now_manual=now_chord&&!view.resting&&!view.setup.active&&!view.queue_open&&!view.offer_open&&!view.alerts_modal&&!view.concentration.target.kind&&!view.workspace_nav&&!view.update_layer&&!view.delete_dialog&&!view.cloud_progress&&
            (ui_notch_music_available(&view)||view.home||(view.settings_open&&!view.cache_page&&view.settings_page==2))&&*audio_current();
        if(now_allowed&&(hit==UI_DOCK_MUSIC_OPEN||now_manual||(audio_now_playing_enabled()&&(hit==UI_NOW_OPEN||(now_chord&&np_visible(&view.now_music,controller_now)))))&&!view.now_playing){
            np_open(&view.now_music,controller_now,ui_notice_reduced_motion());view.now_playing=true;
            view.now_music.last_level_paint=0;a_pending=gallery_a_pending=false;ir_hold_target=UI_NONE;ir_defer=false;ui_scroll_abort(1);ui_scroll_abort(2);dirty=true;hit=UI_NONE;buttons=0;goto update_input_finished;
        }
        /* A physical Nunchuk minus owns only the notch. Leave this non-
           destructive player when the notch can be opened, preserving the
           exact minus edge for the existing queue dispatcher below. */
        if(view.now_playing&&external_nunchuk_notch&&(buttons&VPAD_BUTTON_MINUS)&&
           !view.now_music.drag&&ui_dock_allows_expansion()&&ui_dock_has_content(&view)){
            np_close(&view.now_music);view.now_playing=false;dirty=true;
            hit=UI_NONE;buttons=VPAD_BUTTON_MINUS;
        }
        if(view.now_playing){
            NowPlayingState *n=&view.now_music;
            const bool reduced=ui_notice_reduced_motion(),ready=np_open_progress(n,controller_now,reduced)==1000;
            const bool pointer_touch=touched&&pad_sample;
            const bool pointer_ir=ir.visible&&ir.held&&!ir.grabbing&&!ir.grab_block&&!gamepad_action;
            int px=pointer_touch?last_touch_x:ir.x,py=pointer_touch?last_touch_y:ir.y;
            const bool pointer=pointer_touch||pointer_ir;
            uint32_t pos=0,dur=0;bool timeline=audio_music_timeline(&pos,&dur)&&dur;
            /* Mirror Rest's actual order selector and shoulder mappings.
             * While open it exclusively owns all navigation/presses. */
            const bool order_key=rest_order_key(view.wiimote_control,view.nunchuk_control,false,n->order_phase,
                (buttons&VPAD_BUTTON_ZL)!=0,(buttons&VPAD_BUTTON_Y)!=0);
            const bool order_toggle=ready&&!n->drag&&(hit==UI_NOW_ORDER||order_key||
                 (!n->order_phase&&n->focus==NP_ORDER&&(buttons&VPAD_BUTTON_A)));
            if(order_toggle){
                unsigned before=n->order_phase;
                if(!before){n->order_selected=audio_music_order();n->order_since=controller_now;}
                else n->order_since=rest_order_reverse_since(n->order_since,controller_now);
                n->order_phase=before==1?(reduced?0:2):1;n->focus=NP_ORDER;
                audio_play(before==1?SOUND_BACK:SOUND_OPEN);dirty=true;hit=UI_NONE;buttons=0;goto update_input_finished;
            }
            if(n->order_phase){
                if(n->order_phase==2){
                    if(reduced||rest_order_age(n->order_since,controller_now)>=REST_ORDER_MOTION_MS){n->order_phase=0;dirty=true;}
                }else if(buttons&VPAD_BUTTON_B){
                    n->order_phase=reduced?0:2;n->order_since=rest_order_reverse_since(n->order_since,controller_now);
                    audio_play(SOUND_BACK);dirty=true;
                }else{
                    if(buttons&(VPAD_BUTTON_LEFT|VPAD_BUTTON_UP)){n->order_selected=(n->order_selected+MUSIC_ORDER_COUNT-1)%MUSIC_ORDER_COUNT;dirty=true;}
                    else if(buttons&(VPAD_BUTTON_RIGHT|VPAD_BUTTON_DOWN)){n->order_selected=(n->order_selected+1)%MUSIC_ORDER_COUNT;dirty=true;}
                    bool row=hit<=UI_NOW_ORDER_ROW0&&hit>UI_NOW_ORDER_ROW0-MUSIC_ORDER_COUNT;
                    if(row)n->order_selected=(unsigned)(UI_NOW_ORDER_ROW0-hit);
                    if(row||(buttons&VPAD_BUTTON_A)){
                        bool saved=audio_set_music_order((MusicOrder)n->order_selected);
                        audio_play(saved?SOUND_TAB:SOUND_ERROR);dirty=true;
                    }
                }
                hit=UI_NONE;buttons=0;goto update_input_finished;
            }
            if(ready&&pointer&&!n->drag&&(fresh_touch||ir.clicked)){
                unsigned target=np_hit_control(px,py,timeline);
                if(target==NP_VOLUME){n->drag=1;n->focus=NP_VOLUME;n->drag_source=pointer_touch?1:2;}
                else if(target==NP_SEEK){n->drag=2;n->focus=NP_SEEK;n->preview_position=pos;n->drag_source=pointer_touch?1:2;}
            }
            if(n->drag){
                const bool owns=n->drag_source==1?pointer_touch:pointer_ir;
                if(owns){
                    NpBox track=np_slider_track(n->drag==1?NP_VOLUME:NP_SEEK);
                    unsigned pct=np_percent(px,track.x,track.w);
                    if(n->drag==1){if((int)pct!=audio_level(0)){audio_set_level(0,(int)pct,false);dirty=true;}}
                    else if(timeline){uint32_t next=(uint32_t)((uint64_t)dur*pct/100);if(n->preview_position!=next){n->preview_position=next;dirty=true;}}
                }else if(n->drag_source==1?pad_sample:(!ir.held||!ir.visible)){
                    if(n->drag==1)audio_set_level(0,audio_level(0),true);
                    else if(timeline)audio_music_seek(n->preview_position);
                    n->drag=n->drag_source=0;dirty=true;
                }
                hit=UI_NONE;buttons=0;goto update_input_finished;
            }
            if(hit==UI_NOW_CLOSE||(buttons&VPAD_BUTTON_B)){
                np_close(n);view.now_playing=false;dirty=true;
            }else if(ready){
                unsigned f=n->focus;
                if(f==NP_SEEK&&!timeline)f=NP_VOLUME;
                if(buttons&VPAD_BUTTON_UP)f=np_vertical(f,-1,timeline);
                if(buttons&VPAD_BUTTON_DOWN)f=np_vertical(f,1,timeline);
                if(!view.wiimote_control&&(buttons&VPAD_BUTTON_Y)&&timeline)f=NP_SEEK;
                int delta=buttons&VPAD_BUTTON_RIGHT?1:buttons&VPAD_BUTTON_LEFT?-1:0;
                if(delta){
                    if(np_transport(f))f=np_transport_step(f,delta);
                    else if(f==NP_MUTE){if(delta>0)f=NP_VOLUME;}
                    else if(f==NP_VOLUME){int value=audio_level(0)+delta*5;if(value<0)value=0;if(value>100)value=100;audio_set_level(0,value,true);dirty=true;}
                    else if(f==NP_SEEK&&timeline){int64_t next=(int64_t)pos+delta*5000;if(next<0)next=0;if(next>=dur)next=dur-1;audio_music_seek((uint32_t)next);dirty=true;}
                }
                const bool select=(buttons&VPAD_BUTTON_A)!=0&&hit==UI_NONE;
                const unsigned skip=buttons&(VPAD_BUTTON_L|VPAD_BUTTON_R);
                if(hit==UI_NOW_PREVIOUS||(f==NP_PREV&&select)||skip==VPAD_BUTTON_L){audio_skip_track(-1);f=NP_PREV;dirty=true;}
                else if(hit==UI_NOW_PAUSE||(f==NP_PLAY&&select)||(buttons&VPAD_BUTTON_X)){audio_toggle_music();f=NP_PLAY;dirty=true;}
                else if(hit==UI_NOW_NEXT||(f==NP_NEXT&&select)||skip==VPAD_BUTTON_R){audio_skip_track(1);f=NP_NEXT;dirty=true;}
                else if(hit==UI_NOW_MUTE||(f==NP_MUTE&&select)){audio_toggle_music_silence();f=NP_MUTE;dirty=true;}
                else if(hit==UI_NOW_REPEAT||(f==NP_REPEAT&&select)||(buttons&VPAD_BUTTON_ZR)){audio_toggle_music_loop();f=NP_REPEAT;dirty=true;}
                else if(hit==UI_NOW_VOLUME)f=NP_VOLUME;
                else if(hit==UI_NOW_SEEK&&timeline)f=NP_SEEK;
                if(f!=n->focus){n->focus=f;dirty=true;}
            }
            hit=UI_NONE;buttons=0;goto update_input_finished;
        }
        if(view.online_exporting){
            rest_abort_hold(&rest_hold);rest_abort_hold(&remote_rest_hold);audio_rest_fill(false);
            if(view.rest_progress||view.rest_arc_progress){view.rest_progress=view.rest_arc_progress=0;dirty=true;}
            const unsigned phase=online_job.active?atomic_load(&online_phase):view.online_export_phase;
            const OnlineExportAction action=online_export_action(phase,online_job.active,
                atomic_load_explicit(&online_done,memory_order_acquire),view.online_export_cancel_requested,
                hit==UI_BACK,!!(buttons&VPAD_BUTTON_A),!!(buttons&VPAD_BUTTON_B));
            if(action==ONLINE_ACTION_CANCEL){
                atomic_store(&online_stop,true);view.online_export_cancel_requested=true;dirty=true;
            }else if(action==ONLINE_ACTION_DISMISS){
                /* Keep the last terminal receipt on the Online Files settings
                   page until a new attempt, with no implicit retry or cancel. */
                view.online_exporting=false;dirty=true;
            }
            hit=UI_NONE;buttons=0;goto update_input_finished;
        }
        if(view.transfer.page==TRANSFER_LOCAL_COPY){
            rest_abort_hold(&rest_hold);rest_abort_hold(&remote_rest_hold);audio_rest_fill(false);
            const LocalCopyView *copy=drive_local_copy_view();
            if(hit==UI_BACK||(buttons&VPAD_BUTTON_B)){
                view.transfer.local_copy_painted=false;view.transfer.message[0]=0;
                if(drive_local_copy_back())save_parent_finish_transfer();
                audio_play(SOUND_BACK);dirty=true;
            }else if(copy->phase==LOCAL_COPY_SOURCE||copy->phase==LOCAL_COPY_TARGET){
                if(buttons&(VPAD_BUTTON_UP|VPAD_BUTTON_DOWN)){
                    drive_local_copy_move(buttons&VPAD_BUTTON_UP?-1:1);audio_play(SOUND_MOVE);dirty=true;
                }else if(hit==UI_LOCAL_COPY_PREV||hit==UI_LOCAL_COPY_NEXT||(buttons&(VPAD_BUTTON_LEFT|VPAD_BUTTON_RIGHT))){
                    drive_local_copy_page(hit==UI_LOCAL_COPY_PREV||(buttons&VPAD_BUTTON_LEFT)?-1:1);dirty=true;
                }else if((buttons&VPAD_BUTTON_A)||(hit<=UI_LOCAL_COPY_ACCOUNT0&&hit>UI_LOCAL_COPY_ACCOUNT0-LOCAL_COPY_ACCOUNTS)){
                    size_t row=hit<=UI_LOCAL_COPY_ACCOUNT0&&hit>UI_LOCAL_COPY_ACCOUNT0-LOCAL_COPY_ACCOUNTS?
                        (size_t)(UI_LOCAL_COPY_ACCOUNT0-hit):copy->focus;
                    if(drive_local_copy_choose(row)){view.transfer.local_copy_painted=false;view.transfer.message[0]=0;audio_play(SOUND_OPEN);dirty=true;}
                }
            }else if(copy->phase==LOCAL_COPY_REVIEW&&view.transfer.local_copy_painted&&
                     (hit==UI_LOCAL_COPY_CONFIRM||(buttons&VPAD_BUTTON_A))){
                SaveExport current={0};
                bool same=save_parent.kind==SAVE_PARENT_TRANSFER&&saves_export_info(view.game_selected,&current)&&
                    current.title_id==copy->game.title_id&&current.usb==copy->game.usb&&
                    save_parent.title==copy->game.title_id&&save_parent.usb==copy->game.usb;
                if(!same||!sd||send_queue_busy()||lan_transfer_active()||saves_background_busy()||!drive_local_copy_confirm()){
                    snprintf(view.transfer.message,sizeof(view.transfer.message),"%s",cc_text(same?CC_TX_LOCAL_COPY_BUSY:CC_TX_LOCAL_COPY_CHANGED));audio_play(SOUND_ERROR);
                }else{view.transfer.local_copy_painted=false;transfer_feedback(SOUND_START);}
                dirty=true;
            }
            hit=UI_NONE;buttons=0;goto update_input_finished;
        }
        if(view.cloud&&drive_history_scoped()&&!ui_update_sheet(&view)){
            const DriveView *d=drive_view();
            rest_abort_hold(&rest_hold);rest_abort_hold(&remote_rest_hold);audio_rest_fill(false);
            bool back=hit==UI_BACK||hit==UI_DRIVE_BACK||(buttons&VPAD_BUTTON_B);
            bool accept=(buttons&VPAD_BUTTON_A)!=0;
            if(d->restoring){
                if(back)drive_back();
            }else if(d->restore_finished){
                if(back||accept){drive_dismiss_restore();drive_back();view.game_backup_review_painted=false;dirty=true;}
            }else if(d->busy){
                if(back){drive_back();view.game_backup_review_painted=false;}
            }else if(d->history_recovery_review){
                if(back){drive_back();view.game_backup_review_painted=false;dirty=true;}
                else if(hit==UI_PREVIOUS||(buttons&(VPAD_BUTTON_UP|VPAD_BUTTON_LEFT))){
                    if(view.game_backup_recovery_first>=4)view.game_backup_recovery_first-=4;view.game_backup_review_painted=false;dirty=true;
                }else if(hit==UI_NEXT||(buttons&(VPAD_BUTTON_DOWN|VPAD_BUTTON_RIGHT))){
                    if(view.game_backup_recovery_first+4<d->history_recovery.count)view.game_backup_recovery_first+=4;view.game_backup_review_painted=false;dirty=true;
                }else if(view.game_backup_review_painted&&(accept||hit==UI_GAME_BACKUP_RECOVERY)){
                    drive_history_recovery();view.game_backup_review_painted=false;dirty=true;
                }
            }else if(view.received_picker){
                uint32_t ids[12];char names[12][64];size_t count=saves_accounts(ids,names);
                if(back||count!=view.game_backup_account_count||memcmp(ids,view.game_backup_accounts,count*sizeof(*ids))){
                    view.received_picker=false;view.game_backup_review_painted=false;dirty=true;
                }else if(count){
                    if(hit==UI_PREVIOUS||(buttons&VPAD_BUTTON_LEFT))view.received_user=(view.received_user+count-1)%count,dirty=true;
                    if(hit==UI_NEXT||(buttons&VPAD_BUTTON_RIGHT))view.received_user=(view.received_user+1)%count,dirty=true;
                    if(view.game_backup_review_painted&&(accept||hit==UI_RECEIVED_APPLY)&&
                       drive_set_target(ids[view.received_user],names[view.received_user])){
                        view.received_picker=false;view.game_backup_review_painted=false;drive_prepare_restore();dirty=true;
                    }
                }
            }else if(d->detail){
                if(back){drive_back();view.game_backup_review_painted=false;dirty=true;}
                else if(d->review){
                    if(view.game_backup_review_painted&&(accept||hit==UI_DRIVE)){drive_action();view.game_backup_review_painted=false;dirty=true;}
                }else if(accept||hit==UI_RECEIVED_ACTIONS){
                    if(d->profile<d->backup.count){
                        if(!d->backup.profiles[d->profile].id){if(drive_history_select_common())drive_prepare_restore();}
                        else{char names[12][64];view.game_backup_account_count=saves_accounts(view.game_backup_accounts,names);
                            view.received_user=0;view.received_picker=view.game_backup_account_count>0;}
                        view.game_backup_review_painted=false;dirty=true;
                    }
                }
                if(hit>=0){drive_choose((size_t)hit);dirty=true;}
                if(buttons&VPAD_BUTTON_UP){drive_select(-1);dirty=true;}
                if(buttons&VPAD_BUTTON_DOWN){drive_select(1);dirty=true;}
            }else{
                if(back){view.game_backup_review_painted=false;save_parent_return();audio_play(SOUND_BACK);dirty=true;}
                else if(d->history_recovery_ready&&(hit==UI_GAME_BACKUP_RECOVERY||(buttons&VPAD_BUTTON_Y))){
                    drive_history_recovery();view.game_backup_review_painted=false;view.game_backup_recovery_first=0;dirty=true;
                }else if(hit==UI_DRIVE_REFRESH||(buttons&VPAD_BUTTON_X)){drive_refresh();dirty=true;}
                else if(accept||hit==UI_DRIVE){drive_action();view.game_backup_review_painted=false;dirty=true;}
                else if(hit>=0){bool same=d->selected==(size_t)hit;drive_choose((size_t)hit);if(same)drive_action();dirty=true;}
                else if(buttons&VPAD_BUTTON_UP){drive_select(-1);dirty=true;}
                else if(buttons&VPAD_BUTTON_DOWN){drive_select(1);dirty=true;}
            }
            hit=UI_NONE;buttons=0;goto update_input_finished;
        }
        if(view.cloud && (drive_view()->restoring || drive_view()->restore_finished)){
            rest_abort_hold(&rest_hold);rest_abort_hold(&remote_rest_hold);audio_rest_fill(false);
            if(view.rest_progress||view.rest_arc_progress){view.rest_progress=view.rest_arc_progress=0;dirty=true;}
            const DriveView *result=drive_view();
            if(!result->restoring){
                if(result->restore_failed){
                    if(hit==UI_BACK || (buttons&VPAD_BUTTON_B))drive_dismiss_restore();
                    else if(hit==UI_DRIVE || (buttons&VPAD_BUTTON_A))drive_retry_restore_result();
                }else if(hit==UI_BACK || (buttons&VPAD_BUTTON_B))drive_dismiss_restore();
                dirty=true;
            }
            goto update_input_finished;
        }
        if(ui_update_sheet(&view)){
            rest_abort_hold(&rest_hold);rest_abort_hold(&remote_rest_hold);audio_rest_fill(false);
            if(view.rest_progress||view.rest_arc_progress){view.rest_progress=view.rest_arc_progress=0;dirty=true;}
            /* Foreground owns ALL actions, not just touches. Never open a notch,
               rest screen, diagnostics or sidebar behind a confirmation. */
            if(ir.visible&&(ir.clicked||ir.held||ir.grab_block||ir.grabbing)&&!gamepad_action)buttons&=~VPAD_BUTTON_A;
            if(ir.visible&&(ir.grab_block||ir.grabbing)&&!gamepad_action)buttons&=~VPAD_BUTTON_B;
            uint32_t sheet_keys=buttons&(VPAD_BUTTON_A|VPAD_BUTTON_B|VPAD_BUTTON_X|VPAD_BUTTON_Y|VPAD_BUTTON_L|VPAD_BUTTON_R|VPAD_BUTTON_UP|VPAD_BUTTON_DOWN|VPAD_BUTTON_LEFT|VPAD_BUTTON_RIGHT);
            const bool busy=drive_view()->busy || lan_transfer_active() || send_queue_busy() ||
                file_browser_view()->loading || saves_background_busy() || audio_picker_busy();
            const bool notes_before=view.update_notes_full;
            const bool notes_tab=view.update_notes_current;
            dirty|=update_input(hit,sheet_keys,&network,&ac,busy);
            /* Only the foreground note reader may consume a physical held key.
               Keep the selected controller's latest valid sample, not stale IR
               position or button-trigger repeats. Switching tabs or touching
               the document requires a fresh D-pad edge. */
            if(notes_before&&view.update_notes_full&&notes_tab==view.update_notes_current){
                const uint32_t vertical=VPAD_BUTTON_UP|VPAD_BUTTON_DOWN;
                const int ch=active_controller_channel;
                const bool gamepad=active_controller_kind==CC_PAD_GAMEPAD;
                const int source=gamepad?0:ch>=0&&ch<4?ch+1:-1;
                uint32_t held=gamepad?gamepad_note_held:
                    source>0&&external_seen[ch]&&scroll_now>=external_seen[ch]&&scroll_now-external_seen[ch]<REST_INPUT_STALE_MS?
                    external_note_held[ch]:0;
                if(hit!=UI_NONE||(sheet_keys&~vertical))held=0;
                const int direction=held==VPAD_BUTTON_UP?-1:held==VPAD_BUTTON_DOWN?1:0;
                ui_update_notes_hold(&view,scroll_now,source,direction,(sheet_keys&vertical)==held&&held!=0);
            }else ui_update_notes_hold(&view,scroll_now,-1,0,false);
            hit=UI_NONE;buttons=0;action_plus=false;touch_rest_held=false;
            goto update_modal_workers;
        }
        if(view.rest_sleep_prompt){
            if(!view.resting||hit==UI_REST_SLEEP_CANCEL||(buttons&VPAD_BUTTON_B)){
                view.rest_sleep_prompt=false;audio_play(SOUND_BACK);dirty=true;
            }else{
                if(buttons&(VPAD_BUTTON_LEFT|VPAD_BUTTON_RIGHT))view.rest_sleep_choice=(buttons&VPAD_BUTTON_RIGHT)?1:0;
                if(hit==UI_REST_SLEEP_KEEP)view.rest_sleep_choice=0;
                if(hit==UI_REST_SLEEP_DISCONNECT)view.rest_sleep_choice=1;
                if(hit==UI_REST_SLEEP_KEEP||hit==UI_REST_SLEEP_DISCONNECT||(buttons&VPAD_BUTTON_A)){
                    view.rest_sleep_disconnect=view.rest_sleep_choice!=0;
                    VPADLcdMode mode;
                    view.rest_display_error=!gamepad_live||VPADGetLcdMode(VPAD_CHAN_0,&mode)!=0||mode!=VPAD_LCD_ON;
                    view.rest_sleep_prompt=false;
                    if(!view.rest_display_error){rest_display_close(&view.rest_display,controller_now);audio_play(SOUND_BACK);}
                    else audio_play(SOUND_ERROR);
                }
                if(hit!=UI_NONE||buttons)dirty=true;
            }
            hit=UI_NONE;buttons=0;goto update_input_finished;
        }
        if(graphics) {
            const uint64_t display_now=OSTicksToMilliseconds(OSGetSystemTime());
            RestDisplay *display=&view.rest_display;
            const RestPowerAction power=rest_power_action(display,view.resting,
                view.queue_open || view.offer_open || view.rest_rockola || view.rest_controller_menu || view.rest_order_phase,
                gamepad_chord,gamepad_live && (hit==UI_REST_SLEEP||external_lcd_request));
            const bool active_display=display->phase!=REST_DISPLAY_LIVE;
            const bool lcd_trigger_released=pad_sample && !(pad.hold&lcd_chord) && !pad.tpNormal.touched;
            if(!view.resting && (active_display || rest_lcd_owned)) {
                if(rest_wake_gamepad(&rest_lcd_owned))*display=(RestDisplay){0};
                dirty=true;
            } else if(display->phase==REST_DISPLAY_CLOSING) {
                if(power==REST_POWER_WAKE) {
                    rest_display_open(display,display_now);
                    dirty=true;
                } else if(rest_display_can_sleep(display,lcd_trigger_released)) {
                    /* STANDBY auto-wakes from any key; OFF can only be undone by software. */
                    if(VPADSetLcdMode(VPAD_CHAN_0,VPAD_LCD_OFF)==0) {
                        rest_lcd_owned=true;
                        rest_display_query=display_now;
                        display->phase=REST_DISPLAY_ASLEEP;
                        if(rest_controller_auto_allowed(view.rest_sleep_disconnect,true,gamepad_live,
                              view.queue_open||view.offer_open||view.transfer.page!=TRANSFER_NONE)){
                            unsigned mask=rest_probe_controllers(&view);
                            /* One pass only: a later user reconnect remains intentional. */
                            for(unsigned ch=0;ch<4;++ch)if(mask&(1u<<ch))rest_disconnect_controller(ch,gamepad_live);
                        }
                    } else {
                        view.rest_display_error=true;
                        rest_display_open(display,display_now);
                    }
                    dirty=true;
                } else if(display_now-display->changed_ms>=REST_DISPLAY_MAX_WAIT_MS) {
                    view.rest_display_error=true;
                    rest_display_open(display,display_now);
                    dirty=true;
                }
            } else if(display->phase==REST_DISPLAY_ASLEEP && power==REST_POWER_WAKE) {
                if(rest_wake_gamepad(&rest_lcd_owned)) {
                    view.rest_display_error=false;
                    rest_display_open(display,display_now);
                } else view.rest_display_error=true;
                dirty=true;
            } else if(display->phase==REST_DISPLAY_OPENING) {
                if(display_now-display->changed_ms>=REST_DISPLAY_OPEN_MS) {
                    *display=(RestDisplay){0};
                    dirty=true;
                }
            } else if(power==REST_POWER_SLEEP) {
                VPADLcdMode mode;
                view.rest_display_error=VPADGetLcdMode(VPAD_CHAN_0,&mode)!=0 || mode!=VPAD_LCD_ON;
                if(!view.rest_display_error) {
                    if(rest_probe_controllers(&view)){
                        view.rest_sleep_prompt=true;view.rest_sleep_choice=view.rest_disconnect_on_sleep?1u:0u;
                        view.rest_sleep_disconnect=false;audio_play(SOUND_OPEN);
                    }else{
                        view.rest_sleep_disconnect=false;rest_display_close(display,display_now);audio_play(SOUND_BACK);
                    }
                }
                dirty=true;
            }
            if(rest_display_update_wake_hint(display,view.resting,vpad_plus_held || wiimote_plus_held,display_now))dirty=true;
            if(view.resting&&rest_lcd_chord_latched)
                buttons=(buttons&~lcd_chord)|(external_buttons&lcd_chord);
            if(view.rest_sleep_prompt){hit=UI_NONE;buttons=0;goto update_input_finished;}
            if(power!=REST_POWER_NONE || (gamepad_chord && display->phase==REST_DISPLAY_OPENING)){
                if(hit==UI_REST_SLEEP)hit=UI_NONE;
            }
        }
        if(graphics) {
            /* Do not take over + inside keyboards, destructive confirmations or overlays. */
            const bool media_foreground=view.gallery && view.media_detail && !view.settings_open;
            const bool can_rest = !view.music_exit_prompt && !view.setup.active && !view.drop_plan && !view.alerts_modal && !(view.settings_open && view.settings_page==UI_NOTCH_PREVIEW_PAGE) && view.rest_display.phase==REST_DISPLAY_LIVE && !view.rest_pour_started && !view.queue_open && !view.rest_controller_menu && !view.rest_sleep_prompt && !view.rest_order_phase &&
                !view.offer_open && !view.delete_dialog && (!view.target || media_foreground) && !view.lan_ip_open &&
                (!view.saved || !view.save_search) && (!view.cloud || (!view.drive_rename_open && !view.upload_prompt_step)) &&
                (!view.files_open || !view.file_delete) && (!view.settings_open || !view.music_remove) &&
                view.transfer.page==TRANSFER_NONE && !(view.settings_open && (view.settings_page==UI_UPDATE_PAGE||
                    (view.settings_page==UI_HELP_PAGE&&view.help.keyboard))) &&
                (view.resting || !audio_picker_busy());
            const OSTime rest_now=OSGetSystemTime();
            const uint64_t rest_ms=OSTicksToMilliseconds(rest_now);
            const RestInput rest=rest_input(&rest_hold,rest_ms,
                can_rest && (view.resting || !action_plus),
                gamepad_plus,vpad_plus_held,gamepad_plus_release,
                fresh_touch && touch_rest_held,touch_rest_held);
            static unsigned last_external_plus_epoch;
            if(last_external_plus_epoch!=external_plus_epoch){
                if(remote_rest_hold.source==1)remote_rest_hold=(RestHold){0};
                last_external_plus_epoch=external_plus_epoch;
            }
            const RestInput remote_rest=rest_input(&remote_rest_hold,rest_ms,can_rest && !gamepad_action,
                wiimote_plus_pressed,wiimote_plus_held,wiimote_plus_released,
                false,false);
            if(rest.mute_plus || remote_rest.mute_plus)buttons &= ~VPAD_BUTTON_PLUS;
            if(remote_rest.short_plus && !view.resting && external_plus_kind!=CC_PAD_REMOTE)
                buttons|=VPAD_BUTTON_PLUS;
            if(!remote_rest.mute_plus && wiimote_plus_pressed && external_plus_kind!=CC_PAD_REMOTE && !gamepad_action)
                buttons|=VPAD_BUTTON_PLUS;
            if(rest.short_plus && !view.resting)buttons |= VPAD_BUTTON_PLUS;
            /* One idempotent voice, armed only after a short intentional
             * hold. Early release, canceled gesture or disconnect is silent. */
            audio_rest_fill(!(rest.enter || remote_rest.enter) &&
                (rest_audio_ready(&rest_hold,&rest,rest_ms) ||
                 rest_audio_ready(&remote_rest_hold,&remote_rest,rest_ms)));
            const unsigned hold_progress=rest.progress>remote_rest.progress?rest.progress:remote_rest.progress;
            view.rest_arc_progress=rest.arc_progress>remote_rest.arc_progress?rest.arc_progress:remote_rest.arc_progress;
            if(hold_progress!=view.rest_progress) {
                view.rest_progress=hold_progress;
                if(!ui_accelerated())dirty=true;
            }
            if(rest.enter || remote_rest.enter) {
                view.rest_pour_started=rest_now;
                view.rest_pour_switched=false;
                view.workspace_nav=false;
                audio_play(SOUND_REST_POUR);
                dirty=true;
            }
            if(view.rest_pour_started) {
                uint64_t elapsed=OSTicksToMilliseconds(rest_now-view.rest_pour_started);
                if(elapsed>=450 && !view.rest_pour_switched) {
                    view.resting=!view.resting;
                    audio_rest_mode(view.resting);
                    if(!view.resting){
                        if(audio_picker_scanning() && !audio_picker_rockola_pending())audio_picker_cancel();
                        view.rest_rockola=false;view.rest_volume_open=false;view.rest_seek_open=false;view.rest_order_phase=0;view.rest_controller_menu=false;view.rest_disconnect_target=0;
                        view.rest_volume_tap=0;view.rest_music_notice[0]=0;
                    }
                    if(view.resting){
                        view.rest_started=rest_now;view.rest_display_error=false;
                        rest_apply_entry_preference(&view,gamepad_live,rest_ms);
                    }
                    else if(view.gallery_full) view.gallery_controls_until=(uint64_t)(rest_now+OSMillisecondsToTicks(1500));
                    view.rest_pour_switched=true;
                    dirty=true;
                }
                if(elapsed>=900){view.rest_pour_started=0;dirty=true;}
                buttons=0;hit=UI_NONE;
            }
            if(hit==UI_REST_HOLD || hit==UI_REST_RESUME)hit=UI_NONE;
        }

        update_modal_workers:
        if (!link_job.active && closing_count &&
            start_link(DISCONNECT_LINK, 0, &closing[closing_count - 1])) --closing_count;
        bool client_probe_active = false, probe_visual_active = false;
        for (size_t i = 0; i < CONNECTION_LIMIT; ++i) {
            const OutboundLink *link = &outbound[i];
            client_probe_active |= link->client_test_start != 0;
            if (!link->probe_started || !link->probe_ended) continue;
            const OSTime far_end = link->probe_started + OSMillisecondsToTicks(PROBE_LEG_MS + PROBE_HOLD_MS);
            const OSTime turnaround = far_end > link->probe_ended ? far_end : link->probe_ended;
            probe_visual_active |= now < turnaround + OSMillisecondsToTicks(PROBE_LEG_MS + PROBE_TAIL_MS);
        }
        if (!link_job.active && !client_probe_active && !probe_visual_active && !closing_count) {
            for (size_t i=0;i<LAN_MAX_SERVERS;++i) {
                OutboundLink *link=&outbound[i];
                if(!link->probe_request[0] || !link->device.port || link->disconnected || link->retries)continue;
                if(OSGetSystemTime()-link->probe_request_time>=OSMillisecondsToTicks(4500)) {
                    link->probe_request[0]=0;continue;
                }
                if(start_link_assisted(TEST_LINK,i,&link->device,link->probe_request)) {
                    snprintf(link->last_probe_request,sizeof(link->last_probe_request),"%s",link->probe_request);
                    link->probe_request[0]=0;link->manual_test=false;
                    inbox_probe_job(&link->device,false,false,-1);
                    link->probe_started=OSGetSystemTime();link->probe_ended=0;link->probe_reveal=0;link->probe_ok=false;
                    dirty=true;
                }
                break;
            }
            for (size_t i = 0; !link_job.active && i < CONNECTION_LIMIT; ++i) {
                OutboundLink *link = &outbound[i];
                if (!link->device.port || link->disconnected || !link->manual_test) continue;
                if (link->device.client_only) {
                    if (!lan_host_probe_begin(&link->device)) {
                        link->manual_test=false;
                        link->probe_started=0;
                        link->probe_ended=now;
                        link->probe_ms=-1;
                        link->probe_ok=false;
                        link->probe_reveal=now;
                        dirty=true;
                        break;
                    }
                    link->client_test_start=OSGetSystemTime();
                    client_probe_active=true;
                    transfer_feedback(SOUND_START);
                } else if (!start_link(TEST_LINK, i, &link->device)) {
                    break;
                }
                link->manual_test = false;
                inbox_probe_job(&link->device,false,false,-1);
                link->probe_started = OSGetSystemTime();
                link->probe_ended = 0;
                link->probe_reveal = 0;
                link->probe_ok = false;
                dirty = true;
                break;
            }
        }
        if (!link_job.active && !client_probe_active && !view.target) for (size_t i = 0; i < LAN_MAX_SERVERS; ++i) {
            OutboundLink *link = &outbound[i];
            if (!link->device.port || link->retries > 3 || OSGetSystemTime() < link->heartbeat) continue;
            if (!start_link(link->retries ? RECOVER_LINK : CHECK_LINK, i, &link->device))
                link->heartbeat = OSGetSystemTime() + OSMillisecondsToTicks(HEARTBEAT_MS);
            break;
        }

#ifdef CREAM_PERF
        if(profile_modifier && (buttons&VPAD_BUTTON_ZR)) {
            perf_toggle(sd?WHBGetSdCardMountPath():NULL,ui_backend());
            dirty=true;buttons=0;hit=UI_NONE;
        }
#endif
        /* Notification UI is a sibling, not a dock tab. A bell tap toggles it
           without changing the dock's expansion, selection, or focus. */
        if(view.drop_plan){
            static OSTime drop_metrics_at;
            if(hit!=UI_NONE||buttons){drop_input(hit,buttons,outbound,closing,&closing_count,&lan_enabled,&listener_ready);dirty=true;}
            else if(!drop_metrics_at||now-drop_metrics_at>=OSMillisecondsToTicks(500)){
                drop_metrics_at=now;dirty|=drop_refresh(&drop_pending);
            }
            hit=UI_NONE;buttons=0;
        }
        const bool sim_alerts=view.settings_open && view.settings_page==UI_NOTCH_PREVIEW_PAGE;
        if(inbox_delete_tick(OSTicksToMilliseconds(OSGetSystemTime()),sim_alerts))dirty=true;
        if(sim_alerts && !(view.inbox_demo.retried&(1u<<SAMPLE_ERROR_LAN)) &&
           !view.notch_preview_probe_peer && view.notch_preview_probe &&
           OSGetSystemTime()-view.notch_preview_probe>=OSMillisecondsToTicks(PROBE_LEG_MS*2+PROBE_HOLD_MS+PROBE_TAIL_MS)){
            view.inbox_demo.retried|=1u<<SAMPLE_ERROR_LAN;dirty=true;
        }
        if(inbox_probe_tick(sim_alerts,outbound))dirty=true;
        if(!view.offer_open && !view.delete_dialog && !view.update_confirm && !view.update_notes_full && !view.music_remove &&
           (hit==UI_DOCK_ALERTS || (sim_alerts && hit==UI_NOTCH_DEMO_ALERT))){
            if(view.inbox.exit_ms)inbox_delete(sim_alerts);
            view.alerts_modal=!view.alerts_modal;
            view.issue_actions=false;
            if(view.alerts_modal){view.alerts_cursor=0;view.inbox=(NoticeNav){.col=NC_MENU};}
            audio_play(view.alerts_modal?SOUND_OPEN:SOUND_BACK);dirty=true;
            hit=UI_NONE;buttons=0;
        }
        if(view.alerts_modal && !view.offer_open){
            if(external_nunchuk_notch&&(buttons&VPAD_BUTTON_MINUS)){
                /* Notifications are a sibling modal, not a target for minus.
                 * Close an already-open notch beneath it, leaving the inbox
                 * open and preserving its own selection/confirmation. */
                if(sim_alerts&&view.notch_preview_level){view.notch_preview_level=0;view.notch_preview_changed=OSGetSystemTime();dirty=true;}
                else if(!sim_alerts&&view.queue_open){
                    view.queue_open=view.dock_details=view.queue_detail=false;
                    view.dock_close_confirm=view.dock_stop_confirm=view.dock_show_ip=false;
                    view.dock_focus=view.dock_link_focus=view.dock_transfer_focus=-1;dirty=true;
                }
                hit=UI_NONE;buttons=0;
            }
            if(hit!=UI_NONE||buttons) {
                inbox_input(hit,buttons,sim_alerts,outbound,nearby,nearby_count,closing,&closing_count);
                dirty=true;
            }
            buttons=0;hit=UI_NONE;
        }
        /* Dedicated preview consumes every interaction before the real notch,
         * LAN actions, global shortcuts or queue handlers can inspect it. */
        if(view.settings_open && view.settings_page==UI_NOTCH_PREVIEW_PAGE && !view.offer_open && !view.delete_dialog){
            const OSTime now=OSGetSystemTime();
            if(hit==UI_BACK || (buttons&VPAD_BUTTON_B)){
                if(view.notch_preview_level){view.notch_preview_level=0;view.notch_preview_changed=now;}
                else {view.settings_page=11;view.settings_selected=UI_NOTCH_PREVIEW_OPTION;view.notch_preview_pinned=false;audio_play(SOUND_BACK);}
                dirty=true;
            }else if(!view.notch_preview_level && (hit==UI_NOTCH_DEMO_PREV || hit==UI_NOTCH_DEMO_NEXT || (buttons&(VPAD_BUTTON_L|VPAD_BUTTON_R)))){
                unsigned step=(hit==UI_NOTCH_DEMO_PREV||(buttons&VPAD_BUTTON_L))?NOTCH_PREVIEW_SCENARIOS-1:1;
                memset(view.demo_alert_outcome,0,sizeof(view.demo_alert_outcome));view.inbox_demo=(NoticeDemo){0};
                view.preview_halted=false;view.notch_preview_scenario=(view.notch_preview_scenario+step)%NOTCH_PREVIEW_SCENARIOS;
                view.notch_preview_started=now;view.notch_preview_pinned=false;
                view.notch_preview_peer=view.notch_preview_transfer=0;view.notch_preview_focus=-1;
                view.notch_preview_paused=view.notch_preview_cancelled=view.notch_preview_priority=view.notch_preview_ips=view.notch_preview_disconnected=0;
                view.notch_preview_probe=view.notch_preview_pinned_key=0;
                memset(view.notch_preview_pause_tick,0,sizeof(view.notch_preview_pause_tick));
                view.notch_preview_completed=0;preview_reset(&view.preview_queue,OSTicksToMilliseconds(view.notch_preview_started));
                memset(view.notch_preview_pause_total,0,sizeof(view.notch_preview_pause_total));
                view.notch_preview_tab=view.notch_preview_scenario==2?DOCK_TRANSFERS:view.notch_preview_scenario==3?DOCK_DOWNLOADS:DOCK_LINKS;
                audio_play(SOUND_TAB);dirty=true;
            }else if(!view.notch_preview_level && view.notch_preview_scenario>=2 &&
                     (hit==UI_DEMO_FREEZE || (buttons&VPAD_BUTTON_X))){
                view.preview_halted=!view.preview_halted;
                view.preview_queue.last_ms=OSTicksToMilliseconds(now);
                view.notch_preview_changed=now;dirty=true;audio_play(SOUND_TAB);
            }else if(hit==UI_NOTCH_DEMO_PLAY || (buttons&VPAD_BUTTON_MINUS)){
                if(ui_dock_allows_expansion() && (view.notch_preview_level || ui_dock_has_content(ui_inbox_model(&view)))){
                    view.notch_preview_level=view.notch_preview_level?0:1;
                    if(view.notch_preview_level&&view.notch_preview_tab==DOCK_ALERTS)view.notch_preview_tab=ui_notch_preview_step(&view,1);
                    view.notch_preview_changed=now;dirty=true;
                }
            }else if(view.notch_preview_level && (hit==UI_DOCK_DETAILS || (buttons&VPAD_BUTTON_ZR)) && view.notch_preview_tab!=DOCK_ALERTS){
                if(ui_dock_allows_expansion() && ui_dock_has_content(ui_inbox_model(&view))){
                    view.notch_preview_level=view.notch_preview_level==2?1:2;view.notch_preview_focus=-1;
                    view.notch_preview_changed=now;dirty=true;
                }
            }else if(hit==UI_NOTCH_DEMO_ALERT){
                if(ui_dock_allows_expansion()){
                    view.alerts_modal=true;view.alerts_cursor=0;view.inbox=(NoticeNav){.col=NC_MENU};
                    audio_play(SOUND_TAB);dirty=true;
                }
            }else if(hit==UI_NOTCH_DEMO_PIN || (hit<=UI_DOCK_PIN_ROW0&&hit>=UI_DOCK_PIN_ROW3) ||
                      ((buttons&VPAD_BUTTON_Y) && !(view.notch_preview_level==2 && view.notch_preview_tab==DOCK_LINKS))){
                if(hit<=UI_DOCK_PIN_ROW0&&hit>=UI_DOCK_PIN_ROW3){
                    unsigned visible=view.notch_preview_level==2?2:3;
                    size_t first=ui_scroll_dock_base(view.notch_preview_transfer<visible?0:view.notch_preview_transfer-visible+1);
                    view.notch_preview_transfer=first+(size_t)(UI_DOCK_PIN_ROW0-hit);
                }
                uint64_t key=ui_notch_preview_transfer_key(&view,hit==UI_NOTCH_DEMO_PIN||!view.notch_preview_level);
                if(key){
                    view.notch_preview_pinned_key=view.notch_preview_pinned_key==key?0:key;
                    view.notch_preview_pinned=view.notch_preview_pinned_key!=0;
                    audio_play(view.notch_preview_pinned?SOUND_MARK:SOUND_UNMARK);dirty=true;
                }
            }else if(hit==UI_DOCK_LINKS||hit==UI_DOCK_QUEUE||hit==UI_DOCK_DOWNLOADS){
                unsigned old_tab=view.notch_preview_tab;
                view.notch_preview_tab=hit==UI_DOCK_QUEUE?DOCK_TRANSFERS:hit==UI_DOCK_DOWNLOADS?DOCK_DOWNLOADS:DOCK_LINKS;
                view.notch_preview_direction=view.notch_preview_tab<old_tab?1:-1;
                view.notch_preview_transfer=0;view.notch_preview_focus=-1;view.notch_preview_changed=now;
                audio_play(SOUND_TAB);dirty=true;
            }else if(view.notch_preview_level && (hit==UI_NOTCH_DEMO_TAB_PREV||hit==UI_NOTCH_DEMO_TAB_NEXT||
                     (buttons&(VPAD_BUTTON_L|VPAD_BUTTON_R)))){
                view.notch_preview_direction=(hit==UI_NOTCH_DEMO_TAB_PREV||(buttons&VPAD_BUTTON_L))?-1:1;
                view.notch_preview_tab=ui_notch_preview_step(&view,view.notch_preview_direction);
                view.notch_preview_transfer=0;view.notch_preview_focus=-1;view.notch_preview_changed=now;
                audio_play(SOUND_TAB);dirty=true;
            }else if(view.notch_preview_level && view.notch_preview_tab==DOCK_LINKS){
                size_t peers=ui_notch_preview_peer_count(&view);
                if(!peers)view.notch_preview_peer=0;
                else if(view.notch_preview_peer>=peers)view.notch_preview_peer=peers-1;
                size_t first=ui_scroll_dock_base(view.notch_preview_peer<2?0:view.notch_preview_peer-1);
                if(hit>=0&&(size_t)hit<peers){view.notch_preview_peer=(size_t)hit;view.notch_preview_focus=-1;}
                bool detail=view.notch_preview_level==2;
                int dx=(buttons&VPAD_BUTTON_LEFT)?-1:(buttons&VPAD_BUTTON_RIGHT)?1:0;
                int dy=(buttons&VPAD_BUTTON_UP)?-1:(buttons&VPAD_BUTTON_DOWN)?1:0;
                if(detail && view.notch_preview_focus>=0 && view.notch_preview_focus<DOCK_SESSION_IP && dy &&
                   ((dy<0 && view.notch_preview_peer)||(dy>0 && view.notch_preview_peer+1<peers))){
                    view.notch_preview_peer=dy<0?view.notch_preview_peer-1:view.notch_preview_peer+1;
                }else if(detail && (view.notch_preview_focus>=0 || dx>0) && (dx||dy)){
                    if(view.notch_preview_focus==DOCK_PEER_TEST&&dx<0)view.notch_preview_focus=-1;
                    else view.notch_preview_focus=ui_preview_peer_move(&view,view.notch_preview_focus,dx,dy);
                }else{
                    if(dy<0&&view.notch_preview_peer)--view.notch_preview_peer;
                    if(dy>0&&view.notch_preview_peer+1<peers)++view.notch_preview_peer;
                }
                if(detail){
                    const int starts[]={UI_DOCK_PEER_IP_ROW0,UI_DOCK_CARD_TEST0,UI_DOCK_CARD_DROP0};
                    const int actions[]={UI_DOCK_PEER_IP,UI_TEST_LINK,UI_DROP_LINK};
                    for(unsigned i=0;i<3;++i)if(hit<=starts[i] && hit>starts[i]-2){
                        size_t target=first+(size_t)(starts[i]-hit);hit=UI_NONE;
                        if(target<peers){view.notch_preview_peer=target;view.notch_preview_focus=-1;hit=actions[i];}break;
                    }
                    if(hit==UI_NONE && (buttons&VPAD_BUTTON_A) && view.notch_preview_focus>=0)
                        hit=ui_preview_peer_action(&view,view.notch_preview_focus);
                }
                unsigned id=preview_peer_id(view.notch_preview_scenario,view.notch_preview_disconnected,view.notch_preview_peer);
                if(detail && peers && (hit==UI_ALL || (buttons&VPAD_BUTTON_Y))){
                    demo_drop_all_open();
                }else if(detail && (hit==UI_DROP_LINK || (buttons&VPAD_BUTTON_X)) && id<PREVIEW_PEER_LIMIT &&
                   !(view.notch_preview_disconnected&(1u<<id))){
                    demo_drop_open(id);
                }else if(id<PREVIEW_PEER_LIMIT && (hit==UI_DOCK_PEER_IP||(buttons&VPAD_BUTTON_STICK_R))){
                    if(!view.lan_private_ips)view.notch_preview_ips^=1u<<id;
                }else if(id<PREVIEW_PEER_LIMIT && (hit==UI_NOTCH_DEMO_TEST||hit==UI_TEST_LINK||
                        (hit==UI_NONE && (buttons&VPAD_BUTTON_A))) &&
                        (!view.notch_preview_probe||now-view.notch_preview_probe>=OSMillisecondsToTicks(PROBE_LEG_MS*2+PROBE_HOLD_MS+PROBE_TAIL_MS))){
                    view.notch_preview_probe_peer=id;view.notch_preview_probe=now;audio_play(SOUND_SEARCH);
                }
                dirty=dirty||hit!=UI_NONE||buttons;
            }else if(view.notch_preview_level&&(view.notch_preview_tab==DOCK_DOWNLOADS||view.notch_preview_tab==DOCK_TRANSFERS)){
                size_t count=ui_notch_preview_transfer_count(&view);
                if(hit>=0&&(size_t)hit<count){view.notch_preview_transfer=(size_t)hit;view.notch_preview_focus=-1;}
                if(buttons&VPAD_BUTTON_UP){if(view.notch_preview_transfer)--view.notch_preview_transfer;view.notch_preview_focus=-1;}
                if(buttons&VPAD_BUTTON_DOWN){if(view.notch_preview_transfer+1<count)++view.notch_preview_transfer;view.notch_preview_focus=-1;}
                if(view.notch_preview_level==2 && (buttons&VPAD_BUTTON_RIGHT)){for(int i=view.notch_preview_focus+1;i<4;++i)if(ui_notch_preview_transfer_action(&view,i)!=UI_NONE){view.notch_preview_focus=i;break;}}
                if(buttons&VPAD_BUTTON_LEFT){int i=view.notch_preview_focus-1;while(i>=0&&ui_notch_preview_transfer_action(&view,i)==UI_NONE)--i;view.notch_preview_focus=i;}
                if((buttons&VPAD_BUTTON_A)&&view.notch_preview_focus>=0)hit=ui_notch_preview_transfer_action(&view,view.notch_preview_focus);
                unsigned bit=ui_notch_preview_transfer_bit(&view);
                if(bit&&hit==UI_DOCK_TRANSFER_PAUSE){
                    view.notch_preview_paused^=bit;view.notch_preview_focus=-1;audio_play(SOUND_ACCEPT);
                }
                if(bit&&hit==UI_DOCK_TRANSFER_PRIORITY){
                    unsigned i=0;while(i<6 && bit!=(1u<<i))++i;
                    if(i<6){preview_front(&view.preview_queue,i,view.notch_preview_completed|view.notch_preview_cancelled,
                                          &view.notch_preview_paused,&view.notch_preview_priority);
                            view.notch_preview_transfer=0;view.notch_preview_focus=-1;audio_play(SOUND_ACCEPT);}
                }
                if(bit&&hit==UI_DOCK_TRANSFER_CANCEL){
                    uint64_t key=ui_notch_preview_transfer_key(&view,false);
                    view.notch_preview_cancelled|=bit;view.notch_preview_focus=-1;
                    if(key==view.notch_preview_pinned_key){view.notch_preview_pinned_key=0;view.notch_preview_pinned=false;}
                    if(view.notch_preview_transfer&&view.notch_preview_transfer+1>=count)--view.notch_preview_transfer;
                    if(count<=1){view.notch_preview_transfer=0;view.notch_preview_tab=ui_notch_preview_step(&view,1);
                        if(!ui_notch_preview_transfer_count(&view)&&!ui_notch_preview_peer_count(&view))view.notch_preview_level=0;}
                    audio_play(SOUND_BACK);
                }
                if(hit==UI_DOCK_PIN_ROW0){
                    uint64_t key=ui_notch_preview_transfer_key(&view,false);
                    view.notch_preview_pinned_key=view.notch_preview_pinned_key==key?0:key;
                    view.notch_preview_pinned=view.notch_preview_pinned_key!=0;
                }
                dirty=dirty||hit!=UI_NONE||buttons;
            }else if(!view.notch_preview_level){
                if(hit>=0 && hit<8)view.settings_selected=(unsigned)hit;
                else if(buttons&(VPAD_BUTTON_UP|VPAD_BUTTON_DOWN|VPAD_BUTTON_LEFT|VPAD_BUTTON_RIGHT)){
                    int step=buttons&VPAD_BUTTON_UP?-2:buttons&VPAD_BUTTON_DOWN?2:buttons&VPAD_BUTTON_LEFT?-1:1;
                    view.settings_selected=(view.settings_selected+8+step)%8;audio_play(SOUND_TAB);dirty=true;
                }
                if((hit>=0&&hit<8)||(buttons&VPAD_BUTTON_A)){
                    bool ok=ui_toggle_notch_setting(sd?WHBGetSdCardMountPath():NULL,(unsigned)view.settings_selected);
                    if(!ui_dock_allows_expansion())view.notch_preview_level=0;
                    audio_play(ok?SOUND_ACCEPT:SOUND_KEY);dirty=true;
                }
            }
            buttons=0;hit=UI_NONE;
        }

        int rail=ui_workspace_section(&view);
        if(rail<0 || view.queue_open)view.workspace_nav=false;
        const bool rail_touch=rail>=0 && hit<=UI_NAV0 && hit>=UI_NAV0-7;
        if(rail>=0 && !view.queue_open && !view.update_notes_full && !sim_alerts && !view.alerts_modal && !view.update_confirm && !view.music_remove && hit!=UI_QUEUE && hit!=UI_DOCK_ALERTS && !(buttons&VPAD_BUTTON_MINUS) &&
           (rail_touch || view.workspace_nav || hit==UI_DRAWER_TOGGLE || (buttons&VPAD_BUTTON_ZL))) {
            int choose=-1;
            if(rail_touch)choose=UI_NAV0-hit;
            else if(!view.workspace_nav){view.workspace_nav=true;view.workspace_cursor=(unsigned)rail;}
            else if(hit==UI_DRAWER_TOGGLE || (buttons&VPAD_BUTTON_ZL) || (!ui_drawer_enabled() && (buttons&VPAD_BUTTON_B)))view.workspace_nav=false;
            else if(buttons&VPAD_BUTTON_A)choose=(int)view.workspace_cursor;
            else if(buttons&VPAD_BUTTON_UP)view.workspace_cursor=(view.workspace_cursor+7)%8;
            else if(buttons&VPAD_BUTTON_DOWN)view.workspace_cursor=(view.workspace_cursor+1)%8;
            if(choose>=0 && view.settings_open && view.settings_page==UI_MUSIC_CUSTOM_PAGE){
                dirty|=ui_music_custom_request_exit(&view,(unsigned)choose+1u);
            }else if(choose>=0) {
                const int sections[]={UI_HOME,UI_LOCAL,UI_CLOUD,UI_SAVED,UI_FILES,UI_GALLERY,UI_HISTORY,UI_SETTINGS};
                view.workspace_nav=ui_drawer_enabled();
                if(view.queue_open){view.queue_open=false;view.dock_details=false;}
                view.workspace_cursor=(unsigned)choose;
                if(choose==7) {
                    view.settings_open=true;view.settings_page=view.cache_page=0;view.settings_selected=0;
                    view.music_count=audio_list_tracks();
                    view.settings_notice[0]=0;
                } else if(choose!=rail){
                    view.settings_open=false;
                    open_section(sections[choose]);
                }
                audio_play(SOUND_TAB);
            }
            if(hit!=UI_NONE || buttons)dirty=true;
            hit=UI_NONE;buttons=0;
        }

        if (!view.resting && !view.music_remove && !view.music_exit_prompt && !(view.settings_open && (view.settings_page==UI_UPDATE_PAGE||
            (view.settings_page==UI_HELP_PAGE&&view.help.keyboard))) &&
            !(view.cloud_workspace && drive_view()->linked) && (buttons & VPAD_BUTTON_PLUS) && !action_plus && !view.queue_open && !view.lan_ip_open && !(view.gallery&&view.media_detail) && !view.save_search && !view.drive_rename_open && !view.history) {
            if(view.settings_open && view.settings_page==UI_MUSIC_CUSTOM_PAGE){
                ui_music_custom_request_exit(&view,1u);
            }else{
                view.offer_open = view.queue_open = view.settings_open = false;
                view.target = NULL;
                view.connections_open = false;
                view.transfer.page = TRANSFER_NONE;
                open_section(UI_HOME);
            }
            dirty = true;
            hit = UI_NONE;
            buttons = 0;
        }
        if ((buttons & VPAD_BUTTON_MINUS) && !view.offer_open && !view.update_confirm && !view.update_notes_full && !view.music_remove&&!view.music_exit_prompt) {
            hit = UI_QUEUE;
            buttons &= ~VPAD_BUTTON_MINUS;
            if(external_nunchuk_notch)buttons=0;
        }

        if(!view.offer_open && !view.delete_dialog &&
            (hit==UI_DOCK_PIN_HEADER || (hit<=UI_DOCK_PIN_ROW0 && hit>=UI_DOCK_PIN_ROW3))) {
            if(ui_toggle_transfer_pin(&view,hit==UI_DOCK_PIN_HEADER?-1:UI_DOCK_PIN_ROW0-hit)) {
                audio_play(view.notch_pinned?SOUND_MARK:SOUND_UNMARK);
                dirty=true;
            }
            buttons=0;hit=UI_NONE;
        }
        if (!view.offer_open && !view.delete_dialog && !view.update_confirm && !view.music_remove &&
            ((view.queue_open || (ui_dock_allows_expansion() && ui_dock_has_content(&view))) && hit==UI_QUEUE)) {
            view.workspace_nav = false;
            view.dock_show_ip = false;
            view.queue_open = !view.queue_open;
            view.dock_close_confirm = view.dock_stop_confirm = false;
            view.dock_link_focus=-1;
            view.queue_detail = false;
            view.queue_notice[0] = 0;
            if (view.queue_open) {
                dock_had_live_content=false;
                view.dock_tab = ui_dock_step(&view,DOCK_ALERTS,1);
                view.dock_details = false;
                view.dock_focus = -1;
                view.dock_peer = 0;
                view.dock_transfer=0;view.dock_transfer_focus=-1;view.dock_transfer_key=ui_dock_transfer_key(&view);
                view.queue_selected = view.queue_cursor = 0;
                for (size_t i = 0; i < queue_view.count; ++i) {
                    SendState state = queue_view.rows[i].state;
                    if (state == PACKING || state == UPLOADING || state == RECONNECTING || state == QUEUED) {
                        view.queue_selected = i;
                        view.queue_cursor = i + ui_queue_live_rows(&view);
                        break;
                    }
                }
            }
            /* One state-transition sound is dispatched at input completion for
             * both the real notch and the preview, including direct close. */
            dirty = true;
            buttons = 0;
            hit = UI_NONE;
        }
        if(view.resting && !view.queue_open && !view.offer_open) {
            /* During the drawer slide only the explicit physical back may
               reverse it; do not activate a row that hasn't arrived yet. */
            if(ui_rockola_transition_active()){buttons&=VPAD_BUTTON_B;hit=UI_NONE;}
            const bool action=buttons!=0 || hit!=UI_NONE;
            const uint64_t rest_now=OSTicksToMilliseconds(OSGetSystemTime());
            if(view.rest_volume_tap && rest_now-view.rest_volume_tap>370) {
                view.rest_volume_tap=0;
                if(!view.rest_rockola && audio_has_tracks() && audio_music_output_available()) {
                    view.rest_volume_open=!view.rest_volume_open;view.rest_seek_open=false;audio_play(SOUND_OPEN);dirty=true;
                }
            }
            const bool order_toggle=hit==UI_REST_ORDER_OPEN||rest_order_key(view.wiimote_control,view.nunchuk_control,
                view.rest_rockola,view.rest_order_phase,(buttons&VPAD_BUTTON_ZL)!=0,(buttons&VPAD_BUTTON_Y)!=0);
            if(order_toggle&&(view.rest_order_phase||(audio_has_tracks()&&audio_music_output_available()&&!audio_picker_busy()))){
                unsigned before=view.rest_order_phase;
                if(!before){view.rest_order_selected=audio_music_order();view.rest_order_since=rest_now;}
                else view.rest_order_since=rest_order_reverse_since(view.rest_order_since,rest_now);
                view.rest_order_phase=before==1?2:1;
                if(ui_notice_reduced_motion()&&view.rest_order_phase==2)view.rest_order_phase=0;
                view.rest_volume_open=false;view.rest_seek_open=false;view.rest_volume_tap=0;
                audio_play(before==1?SOUND_BACK:SOUND_OPEN);dirty=true;
            }else if(view.rest_order_phase==2){
                if(rest_order_age(view.rest_order_since,rest_now)>=REST_ORDER_MOTION_MS||ui_notice_reduced_motion()){
                    view.rest_order_phase=0;dirty=true;
                }
            }else if(view.rest_order_phase==1){
                if(buttons&VPAD_BUTTON_B){
                    view.rest_order_phase=ui_notice_reduced_motion()?0:2;
                    view.rest_order_since=rest_order_reverse_since(view.rest_order_since,rest_now);audio_play(SOUND_BACK);
                }else{
                    if(buttons&(VPAD_BUTTON_UP|VPAD_BUTTON_LEFT))view.rest_order_selected=(view.rest_order_selected+MUSIC_ORDER_COUNT-1)%MUSIC_ORDER_COUNT;
                    else if(buttons&(VPAD_BUTTON_DOWN|VPAD_BUTTON_RIGHT))view.rest_order_selected=(view.rest_order_selected+1)%MUSIC_ORDER_COUNT;
                    if(hit<=UI_REST_ORDER_0 && hit>UI_REST_ORDER_0-MUSIC_ORDER_COUNT)view.rest_order_selected=(unsigned)(UI_REST_ORDER_0-hit);
                    if((buttons&VPAD_BUTTON_A)||(hit<=UI_REST_ORDER_0&&hit>UI_REST_ORDER_0-MUSIC_ORDER_COUNT)){
                        bool saved=audio_set_music_order((MusicOrder)view.rest_order_selected);
                        if(!saved)snprintf(view.rest_music_notice,sizeof(view.rest_music_notice),"%s",cc_text(CC_TX_COULD_NOT_SAVE_PREFERENCE_0677));
                        else view.rest_music_notice[0]=0;
                        /* A changes the selection, never toggles the drawer. */
                        audio_play(saved?SOUND_TAB:SOUND_ERROR);
                    }
                }
            }else if(!view.rest_rockola && !audio_loop_music() && audio_music_timeline(NULL,NULL) &&
                      (hit==UI_REST_SEEK_OPEN || (!view.wiimote_control&&(buttons&VPAD_BUTTON_Y)))){
                view.rest_seek_open=!view.rest_seek_open;view.rest_volume_open=false;audio_play(SOUND_TAB);
            }else if(view.rest_seek_open && (buttons&(VPAD_BUTTON_B|VPAD_BUTTON_LEFT|VPAD_BUTTON_RIGHT))){
                if(buttons&VPAD_BUTTON_B)view.rest_seek_open=false;
                else {uint32_t pos,duration;if(audio_music_timeline(&pos,&duration)){
                    int64_t target=(int64_t)pos+((buttons&VPAD_BUTTON_LEFT)?-5000:5000);
                    if(target<0)target=0;if(target>=duration)target=duration-1;audio_music_seek((uint32_t)target);}}
            }else if(view.rest_rockola) {
                const size_t count=audio_rockola_count();
                if(audio_picker_busy()) {
                    if(hit==UI_REST_ROCKOLA_CLOSE || (buttons&VPAD_BUTTON_B))audio_picker_cancel();
                } else if(hit==UI_REST_ROCKOLA_LIBRARY || (buttons&VPAD_BUTTON_ZR)) {
                    view.rest_rockola=false;
                    view.rest_music_notice[0]=0;audio_play(SOUND_BACK);
                } else if(hit==UI_REST_ROCKOLA_CLOSE || (buttons&VPAD_BUTTON_B)) {
                    view.rest_rockola=false;view.rest_music_notice[0]=0;audio_play(SOUND_BACK);
                } else if(hit==UI_REST_ROCKOLA_PARENT || (buttons&VPAD_BUTTON_L)) {
                    if(audio_picker_has_parent() && audio_picker_go_up()){
                        view.rest_rockola_cursor=0;view.rest_music_notice[0]=0;audio_play(SOUND_BACK);
                    }
                } else {
                    unsigned rule=0;size_t touched=count;
                    if(hit<=UI_REST_ROCKOLA_FAVORITE_0 && hit>UI_REST_ROCKOLA_FAVORITE_0-UI_ROCKOLA_ACTION_LIMIT) {
                        touched=(size_t)(UI_REST_ROCKOLA_FAVORITE_0-hit);rule=AUDIO_ROCKOLA_FAVORITE;
                    } else if(hit<=UI_REST_ROCKOLA_EXCLUDE_0 && hit>UI_REST_ROCKOLA_EXCLUDE_0-UI_ROCKOLA_ACTION_LIMIT) {
                        touched=(size_t)(UI_REST_ROCKOLA_EXCLUDE_0-hit);rule=AUDIO_ROCKOLA_EXCLUDED;
                    }
                    if(touched<count)view.rest_rockola_cursor=touched;
                    else if(rule)rule=0;
                    if((buttons&VPAD_BUTTON_UP) && view.rest_rockola_cursor){--view.rest_rockola_cursor;audio_scroll_step(false,-1);}
                    if((buttons&VPAD_BUTTON_DOWN) && view.rest_rockola_cursor+1<count){++view.rest_rockola_cursor;audio_scroll_step(false,1);}
                    if(hit>=0 && (size_t)hit<count)view.rest_rockola_cursor=(size_t)hit;
                    if(!rule && (buttons&VPAD_BUTTON_X))rule=AUDIO_ROCKOLA_FAVORITE;
                    else if(!rule && (buttons&VPAD_BUTTON_Y))rule=AUDIO_ROCKOLA_EXCLUDED;
                    if(count && rule) {
                        const size_t index=view.rest_rockola_cursor;
                        if(audio_rockola_kind(index)!=MUSIC_PICK_FOLDER) {
                            bool ok=audio_rockola_toggle_rule(index,rule);
                            const bool enabled=(audio_rockola_flags(index)&rule)!=0;
                            snprintf(view.rest_music_notice,sizeof(view.rest_music_notice),"%s",!ok?
                                cc_text(CC_TX_COULD_NOT_SAVE_PREFERENCE_0677):rule==AUDIO_ROCKOLA_FAVORITE?
                                (enabled?cc_text(CC_TX_MARKED_AS_FAVORITE_0593):cc_text(CC_TX_REMOVED_FROM_FAVORITES_0820)):
                                (enabled?cc_text(CC_TX_TRACK_EXCLUDED_THE_FILE_IS_NOT_MODIFIE_0766):cc_text(CC_TX_TRACK_INCLUDED_AGAIN_0769)));
                            audio_play(!ok?SOUND_ERROR:rule==AUDIO_ROCKOLA_FAVORITE?
                                (enabled?SOUND_FAVORITE_ADD:SOUND_FAVORITE_REMOVE):SOUND_TAB);
                        }
                    } else if(count && (hit>=0 || (buttons&VPAD_BUTTON_A))) {
                        const size_t index=view.rest_rockola_cursor;
                        if(audio_rockola_kind(index)==MUSIC_PICK_FOLDER) {
                            if(audio_rockola_enter(index)){view.rest_rockola_cursor=0;view.rest_music_notice[0]=0;audio_play(SOUND_OPEN);}
                            else snprintf(view.rest_music_notice,sizeof(view.rest_music_notice),cc_text(CC_TX_COULD_NOT_OPEN_FOLDER_0655));
                        } else if(audio_rockola_flags(index)&AUDIO_ROCKOLA_EXCLUDED) {
                            snprintf(view.rest_music_notice,sizeof(view.rest_music_notice),cc_text(CC_TX_TRACK_EXCLUDED_PRESS_Y_OR_INCLUDE_TO_E_0767));
                            audio_play(SOUND_KEY);
                        } else {
                            bool started=audio_rockola_select(index);
                            snprintf(view.rest_music_notice,sizeof(view.rest_music_notice),"%s",started?
                                cc_text(CC_TX_PREPARING_TRACK_0782):cc_text(CC_TX_COULD_NOT_OPEN_TRACK_0657));
                            if(started){home_menu_protect();audio_play(SOUND_START);}
                            else audio_play(SOUND_ERROR);
                        }
                    }
                }
            } else if(hit==UI_REST_ROCKOLA || (buttons&VPAD_BUTTON_B)) {
                if(!audio_picker_busy())audio_picker_open();
                view.rest_rockola=true;view.rest_rockola_cursor=0;view.rest_volume_open=false;view.rest_seek_open=false;
                view.rest_volume_tap=0;view.rest_music_notice[0]=0;audio_play(SOUND_OPEN);
            } else if(audio_has_tracks() && audio_music_output_available()) {
                if(hit==UI_REST_MUTE || (buttons&VPAD_BUTTON_A)) {
                    uint64_t now=OSTicksToMilliseconds(OSGetSystemTime());
                    if(view.rest_volume_tap && now-view.rest_volume_tap<=370) {
                        audio_toggle_music_silence();view.rest_volume_tap=0;
                        audio_play(SOUND_TAB);
                    } else {
                        view.rest_volume_tap=now;
                    }
                } else if(view.rest_volume_open && (hit==UI_REST_VOL_DOWN || hit==UI_REST_VOL_UP ||
                            (buttons&(VPAD_BUTTON_LEFT|VPAD_BUTTON_RIGHT)))) {
                    int dir=hit==UI_REST_VOL_DOWN || (buttons&VPAD_BUTTON_LEFT)?-1:1;
                    audio_adjust(0,dir);view.rest_volume_tap=0;audio_play(SOUND_KEY);
                } else if(hit==UI_REST_LOOP || (buttons&VPAD_BUTTON_ZR)) {
                    audio_toggle_music_loop();view.rest_seek_open=false;view.rest_volume_tap=0;audio_play(SOUND_TAB);
                } else if(hit==UI_REST_MUSIC || (buttons&VPAD_BUTTON_X)) {
                    if(audio_toggle_music())audio_play(SOUND_TAB);
                    view.rest_volume_tap=0;
                } else if(hit==UI_REST_NEXT || hit==UI_REST_PREV || (buttons&(VPAD_BUTTON_L|VPAD_BUTTON_R))) {
                    const int direction=hit==UI_REST_PREV || (buttons&VPAD_BUTTON_L)?-1:1;
                    if(audio_skip_track(direction))audio_play(SOUND_TAB);
                    view.rest_volume_tap=0;
                } else if(action)view.rest_volume_tap=0;
            }
            dirty|=action;
            hit=UI_NONE;
            buttons=0;
        }
        if(view.issue_actions) {
            if(hit==UI_ISSUE_EXECUTE || (buttons&VPAD_BUTTON_A)) {
                bool ok=issue_execute();audio_play(ok?SOUND_ACCEPT:SOUND_ERROR);
                view.issue_actions=false;dirty=true;
            } else if(hit==UI_BACK || (buttons&VPAD_BUTTON_B)){view.issue_actions=false;dirty=true;}
            hit=UI_NONE;buttons=0;
        }
        bool inbox = ui_received_tab(&view)==0;
        if (view.offer_pending && !view.offer_open &&
            (hit == UI_OFFER_REVIEW || (inbox && !view.queue_open && (buttons & VPAD_BUTTON_Y)) || (view.queue_open && view.dock_tab == DOCK_ALERTS && view.dock_focus < 0 && (buttons & VPAD_BUTTON_A)))) {
            view.offer_open = true;
            view.offer_selected = 0;
            dirty = true;
            buttons = 0;
            hit = UI_NONE;
        }
        if (view.offer_open) {
            if (buttons & VPAD_BUTTON_UP) view.offer_selected = (view.offer_selected + 3) % 4;
            if (buttons & VPAD_BUTTON_DOWN) view.offer_selected = (view.offer_selected + 1) % 4;
            if (hit <= UI_OFFER_ONCE && hit >= UI_OFFER_DENY) view.offer_selected = (unsigned)(UI_OFFER_ONCE - hit);
            if (buttons & VPAD_BUTTON_B) view.offer_open = false;
            if ((buttons & VPAD_BUTTON_A) || (hit <= UI_OFFER_ONCE && hit >= UI_OFFER_DENY)) {
                const LanPermission choices[] = {LAN_ONCE, LAN_SESSION, LAN_ALWAYS, LAN_DENY};
                lan_resolve_offer(choices[view.offer_selected]);
                view.offer_open = false;
            }
            if (buttons || hit != UI_NONE) dirty = true;
            hit = UI_NONE;
            buttons = 0;
        }
        if (view.target && !view.saved && !view.cloud && !view.gallery &&
            !view.queue_open && !view.settings_open && (hit == UI_VERIFY_BACK || (buttons & VPAD_BUTTON_B))) {
            if (!view.verification && link_job.active &&
                (link_job.operation == CONNECT_LINK || link_job.operation == TEST_LINK)) cancel_link();
            view.target = NULL;
            view.activity = UI_IDLE;
            dirty = true;
            buttons = 0;
            hit = UI_NONE;
        }
        if (view.target && !view.saved && !view.cloud && !view.gallery &&
            !view.queue_open && !view.settings_open && hit != UI_QUEUE && !(buttons & VPAD_BUTTON_ZR)) {
            buttons &= VPAD_BUTTON_MINUS;
            hit = UI_NONE;
        }
        if (view.delete_dialog) {
            if (hit == UI_DRIVE_REMOVE || (buttons & VPAD_BUTTON_A)) {
                switch (view.delete_dialog) {
                    case 1: {
                        if(!gallery_delete_signature || gallery_delete_signature!=gallery_delete_selection_signature()) {
                            snprintf(notice,sizeof(notice),cc_text(CC_TX_SELECTION_CHANGED_CONFIRM_AGAIN_0552));
                            audio_play(SOUND_ERROR);
                            break;
                        }
                        home_menu_protect();
                        size_t removed = media_delete_selection(view.media_detail && view.gallery_pair_mode==GALLERY_DRC);
                        snprintf(notice,sizeof(notice),cc_text(CC_TX_U_FILES_REMOVED_FROM_SD_0022),(unsigned)removed);
                        view.media_multi = view.media_detail = view.media_info = false;
                        break;
                    }
                    case 2: if(drive_trash())view.cloud_progress=2; break;
                    case 3: drive_confirm_delete(); break;

                }
                audio_play(SOUND_ACCEPT);
                view.delete_dialog = 0;
                dirty = true;
            } else if (hit == UI_BACK || (buttons & VPAD_BUTTON_B)) {
                view.delete_dialog = 0;
                dirty = true;
            }
            hit = UI_NONE;
            buttons = 0;
        }
        if(view.history && !view.queue_open && !view.settings_open){
            if(!view.movement_open && (hit==UI_HISTORY_ARCHIVE||(buttons&VPAD_BUTTON_PLUS)||
                    (view.activity_filter_focus==2&&(buttons&VPAD_BUTTON_A)))){
                view.movement_open=true;view.movement_page=view.movement_cursor=0;
                view.movement_detail=view.movement_confirm=false;
                view.movement_filter=0;view.movement_errors=false;view.movement_filter_focus=-1;
                const bool ok=movement_open();
                snprintf(view.settings_notice,sizeof(view.settings_notice),"%s",ok?"":cc_text(CC_TX_MOVEMENT_ERROR));
                hit=UI_NONE;buttons=0;dirty=true;audio_play(SOUND_OPEN);
            }else if(view.movement_open){
                const size_t total=movement_count();
                size_t count=movement_count_filtered(view.movement_filter,view.movement_errors);
                size_t selected=view.movement_page*3+view.movement_cursor;
                if(selected>=count)selected=count?count-1:0;
                if(hit==UI_BACK||(buttons&VPAD_BUTTON_B)){
                    if(view.movement_confirm)view.movement_confirm=false;
                    else if(view.movement_detail)view.movement_detail=false;
                    else view.movement_open=false;
                    audio_play(SOUND_BACK);
                }else if(!view.movement_detail){
                    if(hit==2||(buttons&VPAD_BUTTON_X)||(view.movement_confirm&&(buttons&VPAD_BUTTON_A))){
                        if(total&&!view.movement_confirm)view.movement_confirm=true;
                        else if(total&&view.movement_confirm){
                            bool ok=media_clear_movement_archive();view.movement_confirm=false;
                            selected=0;view.movement_filter_focus=-1;
                            snprintf(view.settings_notice,sizeof(view.settings_notice),"%s",cc_text(ok?CC_TX_MOVEMENT_DONE:CC_TX_MOVEMENT_ERROR));
                            audio_play(ok?SOUND_ACCEPT:SOUND_ERROR);
                        }
                    } else if(!view.movement_confirm){
                        if(total&&(hit==3||hit==4||(view.movement_filter_focus>=0&&(buttons&VPAD_BUTTON_A)))){
                            if(hit==3||hit==4)view.movement_filter_focus=hit-3;
                            if(view.movement_filter_focus==0)view.movement_filter=(view.movement_filter+1)%MOVEMENT_CATEGORIES;
                            else view.movement_errors=!view.movement_errors;
                            selected=0;view.settings_notice[0]=0;audio_play(SOUND_TAB);
                        }else if(view.movement_filter_focus>=0&&hit==UI_NONE){
                            if(buttons&(VPAD_BUTTON_LEFT|VPAD_BUTTON_RIGHT))view.movement_filter_focus^=1;
                            else if(buttons&VPAD_BUTTON_DOWN)view.movement_filter_focus=-1;
                        }else if(hit==0||(buttons&(VPAD_BUTTON_L|VPAD_BUTTON_LEFT))){
                            selected=selected>=3?selected-3:0;view.movement_filter_focus=-1;
                        }else if(hit==1||(buttons&(VPAD_BUTTON_R|VPAD_BUTTON_RIGHT))){
                            if(count)selected=selected+3<count?selected+3:count-1;view.movement_filter_focus=-1;
                        }else if(hit>=10&&(size_t)(hit-10)<count){
                            selected=(size_t)(hit-10);view.movement_detail=true;view.movement_filter_focus=-1;
                        }else if((buttons&VPAD_BUTTON_A)&&count)view.movement_detail=true;
                        else if(buttons&VPAD_BUTTON_UP){
                            if(selected)--selected;
                            else if(total)view.movement_filter_focus=0;
                        }else if((buttons&VPAD_BUTTON_DOWN)&&selected+1<count)++selected;
                    }
                }
                count=movement_count_filtered(view.movement_filter,view.movement_errors);
                if(selected>=count)selected=count?count-1:0;
                view.movement_page=(unsigned)(selected/3);view.movement_cursor=(unsigned)(selected%3);
                dirty|=(hit!=UI_NONE||buttons);hit=UI_NONE;buttons=0;
            }
        }
        if(view.history && !view.movement_open && !view.queue_open && !view.settings_open) {
            unsigned tab=view.activity_tab;
            if(hit<=UI_HISTORY_TAB0 && hit>=UI_HISTORY_TAB2)tab=(unsigned)(UI_HISTORY_TAB0-hit);
            else if(hit==UI_HISTORY_PREV || (buttons&VPAD_BUTTON_L))tab=(tab+HISTORY_TAB_COUNT-1)%HISTORY_TAB_COUNT;
            else if(hit==UI_HISTORY_NEXT || (buttons&VPAD_BUTTON_R))tab=(tab+1)%HISTORY_TAB_COUNT;
            if(tab!=view.activity_tab) {
                view.activity_tab=tab;view.activity_cursor=0;view.activity_filter_focus=-1;
                view.activity_state_filter=0;view.activity_device_filter[0]=0;
                if(tab==HISTORY_RECEIVED)drive_show_page(DRIVE_RECEIVED);
                audio_play(SOUND_TAB);dirty=true;hit=UI_NONE;buttons=0;
            }
            const size_t activity_count=ui_activity_count(&view);
            if(activity_count&&view.activity_cursor>=activity_count)view.activity_cursor=activity_count-1;
            else if(!activity_count)view.activity_cursor=0;
            if(view.activity_filter_focus>=0&&!ui_activity_focus_available(&view,view.activity_filter_focus))
                view.activity_filter_focus=-1;
            if(hit==UI_HISTORY_FILTER_DEVICE||hit==UI_HISTORY_FILTER_STATE){
                int state=hit==UI_HISTORY_FILTER_STATE;
                if(ui_activity_filters_available(&view)){
                    ui_activity_cycle_filter(&view,state);view.activity_filter_focus=state;
                    audio_play(SOUND_TAB);dirty=true;
                }
                hit=UI_NONE;buttons=0;
            }else if(view.activity_filter_focus>=0&&hit==UI_NONE){
                const int focus=view.activity_filter_focus;
                if(buttons&(VPAD_BUTTON_LEFT|VPAD_BUTTON_RIGHT)){
                    const int low=focus<2?0:2, high=focus<2?2:6, width=high-low;
                    const int step=(buttons&VPAD_BUTTON_LEFT)?-1:1;
                    for(int i=1;i<=width;++i){
                        int next=low+(focus-low+width+step*i)%width;
                        if(ui_activity_focus_available(&view,next)){view.activity_filter_focus=next;break;}
                    }
                }else if(buttons&VPAD_BUTTON_A){
                    if(focus<2){ui_activity_cycle_filter(&view,focus!=0);audio_play(SOUND_TAB);}
                    else hit=ui_activity_focus_hit(&view,focus);
                }else if((focus<2&&(buttons&VPAD_BUTTON_DOWN))||(focus>=2&&(buttons&VPAD_BUTTON_UP))||
                         (buttons&VPAD_BUTTON_B))view.activity_filter_focus=-1;
                dirty|=buttons!=0;buttons=0;
            }else if(hit>=0)view.activity_filter_focus=-1;
            else if((buttons&VPAD_BUTTON_UP)&&!view.activity_cursor&&ui_activity_filters_available(&view)){
                view.activity_filter_focus=0;dirty=true;buttons=0;
            }else if((buttons&VPAD_BUTTON_DOWN)&&(!activity_count||view.activity_cursor+1>=activity_count)){
                view.activity_filter_focus=2;dirty=true;buttons=0;
            }
            if(tab==HISTORY_SENT&&(hit==UI_HISTORY_CONTINUE||(buttons&VPAD_BUTTON_X))){
                const size_t raw=ui_activity_ordinal(&view,view.activity_cursor);
                if(ui_activity_continue_available(&view,raw)){
                    const size_t i=ui_history_send_index(&view,raw);
                    const SendRow *row=&queue_view.rows[i];const bool ok=send_queue_retry_attempt(row->batch,row->target,row->attempts);
                    audio_play(ok?SOUND_ACCEPT:SOUND_ERROR);
                    snprintf(notice,sizeof(notice),"%s",cc_text(ok?CC_TX_RETRY_ADDED_TO_QUEUE_0873:CC_TX_ACTIVITY_FILTER_FAILED));dirty=true;
                }
                hit=UI_NONE;buttons=0;
            }
            if((hit<=UI_HISTORY_IP_BASE && (size_t)(UI_HISTORY_IP_BASE-hit)<activity_count) || (buttons&VPAD_BUTTON_RIGHT)){
                size_t row=hit<=UI_HISTORY_IP_BASE?(size_t)(UI_HISTORY_IP_BASE-hit):view.activity_cursor;
                if(row<activity_count && ui_history_toggle_ip(&view,ui_activity_ordinal(&view,row))){view.activity_cursor=row;audio_play(SOUND_ACCEPT);dirty=true;}
                hit=UI_NONE;buttons=0;
            }
            if(tab==HISTORY_PENDING && (hit==UI_HISTORY_PAUSE||hit==UI_HISTORY_PRIORITY||hit==UI_HISTORY_CANCEL||
                 (buttons&(VPAD_BUTTON_X|VPAD_BUTTON_Y|VPAD_BUTTON_ZR)))) {
                const size_t ordinal=ui_activity_ordinal(&view,view.activity_cursor);
                TransferControl action;
                if(hit==UI_HISTORY_CANCEL||(buttons&VPAD_BUTTON_ZR))action=TRANSFER_CANCEL;
                else if(hit==UI_HISTORY_PRIORITY||(buttons&VPAD_BUTTON_Y))action=TRANSFER_PRIORITIZE;
                else action=ui_history_paused(&view,ordinal)?TRANSFER_RESUME:TRANSFER_PAUSE;
                if(ui_history_control_available(&view,ordinal,action)) {
                    const int kind=ui_history_pending_kind(&view,ordinal);
                    bool ok=false;
                    if(kind==HISTORY_INCOMING){LanReceiveInfo row;if(lan_receive_at(ordinal-(view.offer_pending?1u:0u),&row))ok=lan_receive_key_control(row.key,action);}
                    else if(kind==HISTORY_CLOUD)ok=drive_transfer_control(action);
                    else if(kind==HISTORY_SEND){
                        const size_t i=ui_history_send_index(&view,ordinal);
                        if(i<queue_view.count)ok=send_queue_control(queue_view.rows[i].batch,queue_view.rows[i].target,action);
                    }
                    audio_play(ok?SOUND_ACCEPT:SOUND_ERROR);dirty=true;
                }
                hit=UI_NONE;buttons=0;
            }
            if(view.history && (hit>=0 || (buttons&VPAD_BUTTON_A))) {
                const size_t count=ui_activity_count(&view);
                const bool touch=hit>=0;
                if(touch)view.activity_cursor=(size_t)hit;
                if(count && view.activity_cursor>=count)view.activity_cursor=count-1;
                const size_t raw=ui_activity_ordinal(&view,view.activity_cursor);
                const int kind=ui_history_pending_kind(&view,raw);
                if(count&&kind==HISTORY_OFFER&&view.offer_pending) {
                    view.offer_open=true;view.offer_selected=0;audio_play(SOUND_OPEN);
                } else if(count&&tab==HISTORY_RECEIVED) {
                    const size_t selected=drive_activity_session_index(raw);
                    open_section(UI_RECEIVED);
                    view.activity_return=true;
                    drive_choose(selected);audio_play(SOUND_OPEN);
                } else if(count&&(tab==HISTORY_SENT||kind==HISTORY_SEND)&&(!touch||tab==HISTORY_SENT)) {
                    const size_t found=ui_history_send_index(&view,raw);
                    if(found<queue_view.count) {
                        open_section(UI_SENT);
                        view.activity_return=true;
                        view.queue_selected=found;
                        view.queue_cursor=ui_queue_live_rows(&view)+found;
                        view.queue_detail=true;audio_play(SOUND_OPEN);
                    }
                }
                dirty=true;hit=UI_NONE;buttons=0;
            }
            if(view.history && (buttons&(VPAD_BUTTON_UP|VPAD_BUTTON_DOWN))) {
                size_t count=ui_activity_count(&view);
                if(count && view.activity_cursor>=count)view.activity_cursor=count-1;
                if((buttons&VPAD_BUTTON_UP) && view.activity_cursor)--view.activity_cursor;
                else if((buttons&VPAD_BUTTON_DOWN) && view.activity_cursor+1<count)++view.activity_cursor;
                dirty=true;buttons=0;
            }
            /* Activity tabs own shoulder navigation; no legacy gallery/sent shortcuts. */
            if(view.history && (buttons&(VPAD_BUTTON_LEFT|VPAD_BUTTON_RIGHT|VPAD_BUTTON_X|VPAD_BUTTON_Y)))
                buttons&=~(VPAD_BUTTON_LEFT|VPAD_BUTTON_RIGHT|VPAD_BUTTON_X|VPAD_BUTTON_Y);
        }
        if(cloud_browser_input(&hit,&buttons,&network,&ac))dirty=true;
        if (!view.target && !view.queue_open && !view.settings_open &&
            !view.drive_rename_open && !(view.saved && view.save_search) && view.transfer.page == TRANSFER_NONE) {
            int section = UI_NONE;
            if (view.home && (buttons & (VPAD_BUTTON_LEFT | VPAD_BUTTON_RIGHT | VPAD_BUTTON_UP | VPAD_BUTTON_DOWN))) {
                unsigned row=view.home_selected/3,column=view.home_selected%3;
                if(buttons&(VPAD_BUTTON_UP|VPAD_BUTTON_DOWN))row^=1;
                else column=(column+((buttons&VPAD_BUTTON_LEFT)?2:1))%3;
                view.home_selected=row*3+column;
                buttons = 0;
                dirty = true;
            }
            if (view.home && (buttons & VPAD_BUTTON_A)) {
                const int choices[] = {UI_LOCAL, UI_CLOUD, UI_SAVED, UI_FILES, UI_HISTORY, UI_SETTINGS};
                section = choices[view.home_selected];
            }
            if (hit == UI_HOME || hit == UI_HISTORY || hit == UI_RECEIVED || hit == UI_SAVED ||
                hit == UI_GALLERY || hit == UI_LOCAL || hit == UI_CLOUD ||
                hit == UI_RECEIVED_MEDIA || hit == UI_RECEIVED_INCIDENTS || hit == UI_SENT ||
                hit == UI_FILES || hit == UI_ISSUES_IN || hit == UI_ISSUES_OUT ||
                hit == UI_ISSUES_DRIVE) section = hit;
            int received_tab=ui_received_tab(&view);
            if (received_tab>=0 && (buttons & (VPAD_BUTTON_L|VPAD_BUTTON_R))) {
                const int tabs[]={UI_RECEIVED,UI_SENT,UI_RECEIVED_INCIDENTS};
                section=tabs[(received_tab+((buttons & VPAD_BUTTON_L) ? 2 : 1))%3];
            }
            if (received_tab<0 && !view.home && !view.history && !view.saved && !view.gallery && !view.connections_open && !view.files_open) {
                bool ready = view.cloud ? (drive_view()->linked || drive_view()->page == DRIVE_RECEIVED) && !drive_view()->detail && !drive_view()->pending : view.link_count != 0;
                bool library = view.cloud && drive_view()->page == DRIVE_CLOUD;
                if (ready && !view.cloud && (buttons & VPAD_BUTTON_L)) section = UI_SAVED;
                if (ready && (buttons & VPAD_BUTTON_Y) && (!view.cloud || drive_view()->page != DRIVE_CLOUD)) section = UI_GALLERY;
            }
            if ((view.history || (!view.saved && !view.gallery && !view.cloud && !view.connections_open &&
                                 !view.home && !view.sent_open && !view.files_open && !view.issues_open)) &&
                (buttons & VPAD_BUTTON_B)) section = UI_HOME;
            if (view.issues_open) {
                unsigned matching[ISSUE_LIMIT], count = 0;
                for (unsigned i = 0; i < view.issue_count; ++i)
                    if (!view.issue_filter || view.issues[i].direction == view.issue_filter) matching[count++] = i;
                if (view.issue_selected >= count) view.issue_selected = count ? count-1 : 0;
                if (hit >= 0 && (unsigned)hit < count) view.issue_selected = (unsigned)hit;
                if (view.issue_selected && (buttons & VPAD_BUTTON_UP)) --view.issue_selected;
                if (view.issue_selected+1 < count && (buttons & VPAD_BUTTON_DOWN)) ++view.issue_selected;
                if(count && (hit==UI_ISSUE_ACTIONS || (buttons&VPAD_BUTTON_A))) {
                    if(issue_open_actions(view.issue_selected,0))dirty=true;
                    hit=UI_NONE;buttons=0;
                }
                if (count && (hit == UI_ISSUES_CLEAR || (buttons & VPAD_BUTTON_X))) {
                    unsigned i = matching[view.issue_selected];
                    remove_transfer_issue(i);
                    if (view.issue_selected && view.issue_selected >= count-1) --view.issue_selected;
                }
                if (hit == UI_BACK || (buttons & VPAD_BUTTON_B))
                    section = view.issue_filter == ISSUE_SENT ? UI_SENT : UI_RECEIVED;
                if (hit != UI_NONE || buttons) dirty = true;
            }
            if (view.files_open) {
                const BrowserView *files = file_browser_view();
                bool back = hit == UI_BACK || (buttons & VPAD_BUTTON_B);
                bool confirm = hit == UI_FILES_OPEN || (buttons & VPAD_BUTTON_A);
                bool redraw_files = hit != UI_NONE || buttons;
                const SystemInventory *sys=system_inventory_view();
                if(view.file_storage && sys->pane==SYS_PANE_BACKUPS) {
                    unsigned selected=view.system_entry<sys->count?view.system_entry:sys->count?sys->count-1:0;
                    const bool tap_row=hit<=UI_STORAGE_INVENTORY_ROW0 && hit>UI_STORAGE_INVENTORY_ROW0-SYS_LIST_ROWS;
                    if(back){
                        if(!system_inventory_up()){
                            view.storage_action=5;system_inventory_close();
                        }
                        view.system_entry=0;audio_play(SOUND_BACK);
                    }else if(sys->pane==SYS_PANE_BACKUPS && (hit==UI_STORAGE_APP_UPDATES || (buttons&VPAD_BUTTON_Y))){
                        /* Only navigate. The updater owns its own explicit verification/confirmation path. */
                        view.settings_open=true;view.settings_page=UI_UPDATE_PAGE;view.cache_page=0;
                        view.settings_selected=0;view.settings_notice[0]=0;view.update_scroll=0;
                        view.update_notes_full=view.update_confirm=false;view.update_from_system_storage=true;
                        audio_play(SOUND_OPEN);
                    }else if(hit==UI_STORAGE_INVENTORY_RELOAD || (buttons&VPAD_BUTTON_R)){
                        if(system_inventory_reload())view.system_entry=0;
                    }else if(sys->state==SYS_READY&&sys->count){
                        bool activate=confirm;
                        if(tap_row){
                            unsigned row=selected/SYS_LIST_ROWS*SYS_LIST_ROWS+(unsigned)(UI_STORAGE_INVENTORY_ROW0-hit);
                            if(row<sys->count){selected=row;activate=true;}
                        }else if(hit==UI_STORAGE_INVENTORY_PREV||(buttons&VPAD_BUTTON_LEFT)){
                            if(selected>=SYS_LIST_ROWS)selected=(selected/SYS_LIST_ROWS-1)*SYS_LIST_ROWS;
                        }else if(hit==UI_STORAGE_INVENTORY_NEXT||(buttons&VPAD_BUTTON_RIGHT)){
                            unsigned next=(selected/SYS_LIST_ROWS+1)*SYS_LIST_ROWS;
                            if(next<sys->count)selected=next;
                        }else if((buttons&VPAD_BUTTON_UP)&&selected)selected--;
                        else if((buttons&VPAD_BUTTON_DOWN)&&selected+1<sys->count)selected++;
                        view.system_entry=selected;
                        if(activate&&system_inventory_enter(selected)){
                            view.system_entry=0;audio_play(SOUND_OPEN);
                        }
                    }
                } else if (view.file_storage) {
                    /* Rows: header shortcuts, system copies, then footer. Every target
                       stays reachable with the D-pad even when touch is disabled. */
                    static const unsigned left[]={4,1,1,2,4,5},right[]={0,2,3,3,0,5};
                    static const unsigned up[]={0,5,5,5,4,4},down[]={5,1,2,3,5,3};
                    if(view.storage_action>=6)view.storage_action=2;
                    if(buttons&VPAD_BUTTON_UP)view.storage_action=up[view.storage_action];
                    else if(buttons&VPAD_BUTTON_DOWN)view.storage_action=down[view.storage_action];
                    else if(buttons&VPAD_BUTTON_LEFT)view.storage_action=left[view.storage_action];
                    else if(buttons&VPAD_BUTTON_RIGHT)view.storage_action=right[view.storage_action];
                    const int actions[]={UI_GALLERY,UI_BACK,UI_FILES_REFRESH,UI_FILES_STORAGE,UI_STORAGE_CACHE,
                        UI_STORAGE_BACKUPS};
                    const int storage_hit=back?UI_BACK:(buttons&VPAD_BUTTON_Y)?UI_FILES_REFRESH:
                        (buttons&VPAD_BUTTON_R)?UI_FILES_STORAGE:(buttons&VPAD_BUTTON_X)?UI_STORAGE_CACHE:confirm?actions[view.storage_action]:hit;
                    if(storage_hit==UI_BACK)open_section(UI_HOME);
                    else if(storage_hit==UI_GALLERY)section=UI_GALLERY;
                    else if(storage_hit==UI_STORAGE_BACKUPS){
                        system_inventory_open(SYS_PANE_BACKUPS,
                            WHBGetSdCardMountPath());
                        view.system_entry=0;audio_play(SOUND_OPEN);
                    } else if(storage_hit==UI_STORAGE_CACHE){
                        view.settings_open=true;view.settings_page=0;view.cache_from_storage=true;
                        cache_begin(false);audio_play(SOUND_OPEN);
                        hit=UI_NONE;buttons=0;
                    }
                    else if(storage_hit==UI_FILES_REFRESH){
                        view.storage_action=2;
                        if(files->scanning)file_browser_cancel_analysis();
                        else if(!files->loading && file_browser_analyze())audio_play(SOUND_SEARCH);
                    } else if(storage_hit==UI_FILES_STORAGE)view.file_storage=false;
                } else if (view.file_preview) {
                    if (back) view.file_preview = false;
                } else if (view.file_delete) {
                    if (back) view.file_delete = false;
                    else if (confirm || hit == UI_FILES_DELETE) {
                        const DriveView *drive = drive_view();
                        bool busy = drive->busy || lan_transfer_active() || drive->restore.pending || drive->restore.can_retry;
                        bool removed = !busy && file_browser_delete(view.files_selected);
                        snprintf(view.file_notice,sizeof(view.file_notice),"%s",removed ? cc_text(CC_TX_FILE_DELETED_0183) :
                                 busy ? cc_text(CC_TX_WAIT_FOR_THE_TRANSFER_OR_RESTORATION_T_0438) : cc_text(CC_TX_COULD_NOT_DELETE_FILE_0668));
                        view.file_delete = false;
                    }
                } else if (back) {
                    view.file_notice[0] = 0;
                    if (file_browser_up()) view.files_selected = 0;
                    else {view.file_storage=true;view.storage_action=2;cache_storage_measure();}
                } else if (!files->loading) {
                    if (view.files_selected >= files->count) view.files_selected = files->count ? files->count-1 : 0;
                    if (hit >= 0 && (size_t)hit < files->count) {
                        view.files_selected = (unsigned)hit;
                        view.file_storage_focus = false;
                    }
                    if (buttons & VPAD_BUTTON_UP) {
                        if (view.files_selected) --view.files_selected;
                    }
                    if (buttons & VPAD_BUTTON_DOWN) {
                        if (view.files_selected + 1 < files->count) ++view.files_selected;
                    }
                    if (!view.file_storage_focus && files->count && view.files_selected < files->count) {
                        const BrowserEntry *entry = &files->entries[view.files_selected];
                        if ((hit == UI_FILES_DELETE || (buttons & VPAD_BUTTON_X)) && entry->removable) {
                            view.file_delete = true;
                        } else if (file_browser_entry_openable(entry)&&(confirm || (hit >= 0 && (size_t)hit<files->count))) {
                            if (file_browser_enter(view.files_selected)) {
                                view.files_selected = 0;
                                view.file_notice[0] = 0;
                            } else if(entry->kind!=FILE_ONLINE&&!strcmp(media_mime(entry->name),"application/zip")){
                                char selected_zip[600];
                                if(file_browser_get_path(view.files_selected,selected_zip,sizeof(selected_zip))){
                                    open_section(UI_RECEIVED);
                                    if(!drive_open_sd_backup(selected_zip))notify_dock(cc_source(CC_TX_RESTORE_OPEN_SD_FAILED));
                                    dirty=true;
                                }
                            } else if (media_playable(entry->name)||!strncmp(media_mime(entry->name),"image/",6)) {
                                if (file_browser_open_media(view.files_selected)){
                                    ui_files_bookmark(&view);
                                    viewing_browser_file=true;
                                    view.files_origin=true;view.files_open=false;
                                    view.gallery=view.received_images=view.media_detail=true;
                                    view.media_info=view.media_multi=view.gallery_full=view.gallery_photo_zoom=false;
                                    view.media_delete[0]=0;
                                    audio_play(SOUND_OPEN);
                                }else {
                                    snprintf(view.file_notice,sizeof(view.file_notice),"%s",cc_text(CC_TX_GALLERY_FILE_OPEN_FAILED));
                                    audio_play(SOUND_ERROR);
                                }
                            }
                        }
                    }
                }
                if (redraw_files) dirty = true;
                hit = UI_NONE;
                buttons &= VPAD_BUTTON_ZR;
            }
            if (view.cloud && drive_view()->page == DRIVE_CLOUD && drive_view()->linked &&
                !drive_view()->detail && !drive_view()->pending &&
                (section == UI_SAVED || section == UI_GALLERY)) {
                bool media = section == UI_GALLERY;
                drive_library(media);
                section = UI_NONE;
                hit = UI_NONE;
                buttons = 0;
                dirty = true;
            }
            if (view.cloud && drive_view()->page == DRIVE_RECEIVED && section == UI_SAVED) {
                section = UI_NONE; buttons = 0; hit = UI_NONE;
            }
            if (section == UI_SETTINGS) { hit = UI_SETTINGS; section = UI_NONE; }
            if (section != UI_NONE) {
                open_section(section);
                audio_play(SOUND_TAB);
                buttons = 0;
                hit = UI_NONE;
                dirty = true;
            }
            if (view.home || view.history) {
                if (hit != UI_QUEUE && hit != UI_SENT && hit != UI_SETTINGS && !(buttons & (VPAD_BUTTON_ZR | VPAD_BUTTON_ZL))) {
                    buttons = 0;
                    hit = UI_NONE;
                }
            }
        }
        if (!view.resting && view.gallery && view.transfer.page == TRANSFER_NONE && !view.queue_open && !view.settings_open &&
            hit != UI_QUEUE && hit != UI_SETTINGS) {
            size_t count = media_count(), selected = media_selected();
            if (!view.media_detail) view.gallery_full=view.gallery_photo_zoom=false;
            const MediaItem *playing=media_item(selected);
            const bool pair=playing && playing->drc_path[0];
            if(view.media_detail && !view.media_info && pair &&
               (hit==UI_GALLERY_PAIR || (buttons&VPAD_BUTTON_DOWN))) {
                const unsigned modes=ui_gallery_dual_outputs()?4:3;
                view.gallery_pair_mode=(view.gallery_pair_mode+1)%modes;
                view.gallery_controls_until=(uint64_t)(OSGetSystemTime()+OSMillisecondsToTicks(1500));
                hit=UI_NONE;buttons=0;dirty=true;audio_play(SOUND_TAB);
            }
            const bool is_video=video_supported()&&playing&&view.media_detail&&!view.media_info&&
                media_playable(playing->name);
            /* D-pad Up in a viewer focuses its actual controls. At the
             * last visible grid row Down focuses its footer. A dispatches
             * exactly the same action as touch, before video A can toggle. */
            if(hit!=UI_NONE||!count||view.gallery_full||view.media_info)view.gallery_action_focus=GF_NONE;
            if(hit==UI_NONE&&buttons&&count&&!view.gallery_full&&!view.media_info&&!view.gallery_filter_nav) {
                unsigned w=0,h=0;
                const bool full_ready=view.media_detail&&(is_video||media_preview(&w,&h)||(pair&&media_drc_preview(&w,&h)));
                const VideoStatus vs=video_status();
                const bool seek_ready=is_video&&!media_resume_pending()&&!media_resume_busy()&&
                    (vs==VIDEO_PLAYING||vs==VIDEO_PAUSED||vs==VIDEO_END);
                const unsigned available=gallery_focus_mask(view.media_detail,full_ready,seek_ready,
                    !view.media_multi||media_mark_count()!=0,drive_view()->linked,!media_folder_view());
                if(view.gallery_action_focus&&!(available&GF_BIT(view.gallery_action_focus)))view.gallery_action_focus=GF_NONE;
                if(view.gallery_action_focus){
                    if(buttons&(VPAD_BUTTON_LEFT|VPAD_BUTTON_RIGHT))
                        view.gallery_action_focus=gallery_focus_step(view.gallery_action_focus,(buttons&VPAD_BUTTON_LEFT)?-1:1,available);
                    else if(buttons&(VPAD_BUTTON_B|VPAD_BUTTON_UP|VPAD_BUTTON_DOWN))view.gallery_action_focus=GF_NONE;
                    else if(buttons&VPAD_BUTTON_A){
                        static const int actions[]={UI_NONE,UI_MEDIA_INFO,UI_MEDIA_FULL,UI_VIDEO_BACK,UI_VIDEO_PLAY,
                            UI_VIDEO_FORWARD,UI_MEDIA_SEND,UI_MEDIA_CLOUD,UI_MEDIA_TRASH};
                        hit=actions[view.gallery_action_focus];view.gallery_action_focus=GF_NONE;
                    }
                    if(buttons&(VPAD_BUTTON_LEFT|VPAD_BUTTON_RIGHT|VPAD_BUTTON_UP|VPAD_BUTTON_DOWN|VPAD_BUTTON_A|VPAD_BUTTON_B)){
                        dirty=true;buttons=0;
                    }else{view.gallery_action_focus=GF_NONE;dirty=true;}
                }else if((view.media_detail&&(buttons&VPAD_BUTTON_UP))||
                        (!view.media_detail&&selected+3>=count&&(buttons&VPAD_BUTTON_DOWN))){
                    view.gallery_action_focus=gallery_focus_step(GF_NONE,1,available);
                    if(view.gallery_action_focus){dirty=true;buttons=0;}
                }
            }
            const unsigned seek_buttons=view.gallery_full ? buttons & (VPAD_BUTTON_LEFT|VPAD_BUTTON_RIGHT) : 0;
            if(is_video && (media_resume_pending() || media_resume_busy()) &&
                (hit==UI_VIDEO_PLAY || hit==UI_VIDEO_RESUME || hit==UI_VIDEO_RESTART ||
                 (buttons&(VPAD_BUTTON_A|VPAD_BUTTON_X)))) {
                const VideoStatus state=video_status();
                if(!media_resume_busy() && (state==VIDEO_PAUSED || state==VIDEO_END)) {
                    const bool restart=hit==UI_VIDEO_RESTART || (buttons&VPAD_BUTTON_X);
                    video_play_from(restart?0:media_resume_position());
                    media_resume_offer(0);
                    view.gallery_controls_until=(uint64_t)(OSGetSystemTime()+OSMillisecondsToTicks(1500));
                }
                hit=UI_NONE;buttons=0;dirty=true;
            }
            if(is_video && (hit==UI_VIDEO_PLAY || hit==UI_VIDEO_BACK || hit==UI_VIDEO_FORWARD ||
                           (buttons & VPAD_BUTTON_A) || seek_buttons==VPAD_BUTTON_LEFT || seek_buttons==VPAD_BUTTON_RIGHT)) {
                if(hit==UI_VIDEO_BACK || seek_buttons==VPAD_BUTTON_LEFT)video_jump(-VIDEO_SEEK_MS);
                else if(hit==UI_VIDEO_FORWARD || seek_buttons==VPAD_BUTTON_RIGHT)video_jump(VIDEO_SEEK_MS);
                else video_toggle();
                view.gallery_controls_until=(uint64_t)(OSGetSystemTime()+OSMillisecondsToTicks(1500));
                dirty=true;hit=UI_NONE;buttons=0;
            }
            if (view.gallery_full) {
                if (hit != UI_NONE || buttons) {
                    view.gallery_controls_until = (uint64_t)(OSGetSystemTime()+OSMillisecondsToTicks(1500));
                    dirty = true;
                }
                if (hit == UI_MEDIA_FULL || hit == UI_BACK || (buttons & (VPAD_BUTTON_B | VPAD_BUTTON_PLUS))) {
                    view.gallery_full = false;
                    audio_play(SOUND_BACK);
                } else if (count && (hit == UI_PREVIOUS || hit == UI_NEXT || (buttons & (VPAD_BUTTON_L | VPAD_BUTTON_R)) ||
                        (!is_video&&(buttons&(VPAD_BUTTON_LEFT|VPAD_BUTTON_RIGHT))))) {
                    bool back = hit == UI_PREVIOUS || (buttons & VPAD_BUTTON_L) || (!is_video&&(buttons&VPAD_BUTTON_LEFT));
                    if (back && selected) media_select(selected-1);
                    else if (!back && selected+1<count) media_select(selected+1);
                }
                hit = UI_NONE;
                buttons = 0;
            } else if (view.media_detail && !view.media_info && (hit == UI_MEDIA_FULL || (buttons & VPAD_BUTTON_PLUS))) {
                unsigned w,h;
                if (is_video || media_preview(&w,&h) || (pair && media_drc_preview(&w,&h))) {
                    view.gallery_full = true;
                    view.gallery_controls_until = (uint64_t)(OSGetSystemTime()+OSMillisecondsToTicks(1500));
                    dirty = true;
                }
                hit = UI_NONE;
                buttons = 0;
            }

            if (view.media_delete[0] && view.media_delete_revision != media_revision()) view.media_delete[0] = 0;
            if(!view.media_detail && !view.media_info && !view.received_images && !view.media_multi) {
                if(!view.gallery_filter_nav && (buttons&VPAD_BUTTON_UP) && selected<3) {
                    view.gallery_filter_nav=true;
                    view.gallery_filter_cursor=media_source()==MEDIA_SOURCE_RECEIVED?MEDIA_FILTER_COUNT:
                        media_source()==MEDIA_SOURCE_CAPTURES?MEDIA_FILTER_COUNT+1:media_filter();
                    buttons=0;dirty=true;
                } else if(view.gallery_filter_nav) {
                    if(hit>=0 || (buttons&(VPAD_BUTTON_B|VPAD_BUTTON_DOWN)))view.gallery_filter_nav=false;
                    else if(buttons&VPAD_BUTTON_LEFT)view.gallery_filter_cursor=(view.gallery_filter_cursor+MEDIA_FILTER_COUNT+1)%(MEDIA_FILTER_COUNT+2);
                    else if(buttons&VPAD_BUTTON_RIGHT)view.gallery_filter_cursor=(view.gallery_filter_cursor+1)%(MEDIA_FILTER_COUNT+2);
                    else if(buttons&VPAD_BUTTON_A) {
                        hit=view.gallery_filter_cursor==MEDIA_FILTER_COUNT?UI_MEDIA_RECEIVED:
                            view.gallery_filter_cursor==MEDIA_FILTER_COUNT+1?UI_MEDIA_CAPTURES:
                            view.gallery_filter_cursor==MEDIA_AUDIO?UI_MEDIA_FILTER_AUDIO:UI_MEDIA_FILTER_ALL-(int)view.gallery_filter_cursor;
                        view.gallery_filter_nav=false;
                    }
                    if(buttons)dirty=true;
                    buttons=0;
                }
            } else view.gallery_filter_nav=false;
            bool mark = hit == UI_MEDIA_MARK && !view.media_detail;
            bool erase = !media_folder_view() && (hit == UI_MEDIA_TRASH || (buttons & VPAD_BUTTON_ZR));
            const bool selection_ready=count && (!view.media_multi || media_mark_count());
            if (hit == UI_BACK || (buttons & VPAD_BUTTON_B)) {
                if (view.media_delete[0]) view.media_delete[0] = 0;
                else if (view.media_info) view.media_info = false;
                else if (viewing_browser_file){
                    viewing_browser_file=false;media_close_folder();
                    view.gallery=view.received_images=view.media_detail=view.gallery_full=view.gallery_photo_zoom=false;
                    view.files_open=true;view.files_origin=false;
                    view.file_storage=false;view.file_preview=false;ui_files_return(&view);
                }
                else if (viewing_received_file) open_section(UI_RECEIVED);
                else if (view.media_detail) {view.media_detail = false;ui_gallery_return(&view);}
                else if (view.media_multi) { view.media_multi = false; media_clear_marks(); }
                else if (view.files_origin) open_section(UI_FILES);
                else if (view.received_images) open_section(UI_HOME);
                else return_to_service();
                audio_play(SOUND_BACK);
            } else if(!view.received_images && !view.media_detail && !view.media_multi &&
                (hit==UI_MEDIA_FILTER_ALL || hit==UI_MEDIA_FILTER_PHOTOS || hit==UI_MEDIA_FILTER_VIDEOS || hit==UI_MEDIA_FILTER_AUDIO)) {
                const unsigned filter=hit==UI_MEDIA_FILTER_AUDIO?MEDIA_AUDIO:(unsigned)(UI_MEDIA_FILTER_ALL-hit);
                const MediaSource next_source=filter==MEDIA_ANY?MEDIA_SOURCE_ALL:media_source();
                if(filter!=media_filter() || next_source!=media_source()) {
                    media_list_filtered(next_source,filter);
                    view.media_multi=false;audio_play(SOUND_TAB);
                }
            } else if (!view.received_images && !view.media_multi && (hit == UI_MEDIA_RECEIVED || (buttons & VPAD_BUTTON_L)) && !view.media_detail) {
                if(media_source()!=MEDIA_SOURCE_RECEIVED)media_list_filtered(MEDIA_SOURCE_RECEIVED,media_filter());
                view.media_multi = false;
                audio_play(SOUND_TAB);
            } else if (!view.received_images && !view.media_multi && (hit == UI_MEDIA_CAPTURES || (buttons & VPAD_BUTTON_R)) && !view.media_detail) {
                if(media_source()!=MEDIA_SOURCE_CAPTURES)media_list_filtered(MEDIA_SOURCE_CAPTURES,media_filter());
                view.media_multi = false;
                audio_play(SOUND_TAB);
            } else if (selection_ready && erase && !view.media_info) {
                if (drive_view()->transfer) snprintf(notice,sizeof(notice),cc_text(CC_TX_WAIT_FOR_THE_DRIVE_TRANSFER_TO_FINISH_0437));
                else {
                    gallery_delete_signature=gallery_delete_selection_signature();
                    if(gallery_delete_signature)view.delete_dialog = 1;
                }
            } else if (count && mark) {
                view.media_multi = true;
                media_toggle(selected);
                view.media_delete[0] = 0;
                audio_play(SOUND_MARK);
            } else if (count && (hit == UI_MEDIA_INFO || (view.media_detail && (buttons & VPAD_BUTTON_A)))) {
                view.media_detail = true;
                view.media_info = !view.media_info;
            } else if (view.media_info) {
                /* Details is a read-only surface; use B or Details to return to the viewer. */
            } else if (selection_ready && (hit == UI_MEDIA_CLOUD || ((buttons & VPAD_BUTTON_Y) && drive_view()->linked))) {
                if (!drive_upload_media(selected,media_mark_count()!=0,view.media_detail && view.gallery_pair_mode==GALLERY_DRC))
                    snprintf(notice,sizeof(notice),cc_text(CC_TX_LINK_DRIVE_SELECT_UP_TO_64_FILES_OR_WA_1071));
                else {
                    snprintf(notice,sizeof(notice),cc_text(CC_TX_UPLOADING_MEDIA_TO_DRIVE_1002));
                    if(view.media_multi){media_clear_marks();view.media_multi=false;}
                }
            } else if (selection_ready && (hit == UI_MEDIA_SEND || (buttons & VPAD_BUTTON_X))) {
                MediaItem item;
                media_screen_file(selected,view.media_detail && view.gallery_pair_mode==GALLERY_DRC,&item);
                view.transfer = (UiTransfer){.page = TRANSFER_TARGETS, .multimedia = true, .media_many = media_mark_count() != 0};
                snprintf(view.transfer.media_name, sizeof(view.transfer.media_name), "%s", item.name);
                snprintf(view.transfer.media_path, sizeof(view.transfer.media_path), "%s", item.path);
                collect_receivers(nearby, nearby_count);
                audio_play(SOUND_OPEN);
            } else if (count && (hit >= 0 || hit == UI_PREVIOUS || hit == UI_NEXT ||
                                 (buttons & (VPAD_BUTTON_A | VPAD_BUTTON_LEFT | VPAD_BUTTON_RIGHT)) ||
                                 (!view.media_detail && (buttons & (VPAD_BUTTON_UP | VPAD_BUTTON_DOWN))) ||
                                 (view.media_detail && (buttons & (VPAD_BUTTON_L | VPAD_BUTTON_R))))) {
                if (hit >= 0) {
                    media_select((size_t)hit);
                    if (view.media_multi) media_toggle((size_t)hit);
                    else {ui_gallery_bookmark(&view);view.media_detail = true;}
                } else if (buttons & VPAD_BUTTON_A) {
                    if (view.media_multi) media_toggle(selected);
                    else {ui_gallery_bookmark(&view);view.media_detail = true;}
                } else if (!view.media_detail && (buttons & VPAD_BUTTON_UP)) {
                    if (selected >= 3) media_select(selected - 3);
                } else if (!view.media_detail && (buttons & VPAD_BUTTON_DOWN)) {
                    if (selected + 3 < count) media_select(selected + 3);
                } else if(view.media_detail) {
                    const bool previous=hit==UI_PREVIOUS||(buttons&(VPAD_BUTTON_LEFT|VPAD_BUTTON_L));
                    /* Match visible arrows and swipe bounds at both ends. */
                    if(previous&&selected)media_select(selected-1);
                    else if(!previous&&selected+1<count)media_select(selected+1);
                } else media_select((selected + count + ((hit == UI_PREVIOUS || (buttons & (VPAD_BUTTON_LEFT | VPAD_BUTTON_L))) ? count - 1 : 1)) % count);
                view.media_delete[0] = 0;
                audio_play(SOUND_MOVE);
            }
            if (hit != UI_NONE || buttons) dirty = true;
            buttons = 0;
            hit = UI_NONE;
        }
        if(view.lan_ip_open && !view.queue_open && !view.settings_open) {
            int dx=!!(buttons&VPAD_BUTTON_RIGHT)-!!(buttons&VPAD_BUTTON_LEFT),dy=!!(buttons&VPAD_BUTTON_DOWN)-!!(buttons&VPAD_BUTTON_UP);
            view.key_selected=ui_move_key(&view,dx,dy);
            if(hit>=0 && hit<UI_KEY_COUNT)view.key_selected=(size_t)hit;
            if(buttons&VPAD_BUTTON_Y){keyboard_edit(&view,UI_KEY_ERASE);dirty=true;}
            if(buttons&VPAD_BUTTON_X){keyboard_edit(&view,UI_KEY_SPACE);dirty=true;}
            if((buttons&VPAD_BUTTON_B) || ((hit>=0 || (buttons&VPAD_BUTTON_A)) && view.key_selected==UI_KEY_CLOSE)) {
                view.lan_ip_open=false;audio_play(SOUND_BACK);
            } else if((buttons&VPAD_BUTTON_PLUS) || ((hit>=0 || (buttons&VPAD_BUTTON_A)) && view.key_selected==UI_KEY_SUBMIT)) {
                struct in_addr address;
                char normalized[16]={0};
                const char *start=view.lan_ip;
                while(*start==' ')++start;
                size_t digits=strlen(start);
                while(digits && start[digits-1]==' ')--digits;
                if(digits<sizeof(normalized)){memcpy(normalized,start,digits);normalized[digits]=0;}
                if(digits && digits<sizeof(normalized) && inet_pton(AF_INET,normalized,&address)==1) {
                    LanServer device={.port=LAN_DEFAULT_PORT};
                    snprintf(device.host,sizeof(device.host),"%s",normalized);
                    snprintf(device.name,sizeof(device.name),"%s",normalized);
                    if(!network) network=start_network(&ac);
                    if(network && connection_request_link(outbound,&device,false)) {
                        view.lan_ip_open=false;
                        snprintf(notice,sizeof(notice),cc_text(CC_TX_LINKING_S_1076),device.host);
                    } else {snprintf(notice,sizeof(notice),cc_text(CC_TX_COULD_NOT_START_CONNECTION_0684));audio_play(SOUND_ERROR);}
                } else {
                    snprintf(notice,sizeof(notice),cc_text(CC_TX_ENTER_A_VALID_IPV4_ADDRESS_E_G_192_168_0431));
                    audio_play(SOUND_ERROR);
                }
            } else if(hit>=0 || (buttons&VPAD_BUTTON_A)) {
                if(view.key_selected!=UI_KEY_SHIFT && view.key_selected!=UI_KEY_LAYER)keyboard_edit(&view,view.key_selected);
            }
            if(hit!=UI_NONE || buttons)dirty=true;
            hit=UI_NONE;buttons=0;
        }
        if (view.connections_open && !view.lan_ip_open && !view.target && !view.queue_open && !view.settings_open &&
            hit != UI_QUEUE && hit != UI_SETTINGS && !(buttons & (VPAD_BUTTON_ZR|VPAD_BUTTON_ZL))) {
            size_t count = view.connection_count, total = count + view.count;
            if(view.lan_detail_open){
                LanServer peer;
                const bool known=ui_lan_detail_peer(&view,&peer);
                if(hit==UI_BACK||(buttons&VPAD_BUTTON_B)){view.lan_detail_open=false;audio_play(SOUND_BACK);}
                else if(known){
                    const size_t ops=ui_lan_detail_ops_count(&view);
                    if(ops&&view.lan_detail_ops_page*2>=ops)view.lan_detail_ops_page=(unsigned)((ops-1)/2);
                    if((hit==UI_LAN_DETAIL_PREV||(buttons&VPAD_BUTTON_L))&&view.lan_detail_ops_page)--view.lan_detail_ops_page;
                    else if((hit==UI_LAN_DETAIL_NEXT||(buttons&VPAD_BUTTON_R))&&(view.lan_detail_ops_page+1)*2<ops)++view.lan_detail_ops_page;
                    if(buttons&(VPAD_BUTTON_LEFT|VPAD_BUTTON_RIGHT|VPAD_BUTTON_UP|VPAD_BUTTON_DOWN))
                        view.lan_detail_action^=1;
                    if(hit==UI_LAN_DETAIL_TEST) view.lan_detail_action=0;
                    if(hit==UI_LAN_DETAIL_DROP) view.lan_detail_action=1;
                    if(hit==UI_LAN_DETAIL_TEST||(buttons&VPAD_BUTTON_X)||
                       ((buttons&VPAD_BUTTON_A)&&view.lan_detail_action==0)){
                        /* Exact host/port/name/type+direction from the current
                           snapshot; never a stale row number. */
                        const bool ok=connection_queue_probe(outbound,&peer,true);
                        audio_play(ok?SOUND_SEARCH:SOUND_ERROR);
                    }else if(hit==UI_LAN_DETAIL_DROP||(buttons&VPAD_BUTTON_Y)||
                        ((buttons&VPAD_BUTTON_A)&&view.lan_detail_action==1))
                        connection_request_drop(outbound,&peer,closing,&closing_count);
                }
                dirty|=hit!=UI_NONE||buttons;hit=UI_NONE;buttons=0;
                goto lan_detail_done;
            }
            if(view.lan_private_ips&&view.lan_action==6)view.lan_action=0;
            const int direct_lan=lan_screen_command(hit,(buttons&VPAD_BUTTON_X)!=0,
                (buttons&VPAD_BUTTON_R)||(remote_current&&(buttons&VPAD_BUTTON_Y)),
                (buttons&VPAD_BUTTON_L)!=0,active);
            if(direct_lan==UI_TEST_ALL||direct_lan==UI_SEARCH||direct_lan==UI_HOST||direct_lan==UI_STOP){
                hit=direct_lan;buttons=0; /* dedicated intent cannot fall through into another action */
            }
            bool peer_ip=(hit<=UI_LAN_PEER_IP0 && hit>UI_LAN_PEER_IP0-6);
            bool peer_action=(hit<=UI_LAN_PEER_ACTION0 && hit>UI_LAN_PEER_ACTION0-6);
            if(peer_ip || peer_action) {
                const size_t row=(view.connection_selected/6)*6+(size_t)((peer_ip?UI_LAN_PEER_IP0:UI_LAN_PEER_ACTION0)-hit);
                if(row>=total){peer_ip=false;peer_action=false;}
                else {view.connection_selected=row;view.lan_action=0;}
                hit=UI_NONE;dirty=true;
            }
            if (hit >= 0 && (size_t)hit < total) { view.connection_selected = (size_t)hit; view.lan_action = 0; }
            if (view.connection_selected >= total) view.connection_selected = total ? total-1 : 0;
            if(!lan_focus_available(view.lan_action,(unsigned)total,count!=0,view.connection_selected<count,view.lan_private_ips))
                view.lan_action=4;
            if (buttons & (VPAD_BUTTON_LEFT|VPAD_BUTTON_RIGHT))
                view.lan_action=lan_focus_step(view.lan_action,(buttons&VPAD_BUTTON_LEFT)?-1:1,0,
                    (unsigned)total,count!=0,view.connection_selected<count,view.lan_private_ips);
            if (buttons & (VPAD_BUTTON_UP|VPAD_BUTTON_DOWN)) {
                const bool up=(buttons&VPAD_BUTTON_UP)!=0;
                if(!view.lan_action&&total&&((up&&view.connection_selected)||(!up&&view.connection_selected+1<total)))
                    view.connection_selected=up?view.connection_selected-1:view.connection_selected+1;
                else view.lan_action=lan_focus_step(view.lan_action,0,up?-1:1,
                    (unsigned)total,count!=0,view.connection_selected<count,view.lan_private_ips);
            }
            if (hit==UI_NONE && (buttons & VPAD_BUTTON_A) && view.lan_action) {
                hit=lan_focus_command(view.lan_action,active);
                buttons &= ~VPAD_BUTTON_A;
            }
            if(!view.lan_private_ips && (peer_ip || ((buttons&VPAD_BUTTON_Y) && !view.lan_action)) && view.connection_selected<total) {
                const size_t row=view.connection_selected;
                const LanServer *peer=row<count?&view.connections[row].device:&view.devices[row-count];
                if(peer->port==view.lan_peer_ip_port && !strcmp(peer->host,view.lan_peer_ip_host)) {
                    view.lan_peer_ip_host[0]=0;view.lan_peer_ip_port=0;
                } else {
                    snprintf(view.lan_peer_ip_host,sizeof(view.lan_peer_ip_host),"%.15s",peer->host);
                    view.lan_peer_ip_port=peer->port;
                }
                audio_play(SOUND_TAB);dirty=true;
            }
            if(peer_action && view.connection_selected<count)hit=UI_DROP_LINK;
            if(!peer_action&&!peer_ip&&!view.lan_action&&view.connection_selected<count&&
               ((hit>=0&&(size_t)hit<count)||(buttons&VPAD_BUTTON_A))){
                view.lan_detail_open=true;view.lan_detail_action=0;view.lan_detail_ops_page=0;
                view.lan_detail_peer=view.connections[view.connection_selected].device;
                audio_play(SOUND_OPEN);dirty=true;hit=UI_NONE;buttons=0;
                goto lan_detail_done;
            }
            bool select_device = !view.lan_action && ((buttons & VPAD_BUTTON_A) ||
                (peer_action && view.connection_selected>=count));
            if (select_device && view.connection_selected >= count && view.connection_selected < total) {
                LanServer device = view.devices[view.connection_selected-count];
                if (connection_request_link(outbound,&device,false)) {
                    snprintf(notice,sizeof(notice),cc_text(CC_TX_LINKING_64S_1075),device.name);
                } else snprintf(notice,sizeof(notice),cc_text(CC_TX_COULD_NOT_START_VERIFICATION_0686));
                select_device = false;
                dirty = true;
            }
            if(hit==UI_LAN_IP) {
                view.lan_ip_open=true;view.numeric_keys=true;view.shift_mode=0;view.key_selected=0;
                notice[0]=0;audio_play(SOUND_OPEN);
            } else if(hit==UI_LAN_SHOW_IP) {
                if(!view.lan_private_ips) {
                    view.lan_show_ip=!view.lan_show_ip;
                    audio_play(SOUND_TAB);dirty=true;
                }
            } else if (hit == UI_TEST_ALL) {
                /* X / Wiimote 1 / the visible action all share the same
                   existing-connection probe. In particular, an empty/busy
                   batch is a no-op, NEVER a discovery request. */
                if(count && !test_batch){
                    unsigned queued=0;test_ok=test_failed=0;
                    for(size_t i=0;i<count;++i)
                        if(connection_queue_probe(outbound,&view.connections[i].device,false))++queued;
                    if(queued){test_batch=true;audio_play(SOUND_START);
                        snprintf(notice,sizeof(notice),cc_text(CC_TX_TESTING_ALL_CONNECTIONS_0789));}
                }
                hit=UI_NONE;buttons=0;dirty=true;
            } else if (view.connection_selected < count && (hit == UI_TEST_LINK || select_device)) {
                const LanServer *peer=&view.connections[view.connection_selected].device;
                if (connection_queue_probe(outbound,peer,true)) {
                    audio_play(SOUND_SEARCH);
                    snprintf(notice, sizeof(notice), cc_text(CC_TX_TEST_QUEUED_FOR_65S_0799), peer->name);
                }
            } else if (view.connection_selected < count && hit == UI_DROP_LINK) {
                LanServer device = view.connections[view.connection_selected].device;
                connection_request_drop(outbound,&device,closing,&closing_count);
            } else if (hit == UI_BACK || (buttons & VPAD_BUTTON_B)) {
                open_section(UI_HOME);
                audio_play(SOUND_BACK);
            }
            if (hit != UI_NONE || buttons) dirty = true;
            buttons = 0;
            if (hit != UI_SEARCH && hit != UI_STOP && hit != UI_HOST) hit = UI_NONE;
        }

        if (hit == UI_SETTINGS && !view.queue_open) {
            view.settings_open = !view.settings_open;
            if (view.settings_open) {
                view.music_count = audio_list_tracks();
                view.settings_selected = 0;
                view.settings_page = view.cache_page = 0;view.cache_from_storage=false;
                view.settings_notice[0] = 0;
            }
            dirty = true;
            buttons = 0;
            hit = UI_NONE;
        }
        lan_detail_done: ;
        if(view.settings_open && view.settings_page==3 && !view.cache_page && !view.queue_open &&
           hit!=UI_QUEUE && !(buttons&VPAD_BUTTON_ZR)) {
            const bool refresh=buttons || hit!=UI_NONE;
            size_t count=audio_picker_count();
            if(audio_picker_busy()){
                if(hit==UI_MUSIC_ROOT || (buttons&VPAD_BUTTON_B)){
                    audio_picker_cancel();
                    snprintf(view.settings_notice,sizeof(view.settings_notice),"%s",audio_picker_scanning()?
                        cc_text(CC_TX_CANCELING_SCAN_0251):cc_text(CC_TX_CANCELING_IMPORT_0250));
                }
            }else if(hit==UI_MUSIC_ROOT || ((buttons&VPAD_BUTTON_B) && !audio_picker_has_parent())){
                view.settings_page=2;view.settings_selected=7;
                view.settings_notice[0]=0;audio_play(SOUND_BACK);
            }else if(hit==UI_MUSIC_PARENT || (buttons&VPAD_BUTTON_B)){
                if(audio_picker_go_up()){
                    view.settings_selected=0;view.settings_notice[0]=0;audio_play(SOUND_BACK);
                }else snprintf(view.settings_notice,sizeof(view.settings_notice),cc_text(CC_TX_COULD_NOT_OPEN_PARENT_FOLDER_0654));
            }else {
                if((buttons&VPAD_BUTTON_UP) && view.settings_selected>0)--view.settings_selected;
                if((buttons&VPAD_BUTTON_DOWN) && view.settings_selected+1<count)++view.settings_selected;
                if(hit>=0 && (size_t)hit<count)view.settings_selected=(size_t)hit;
                if(count && (hit>=0 || (buttons&VPAD_BUTTON_A))){
                    size_t index=view.settings_selected;
                    if(audio_picker_kind(index)==MUSIC_PICK_FOLDER) {
                        if(audio_picker_enter(index)){
                            view.settings_selected=0;view.settings_notice[0]=0;audio_play(SOUND_OPEN);
                        }else snprintf(view.settings_notice,sizeof(view.settings_notice),cc_text(CC_TX_COULD_NOT_OPEN_THIS_SD_FOLDER_0653));
                    }else{
                        const bool convert=music_picker_converts(audio_picker_kind(index));
                        bool started=audio_picker_start_import(index);
                        snprintf(view.settings_notice,sizeof(view.settings_notice),"%s",!started?cc_text(CC_TX_COULD_NOT_START_IMPORT_0685):
                            convert?cc_text(CC_TX_CONVERTING_TO_WAV_0315):cc_text(CC_TX_COPYING_TO_LIBRARY_0318));
                        if(started){home_menu_protect();audio_play(SOUND_START);}
                        else audio_play(SOUND_ERROR);
                    }
                }
            }
            dirty|=refresh;
            buttons=0;hit=UI_NONE;
        }
        if(view.settings_open && view.settings_page==UI_SAVE_LAYOUT_PAGE && !view.cache_page &&
           !view.queue_open && hit!=UI_QUEUE && !(buttons&VPAD_BUTTON_ZR)){
            const bool old_grid=view.saved_preview_grid;
            const size_t old_cursor=view.saved_preview_cursor;
            if(hit==UI_BACK || (buttons&VPAD_BUTTON_B)) {
                view.settings_page=1;view.settings_selected=APPEARANCE_SAVE_GRID;
                view.settings_notice[0]=0;audio_play(SOUND_BACK);dirty=true;
            } else if(hit==UI_SAVE_LAYOUT_APPLY || (buttons&VPAD_BUTTON_A)) {
                const bool ok=ui_apply_saved_grid(sd?WHBGetSdCardMountPath():NULL,view.saved_preview_grid);
                snprintf(view.settings_notice,sizeof(view.settings_notice),"%s",
                    ok?cc_text(CC_TX_SAVED_GAMES_LAYOUT_SAVED_1082):cc_text(CC_TX_LAYOUT_APPLIED_FOR_THIS_SESSION_ONLY_1080));
                audio_play(ok?SOUND_ACCEPT:SOUND_KEY);dirty=true;
            } else {
                if(hit==UI_SAVE_LAYOUT_CAROUSEL || (buttons&VPAD_BUTTON_L))view.saved_preview_grid=false;
                else if(hit==UI_SAVE_LAYOUT_GRID || (buttons&VPAD_BUTTON_R))view.saved_preview_grid=true;
                if(hit>=0 && hit<UI_SAVE_LAYOUT_EXAMPLES)view.saved_preview_cursor=(size_t)hit;
                else {
                    const int page=hit==UI_PREVIOUS?-1:hit==UI_NEXT?1:0;
                    const int dy=!!(buttons&VPAD_BUTTON_DOWN)-!!(buttons&VPAD_BUTTON_UP);
                    const int dx=dy?0:!!(buttons&VPAD_BUTTON_RIGHT)-!!(buttons&VPAD_BUTTON_LEFT);
                    view.saved_preview_cursor=ui_saved_preview_move(view.saved_preview_grid,
                        view.saved_preview_cursor,dx,dy,page);
                }
                if(old_grid!=view.saved_preview_grid || old_cursor!=view.saved_preview_cursor) {
                    if(old_grid!=view.saved_preview_grid)view.settings_notice[0]=0;
                    audio_play(SOUND_MOVE);dirty=true;
                }
            }
            buttons=0;hit=UI_NONE;
        }
        if(view.settings_open && view.settings_page==UI_UPDATE_PAGE && !view.queue_open &&
           !view.offer_open && !view.delete_dialog && hit!=UI_QUEUE) {
            const bool busy=drive_view()->busy || lan_transfer_active() || send_queue_busy() ||
                file_browser_view()->loading || saves_background_busy() || audio_picker_busy();
            dirty|=update_input(hit,buttons,&network,&ac,busy);
            if(view.update_from_system_storage && view.settings_page!=UI_UPDATE_PAGE){
                view.update_from_system_storage=false;view.settings_open=false;
            }
            buttons=0;hit=UI_NONE;
        }
        if(view.settings_open && view.settings_page==4 && !view.cache_page && !view.queue_open &&
           !view.offer_open && !view.delete_dialog && hit!=UI_QUEUE) {
            if(view.music_remove) {
                if(hit==UI_MUSIC_REMOVE_CANCEL || (buttons&VPAD_BUTTON_B)) {
                    view.music_remove=false;audio_play(SOUND_BACK);dirty=true;
                } else if(hit==UI_MUSIC_REMOVE_ACCEPT || (buttons&VPAD_BUTTON_A)) {
                    const bool removed=audio_library_remove(view.music_remove_id);
                    view.music_count=audio_list_tracks();
                    if(view.settings_selected>=view.music_count)
                        view.settings_selected=view.music_count?view.music_count-1:0;
                    view.music_remove=false;view.music_remove_id[0]=0;dirty=true;
                    snprintf(view.settings_notice,sizeof(view.settings_notice),"%s",removed?
                        view.music_count?cc_text(CC_TX_TRACK_REMOVED_0770):cc_text(CC_TX_LIBRARY_EMPTY_MUSIC_DISABLED_0216):
                        cc_text(CC_TX_COULD_NOT_REMOVE_THE_TRACK_CHECK_SD_0700));
                    audio_play(removed?SOUND_ACCEPT:SOUND_ERROR);
                }
            } else if(hit==UI_BACK || (buttons&VPAD_BUTTON_B)) {
                view.settings_page=2;view.settings_selected=6;
                view.settings_notice[0]=0;audio_play(SOUND_BACK);dirty=true;
            } else if(audio_has_hidden_system_music() && (hit==UI_MUSIC_RESTORE || (buttons&VPAD_BUTTON_L))) {
                const bool ok=audio_restore_system_music();view.music_count=audio_list_tracks();
                snprintf(view.settings_notice,sizeof(view.settings_notice),"%s",cc_text(ok?CC_TX_SYSTEM_MUSIC_RESTORED:CC_TX_SYSTEM_MUSIC_RESTORE_FAILED));
                audio_play(ok?SOUND_ACCEPT:SOUND_ERROR);dirty=true;
            } else if(hit==UI_MUSIC_ADD || (buttons&VPAD_BUTTON_Y)) {
                audio_picker_open();view.settings_page=3;view.settings_selected=0;
                view.settings_notice[0]=0;audio_play(SOUND_OPEN);dirty=true;
            } else if(hit==UI_MUSIC_REMOVE || (buttons&VPAD_BUTTON_X)) {
                if(view.settings_selected<view.music_count) {
                    const char *id=audio_library_id(view.settings_selected);
                    if(id) {
                        snprintf(view.music_remove_id,sizeof(view.music_remove_id),"%s",id);
                        view.music_remove=true;audio_play(SOUND_OPEN);dirty=true;
                    }
                }
            } else {
                if((buttons&VPAD_BUTTON_UP) && view.settings_selected) {
                    --view.settings_selected;audio_scroll_step(false,-1);dirty=true;
                } else if((buttons&VPAD_BUTTON_DOWN) && view.settings_selected+1<view.music_count) {
                    ++view.settings_selected;audio_scroll_step(false,1);dirty=true;
                }
                if(hit>=0 && (size_t)hit<view.music_count)view.settings_selected=(size_t)hit;
                if(view.settings_selected<view.music_count && (hit>=0 || (buttons&VPAD_BUTTON_A))) {
                    const bool chosen=audio_library_select(view.settings_selected);
                    snprintf(view.settings_notice,sizeof(view.settings_notice),"%s",chosen?
                        cc_text(CC_TX_TRACK_SELECTED_0771):cc_text(CC_TX_COULD_NOT_PLAY_TRACK_0699));
                    audio_play(chosen?SOUND_ACCEPT:SOUND_ERROR);dirty=true;
                }
            }
            buttons=0;hit=UI_NONE;
        }
#include "debug_input.inc"
        if(view.settings_open&&view.settings_page==UI_MUSIC_CUSTOM_PAGE&&!view.cache_page&&!view.queue_open&&!view.offer_open&&!view.alerts_modal&&!view.workspace_nav&&!view.resting){
            const unsigned custom=(buttons&VPAD_BUTTON_UP?UI_MC_UP:0)|(buttons&VPAD_BUTTON_DOWN?UI_MC_DOWN:0)|(buttons&VPAD_BUTTON_LEFT?UI_MC_LEFT:0)|(buttons&VPAD_BUTTON_RIGHT?UI_MC_RIGHT:0)|
                (buttons&VPAD_BUTTON_A?UI_MC_A:0)|(buttons&VPAD_BUTTON_B?UI_MC_B:0)|(buttons&VPAD_BUTTON_L?UI_MC_L:0)|(buttons&VPAD_BUTTON_R?UI_MC_R:0)|
                (buttons&VPAD_BUTTON_X?UI_MC_RESET:0)|(buttons&VPAD_BUTTON_Y?UI_MC_SAVE:0);
            dirty|=ui_music_custom_input(&view,sd?WHBGetSdCardMountPath():NULL,hit,custom);
            buttons=0;hit=UI_NONE;
        }
        if(!view.settings_open||view.settings_page!=UI_MUSIC_CUSTOM_PAGE){
            ui_music_custom_cancel();view.music_exit_prompt=false;
            if(view.music_exit_target && view.settings_open && view.settings_page==1){
                const unsigned choose=view.music_exit_target-1;
                const int sections[]={UI_HOME,UI_LOCAL,UI_CLOUD,UI_SAVED,UI_FILES,UI_GALLERY,UI_HISTORY,UI_SETTINGS};
                view.music_exit_target=0;view.workspace_nav=false;
                if(choose<8){
                    view.workspace_cursor=choose;
                    if(choose==7){view.settings_page=view.cache_page=0;view.settings_selected=0;view.music_count=audio_list_tracks();}
                    else {view.settings_open=false;open_section(sections[choose]);}
                    audio_play(SOUND_TAB);dirty=true;buttons=0;hit=UI_NONE;
                }
            }else view.music_exit_target=0;
        }
#include "help_input.inc"
        if(view.settings_open&&view.settings_page==UI_APPEARANCE_PROFILES_PAGE&&!view.cache_page&&!view.queue_open&&!view.offer_open&&!view.alerts_modal&&!view.workspace_nav&&!view.resting){
            const unsigned profile_input=(buttons&VPAD_BUTTON_UP?UI_AP_PROFILE_UP:0)|(buttons&VPAD_BUTTON_DOWN?UI_AP_PROFILE_DOWN:0)|
                (buttons&VPAD_BUTTON_LEFT?UI_AP_PROFILE_LEFT:0)|(buttons&VPAD_BUTTON_RIGHT?UI_AP_PROFILE_RIGHT:0)|
                (buttons&VPAD_BUTTON_A?UI_AP_PROFILE_A:0)|(buttons&VPAD_BUTTON_B?UI_AP_PROFILE_B:0);
            dirty|=ui_appearance_profiles_input(&view,profile_input,hit,sd?WHBGetSdCardMountPath():NULL);
            buttons=0;hit=UI_NONE;
        }
        if(!view.settings_open||view.settings_page!=UI_APPEARANCE_PROFILES_PAGE)view.appearance_profile_confirm=false;
#include "diagnostics_input.inc"
        if (view.settings_open && view.settings_page!=UI_DEBUG_PAGE && view.settings_page!=UI_SAVE_LAYOUT_PAGE && view.settings_page!=UI_UPDATE_PAGE &&
            view.settings_page!=UI_NOTCH_PREVIEW_PAGE && view.settings_page!=UI_MUSIC_CUSTOM_PAGE && view.settings_page!=UI_APPEARANCE_PROFILES_PAGE && view.settings_page!=UI_DIAGNOSTICS_PAGE &&
            view.settings_page!=4 && view.settings_page!=UI_HELP_PAGE && view.settings_page!=UI_SUPPORT_PAGE &&
            !view.queue_open && hit != UI_QUEUE && !(buttons & VPAD_BUTTON_ZR)) {
            if(!view.cache_page && !view.lan_private_ips &&
                (view.settings_page==5 || (view.settings_page==12 && speed_has_network())) &&
                (hit==UI_LAN_SHOW_IP || (buttons&VPAD_BUTTON_Y))) {
                view.lan_show_ip=!view.lan_show_ip;
                audio_play(SOUND_KEY);dirty=true;
                hit=UI_NONE;buttons&=~(VPAD_BUTTON_Y|VPAD_BUTTON_A);
            }
            if(view.settings_page==13 && !view.cache_page && !view.lan_private_ips &&
               (hit==UI_LAN_PERMISSIONS_IP || (buttons&VPAD_BUTTON_Y))) {
                view.lan_rules_show_ip=!view.lan_rules_show_ip;
                audio_play(SOUND_KEY);dirty=true;
                hit=UI_NONE;buttons&=~(VPAD_BUTTON_Y|VPAD_BUTTON_A);
            }
            size_t elements = view.cache_page==1?5:view.cache_page==2?1:
                view.cache_page==3?2:view.cache_page>=4?0:ui_settings_count(&view);
            if(view.cache_page==3 && (buttons&(VPAD_BUTTON_LEFT|VPAD_BUTTON_RIGHT)))
                view.settings_selected=(buttons&VPAD_BUTTON_RIGHT)?1:0;
            if(view.settings_page==UI_EFFECTS_PAGE&&!view.cache_page){
                if(hit<=UI_EFFECT_PREVIEW_0 && hit>UI_EFFECT_PREVIEW_0-SOUND_REST_POUR){
                    view.settings_selected=2u+(unsigned)(UI_EFFECT_PREVIEW_0-hit);
                    audio_preview_cue((SoundCue)(view.settings_selected-2));hit=UI_NONE;buttons=0;dirty=true;
                }else if((buttons&VPAD_BUTTON_X)&&view.settings_selected>=2){
                    audio_preview_cue((SoundCue)(view.settings_selected-2));hit=UI_NONE;buttons=0;dirty=true;
                }
            }
            if(hit>=0){
                const bool valid=!view.cache_page&&!view.settings_page?
                    ui_settings_root_action((size_t)hit):((size_t)hit<elements||
                        (view.settings_page==1&&hit==UI_ASYM_CHOICE&&ui_experimental_enabled()));
                if(valid)view.settings_selected=(size_t)hit;
                else hit=UI_NONE;
            }
            if(!view.cache_page && !view.settings_page && (hit==UI_SETTINGS_SCROLL_UP || hit==UI_SETTINGS_SCROLL_DOWN)) {
                ui_settings_scroll(&view,hit==UI_SETTINGS_SCROLL_UP?-1:1);hit=UI_NONE;buttons=0;dirty=true;
            }
            if (!view.cache_page && (view.settings_page==0 || view.settings_page==1 || view.settings_page==2 ||
                view.settings_page==5 || view.settings_page==11 || view.settings_page==UI_INPUT_SETTINGS_PAGE)) {
                int dx=(buttons&VPAD_BUTTON_RIGHT)?1:(buttons&VPAD_BUTTON_LEFT)?-1:0;
                int dy=(buttons&VPAD_BUTTON_DOWN)?1:(buttons&VPAD_BUTTON_UP)?-1:0;
                if(view.settings_page==2 && (!audio_has_tracks() || !audio_music_output_available()) && (view.settings_selected<4 || view.settings_selected==8))view.settings_selected=6;
                if(dx||dy) {
                    const size_t next=ui_settings_move(view.settings_page,view.settings_selected,dy?0:dx,dy);
                    if(view.settings_page!=2 || (audio_has_tracks() && audio_music_output_available()) || (next>=4 && next!=8))view.settings_selected=next;
                }
            } else if (buttons & VPAD_BUTTON_UP && view.settings_selected) --view.settings_selected;
            else if (buttons & VPAD_BUTTON_DOWN) {
                if (view.settings_selected+1<elements) ++view.settings_selected;
                else if (elements && !view.list_edge) { view.list_edge=OSGetSystemTime(); audio_play(SOUND_KEY); }
            }
            if(!view.cache_page && !view.settings_page)ui_settings_reveal(&view);
            bool level = view.settings_page==2 && view.settings_selected>=3 && view.settings_selected<=5;
            bool remote_level=view.settings_page==2&&view.settings_selected==10;
            bool music_order=view.settings_page==2&&view.settings_selected==12;
            bool effect_page=view.settings_page==UI_EFFECTS_PAGE&&!view.cache_page;
            /* Acerca de: ←/→ cambia entre Acerca / Agradecimientos / Licencia / Términos. */
            if(view.settings_page>=7 && view.settings_page<=10 && hit==UI_CREDIT_SECTION_NEXT){
                buttons|=VPAD_BUTTON_RIGHT;hit=UI_NONE;
            }
            if(view.settings_page==8 && (hit==UI_CREDIT_NEXT || hit==UI_CREDIT_PREVIOUS)){
                if(hit==UI_CREDIT_NEXT && view.settings_selected+1<elements)++view.settings_selected;
                if(hit==UI_CREDIT_PREVIOUS && view.settings_selected)--view.settings_selected;
                buttons=0;hit=UI_NONE;audio_play(SOUND_KEY);dirty=true;
            }
            if (view.settings_page>=7 && view.settings_page<=10 && (buttons & (VPAD_BUTTON_LEFT|VPAD_BUTTON_RIGHT))) {
                view.settings_page = 7 + (view.settings_page - 7 +
                    ((buttons & VPAD_BUTTON_LEFT) ? 3 : 1)) % 4;
                view.settings_selected=0;dirty=true;
                view.settings_notice[0] = 0;
                audio_play(SOUND_KEY);
            }
            const bool connection_back=(view.settings_page==UI_EXPERIMENTAL_PAGE || view.settings_page==UI_LANGUAGE_PAGE || view.settings_page==5 || view.settings_page==12 || view.settings_page==13) &&
                (hit==UI_BACK || (buttons&VPAD_BUTTON_B));
            if (elements && !connection_back && !(view.settings_page==2 && (view.settings_selected<4 || view.settings_selected==8) && (!audio_has_tracks() || !audio_music_output_available())) &&
                (hit >= 0 || (buttons & VPAD_BUTTON_A) || ((level||remote_level||music_order||effect_page) && (buttons & (VPAD_BUTTON_LEFT|VPAD_BUTTON_RIGHT))))) {
                size_t index = view.settings_selected;
                if(effect_page){
                    const int dir=(buttons&VPAD_BUTTON_LEFT)?-1:1;
                    if(!index){
                        if(buttons&(VPAD_BUTTON_LEFT|VPAD_BUTTON_RIGHT)){
                            bool ok=audio_adjust(1,dir);
                            snprintf(view.settings_notice,sizeof(view.settings_notice),"%s",ok?"":cc_text(CC_TX_LEVEL_APPLIED_COULD_NOT_SAVE_TO_SD_0628));
                            audio_preview_cue(SOUND_ACCEPT);
                        }
                    }else if(index==1){audio_cycle_effect_bank(dir);audio_preview_cue(SOUND_ACCEPT);}
                    else if(index<2+SOUND_REST_POUR){audio_cycle_effect_choice((SoundCue)(index-2),dir);audio_preview_cue((SoundCue)(index-2));}
                    dirty=true;
                } else if (!view.settings_page && !view.cache_page && index == 1) {
                    cache_begin(false);audio_play(SOUND_OPEN);
                } else if (view.cache_page==1) {
                    view.cache_group=(unsigned)index;view.cache_page=2;view.settings_selected=0;
                    view.settings_notice[0]=0;audio_play(SOUND_OPEN);
                } else if(view.cache_page==2) {
                    unsigned g=view.cache_group;
                    view.cache_expected=g==4?view.media_cache_count:g==3?view.cache.counts[0]+view.cache.counts[1]:view.cache.counts[g];
                    if(view.cache.ready && view.cache_expected){
                        view.cache_page=3;view.settings_selected=0;audio_play(SOUND_KEY);
                    } else audio_play(SOUND_KEY);
                } else if(view.cache_page==3 && !index){
                    view.cache_page=2;view.settings_selected=0;audio_play(SOUND_BACK);
                } else if(view.cache_page==3 && index==1 && view.cache.ready && view.cache_expected){
                    home_menu_protect();cache_begin(true);audio_play(SOUND_START);
                } else if(!view.settings_page && index==UI_EXPERIMENTAL_TILE) {
                    view.settings_page=UI_EXPERIMENTAL_PAGE;view.settings_selected=0;
                    view.settings_notice[0]=0;audio_play(SOUND_OPEN);dirty=true;
                } else if(view.settings_page==UI_EXPERIMENTAL_PAGE) {
                    const bool ok=ui_experimental_toggle(sd?WHBGetSdCardMountPath():NULL);
                    snprintf(view.settings_notice,sizeof(view.settings_notice),"%s",cc_text(ok?CC_TX_PREFERENCE_SAVED_0775:CC_TX_APPLIED_FOR_THIS_SESSION_ONLY_COULD_NO_0172));
                    audio_play(ok?SOUND_ACCEPT:SOUND_KEY);dirty=true;
                } else if(!view.settings_page && index==UI_SETUP_SETTINGS_TILE) {
                    setup_nav_repeat=(NavRepeat){0};setup_stick=0;ui_scroll_abort(1);ui_scroll_abort(2);
                    view.setup=(SetupWizard){.active=true,.contact=touched,
                        .prefs=ui_setup_current(view.lan_private_ips,view.lan_live_status)};
                    view.settings_notice[0]=0;audio_play(SOUND_OPEN);
                } else if(!view.settings_page && index==UI_DEBUG_SETTINGS_TILE) {
                    view.settings_page=UI_DEBUG_PAGE;view.debug=(CcDebugView){.oldest=true,.follow=true,.focus=DBG_UI_ROW+CC_DBG_ROWS-1};cc_debug_view(&view.debug);
                    view.settings_notice[0]=0;audio_play(SOUND_OPEN);
                } else if (!view.settings_page && index==UI_LANGUAGE_SETTINGS_TILE) {
                    view.settings_page=UI_LANGUAGE_PAGE;
                    const CcLanguageMode mode=cc_language_mode();
                    view.settings_selected=mode==CC_LANG_SYSTEM?0:mode==CC_LANG_SPANISH?1:2;
                    view.settings_notice[0]=0;audio_play(SOUND_OPEN);
                } else if(view.settings_page==UI_LANGUAGE_PAGE){
                    const CcLanguageMode mode=index==0?CC_LANG_SYSTEM:index==1?CC_LANG_SPANISH:CC_LANG_ENGLISH;
                    bool ok=cc_language_set(mode);
                    snprintf(view.settings_notice,sizeof(view.settings_notice),"%s",cc_text(ok?CC_TX_LANGUAGE_SAVED_0504:CC_TX_LANGUAGE_APPLIED_FOR_THIS_SESSION_ONLY_0503));
                    audio_play(ok?SOUND_ACCEPT:SOUND_KEY);dirty=true;
                } else if (!view.settings_page) {
                    view.settings_page=index==UI_DIAGNOSTICS_SETTINGS_TILE?UI_DIAGNOSTICS_PAGE:index==UI_UPDATE_SETTINGS_TILE?UI_UPDATE_PAGE:
                        index==UI_INPUT_SETTINGS_TILE?UI_INPUT_SETTINGS_PAGE:
                        index==0?1:index==2?2:index==3?5:index==4?6:index==6?11:7;
                    if(view.settings_page==5||view.settings_page==UI_DIAGNOSTICS_PAGE)lan_network_info(&view.lan_network);
                    if(view.settings_page==UI_UPDATE_PAGE) {
                        /* Distinguish failure before/after the first presented frame. */
                        update_entry_pending=true;cc_runtime_event(CC_LOG_UPDATE,200);
                        view.update_notes_full=view.update_notes_current=view.update_notes_from_offer=false;
                        view.update_confirm=false;
                        view.workspace_nav=false;
                        view.update_scroll=0;
                        audio_play(SOUND_OPEN);
                    }
                    view.settings_selected=view.settings_page==1?ui_appearance_open():view.settings_page==UI_INPUT_SETTINGS_PAGE?ui_controller_style():
                        view.settings_page==2 && (!audio_has_tracks() || !audio_music_output_available())?6:0;
                    view.settings_notice[0]=0;
                } else if (view.settings_page>=7 && view.settings_page<=10) {
                    /* El código QR abre el repositorio desde otro dispositivo. */
                    snprintf(view.settings_notice,sizeof(view.settings_notice),
                             cc_text(CC_TX_OPEN_ON_YOUR_PC_OR_PHONE_S_0114), "github.com/CubyCuboy/Cream-Cloud");
                    audio_play(SOUND_ACCEPT);
                } else if (view.settings_page==6) {
                    const char *mount=sd?WHBGetSdCardMountPath():NULL;
                    if(index==1){
                        view.online_sharing=!view.online_sharing;
                        bool ok=rest_write_power_bool(mount,"online-sharing.cfg",view.online_sharing);
                        snprintf(view.settings_notice,sizeof(view.settings_notice),"%s",cc_text(ok?CC_TX_PREFERENCE_SAVED_0775:CC_TX_APPLIED_FOR_THIS_SESSION_ONLY_COULD_NO_0172));
                        audio_play(ok?SOUND_TAB:SOUND_KEY);
                    }else if(index==2){
                        home_menu_protect();
                        bool ok=archive_clear_online_cache(mount);
                        snprintf(view.settings_notice,sizeof(view.settings_notice),"%s",ok ?
                            cc_text(CC_TX_CACHE_CLEARED_REBUILT_WHEN_YOU_EXPORT_0239):
                            cc_text(CC_TX_WAIT_FOR_TRANSFER_TO_FINISH_OR_CHECK_S_0435));
                        audio_play(ok?SOUND_ACCEPT:SOUND_ERROR);
                    }else{
                        view.online_plan_stage=1;view.online_plan_cursor=0;view.online_plan=(OnlineExportPlan){0};
                        view.online_plan_profile[0]=0;view.settings_notice[0]=0;audio_play(SOUND_OPEN);
                    }
                } else if (view.settings_page==5) {
                    view.settings_notice[0]=0;
                    if(index==0) {
                        const bool ok=lan_cycle_rule();
                        snprintf(view.settings_notice,sizeof(view.settings_notice),"%s",ok?
                            cc_text(CC_TX_RECEPTION_RULE_SAVED_0869):cc_text(CC_TX_COULD_NOT_SAVE_RULE_ON_SD_0678));
                        audio_play(ok?SOUND_ACCEPT:SOUND_ERROR);
                    } else if(index==1) {
                        view.lan_private_ips=!view.lan_private_ips;
                        if(view.lan_private_ips) {
                            view.lan_show_ip=false;view.dock_show_ip=false;view.lan_rules_show_ip=false;
                            view.lan_peer_ip_host[0]=0;view.lan_peer_ip_port=0;
                        }
                    } else if(index==2) view.lan_live_status=!view.lan_live_status;
                    else if(index==3) {
                        view.settings_page=12;view.settings_selected=0;
                        speed_open(sd?WHBGetSdCardMountPath():NULL);
                        lan_network_info(&view.lan_network);
                        audio_play(SOUND_OPEN);
                    } else if(index==4) {
                        view.settings_page=13;view.settings_selected=0;
                        view.lan_rule_addresses=false;view.lan_rules_show_ip=false;
                        audio_play(SOUND_OPEN);
                    } else if(index>=5&&index<=7){
                        const bool ok=drive_timezone_set(cloud_zone_edit(drive_timezone(),(unsigned)index-5));
                        if(!ok)snprintf(view.settings_notice,sizeof(view.settings_notice),"%s",cc_text(CC_TX_APPLIED_FOR_THIS_SESSION_ONLY_COULD_NO_0172));
                        audio_play(ok?SOUND_KEY:SOUND_ERROR);dirty=true;
                    }
                    if(index==1 || index==2) {
                        const bool ok=lan_save_connection_prefs(view.lan_private_ips,view.lan_live_status);
                        snprintf(view.settings_notice,sizeof(view.settings_notice),"%s",ok?
                            cc_text(CC_TX_PREFERENCE_SAVED_0775):cc_text(CC_TX_APPLIED_FOR_THIS_SESSION_ONLY_COULD_NO_0172));
                        audio_play(ok?SOUND_ACCEPT:SOUND_KEY);
                    }
                } else if(view.settings_page==12) {
                    SpeedStage phase=speed_view()->stage;
                    if(phase>=SPEED_LATENCY && phase<=SPEED_UPLOAD)speed_cancel();
                    else {
                        if(!network)network=start_network(&ac);
                        if(!network || !speed_start()) {
                            snprintf(view.settings_notice,sizeof(view.settings_notice),"%s",
                                network && speed_has_network()?cc_text(CC_TX_COULD_NOT_START_TEST_0549):
                                cc_text(CC_TX_OFFLINE_LAST_MEASUREMENT_RETAINED_0962));
                            audio_play(SOUND_ERROR);
                        } else {
                            lan_network_info(&view.lan_network);
                            view.settings_notice[0]=0;
                            audio_play(SOUND_START);
                        }
                    }
                } else if(view.settings_page==UI_INPUT_SETTINGS_PAGE) {
                    if(index==CONTROL_POWER_SETTINGS){
                        view.rest_controller_menu=true;view.rest_controller_cursor=0;view.rest_disconnect_target=view.rest_power_stage=0;view.rest_gamepad_live=gamepad_live;
                        view.settings_notice[0]=0;rest_probe_controllers(&view);
                        view.rest_entry_choices=rest_preferred_choices(&view,controller_now);
                        view.rest_entry_keeper_live=rest_entry_keeper_valid(view.rest_entry_keep,view.rest_entry_keep_generation,
                            view.rest_controller_mask,gamepad_live,external_episode,external_seen,controller_now);
                        audio_play(SOUND_OPEN);
                    }else if(index==CONTROL_SENSOR_BAR){
                        view.sensor_bar_auto=!view.sensor_bar_auto;sensor_poll_at=0;sensor_auto.attempted=false;
                        view.sensor_bar_status=view.sensor_bar_auto?REST_SENSOR_WAITING:REST_SENSOR_DISABLED;
                        bool ok=rest_save_sensor_preference(sd?WHBGetSdCardMountPath():NULL,view.sensor_bar_auto);
                        snprintf(view.settings_notice,sizeof(view.settings_notice),"%s",cc_text(ok?CC_TX_PREFERENCE_SAVED_0775:CC_TX_APPLIED_FOR_THIS_SESSION_ONLY_COULD_NO_0172));
                        audio_play(ok?SOUND_ACCEPT:SOUND_KEY);
                    }else if(index==CONTROL_TOUCH_OPTION && !gamepad_a && !gamepad_touch_hit) {
                        snprintf(view.settings_notice,sizeof(view.settings_notice),
                            cc_text(CC_TX_TOUCH_CAN_ONLY_BE_CHANGED_FROM_THE_GAM_0988));
                        audio_play(SOUND_KEY);
                    } else {
                        const bool ok=ui_select_input_option(sd?WHBGetSdCardMountPath():NULL,(unsigned)index);
                        snprintf(view.settings_notice,sizeof(view.settings_notice),"%s",
                            ok?cc_text(CC_TX_PREFERENCE_SAVED_0775):cc_text(CC_TX_APPLIED_FOR_THIS_SESSION_ONLY_COULD_NO_0172));
                        audio_play(ok?SOUND_ACCEPT:SOUND_KEY);
                    }
                } else if(view.settings_page==13) {
                    LanServer peer;
                    if(!view.lan_rule_addresses && lan_permission_group_size(index)>1) {
                        view.lan_rule_group=index;view.lan_rule_addresses=true;view.settings_selected=0;
                        view.settings_notice[0]=0;audio_play(SOUND_OPEN);
                    } else if(view.lan_rule_addresses?lan_permission_group_peer(view.lan_rule_group,index,&peer):
                                                         lan_permission_group_peer(index,0,&peer)) {
                        const bool ok=lan_cycle_device_rule(&peer);
                        snprintf(view.settings_notice,sizeof(view.settings_notice),"%s",
                            ok?cc_text(CC_TX_PERMISSION_UPDATED_0762):cc_text(CC_TX_COULD_NOT_SAVE_PERMISSION_0673));
                        audio_play(ok?SOUND_ACCEPT:SOUND_ERROR);
                    }
                } else if(view.settings_page==11) {
                    if(index==UI_NOTCH_PREVIEW_OPTION){
                        view.settings_page=UI_NOTCH_PREVIEW_PAGE;view.settings_selected=0;
                        memset(view.demo_alert_outcome,0,sizeof(view.demo_alert_outcome));view.inbox_demo=(NoticeDemo){0};
                        view.notch_preview_scenario=4;view.notch_preview_level=0;view.notch_preview_tab=DOCK_LINKS;
                        view.preview_halted=false;view.notch_preview_pinned=false;view.notch_preview_started=OSGetSystemTime();
                        view.notch_preview_peer=view.notch_preview_transfer=0;view.notch_preview_focus=-1;
                        view.notch_preview_paused=view.notch_preview_cancelled=view.notch_preview_priority=view.notch_preview_ips=view.notch_preview_disconnected=0;
                        view.notch_preview_probe=view.notch_preview_pinned_key=0;
                        memset(view.notch_preview_pause_tick,0,sizeof(view.notch_preview_pause_tick));
                view.notch_preview_completed=0;preview_reset(&view.preview_queue,OSTicksToMilliseconds(view.notch_preview_started));
                        memset(view.notch_preview_pause_total,0,sizeof(view.notch_preview_pause_total));
                        view.notch_preview_changed=0;audio_play(SOUND_OPEN);
                    } else {
                    bool ok=ui_toggle_notch_setting(sd?WHBGetSdCardMountPath():NULL,(unsigned)index);
                    if(index==UI_NOTCH_MUSIC_OPTION&&!audio_now_playing_enabled())view.now_music.since=0;
                    snprintf(view.settings_notice,sizeof(view.settings_notice),"%s",ok?cc_text(CC_TX_PREFERENCE_SAVED_0775):cc_text(CC_TX_APPLIED_FOR_THIS_SESSION_ONLY_0171));
                    audio_play(ok?SOUND_ACCEPT:SOUND_KEY);
                    }
                } else if(view.settings_page==1 && index==APPEARANCE_PROFILES){
                    ui_appearance_profiles_open(&view,sd?WHBGetSdCardMountPath():NULL);audio_play(SOUND_OPEN);dirty=true;
                } else if(view.settings_page==1 && index==APPEARANCE_MUSIC_CUSTOM){
                    if(ui_music_custom_open(&view)){audio_play(SOUND_OPEN);dirty=true;}
                } else if(view.settings_page==1 && index==APPEARANCE_SAVE_GRID) {
                    view.settings_page=UI_SAVE_LAYOUT_PAGE;
                    view.saved_preview_grid=ui_saved_grid_preference();
                    view.saved_preview_cursor=0;view.settings_notice[0]=0;
                    audio_play(SOUND_OPEN);
                } else if(view.settings_page==1 && index==UI_ASYM_CHOICE) {
                    if(ui_experimental_enabled()){
                        const bool ok=ui_select_appearance_choice(sd?WHBGetSdCardMountPath():NULL,index);
                        snprintf(view.settings_notice,sizeof(view.settings_notice),"%s",cc_text(!ok?CC_TX_APPLIED_FOR_THIS_SESSION_ONLY_COULD_NO_0172:
                            ui_asym_needs_restart()?CC_TX_ASYM_RESTART:CC_TX_PREFERENCE_SAVED_0775));
                        audio_play(ok?SOUND_ACCEPT:SOUND_KEY);dirty=true;
                    }
                } else if (view.settings_page==1 && ui_appearance_locked_hint(index)) {
                    snprintf(view.settings_notice,sizeof(view.settings_notice),"%s",ui_appearance_locked_hint(index));
                    audio_play(SOUND_KEY); /* read-only package preview; never save */
                } else if (view.settings_page==1 && index) {
                    bool ok=ui_select_appearance_choice(sd?WHBGetSdCardMountPath():NULL,index);
                    snprintf(view.settings_notice,sizeof(view.settings_notice),"%s",
                        index==APPEARANCE_CLOCK ? (ok?cc_text(CC_TX_CLOCK_PREFERENCE_SAVED_0774):cc_text(CC_TX_CLOCK_APPLIED_FOR_THIS_SESSION_ONLY_0874)) :
                        (ok?cc_text(CC_TX_THEME_SAVED_1019):cc_text(CC_TX_THEME_APPLIED_FOR_THIS_SESSION_ONLY_CH_1018)));
                    audio_play(ok ? SOUND_ACCEPT : SOUND_KEY);
                } else if (view.settings_page==1) {
                    bool ok=ui_toggle_tv_hd(sd ? WHBGetSdCardMountPath() : NULL);
                    snprintf(view.settings_notice,sizeof(view.settings_notice),"%s",ok ? cc_text(CC_TX_REOPEN_CREAM_CLOUD_TO_APPLY_RESOLUTION_0840) : cc_text(CC_TX_COULD_NOT_SAVE_RESOLUTION_0679));
                } else if (level) {
                    int direction=(buttons & VPAD_BUTTON_LEFT) ? -1 : 1;
                    bool adjust=(buttons&(VPAD_BUTTON_LEFT|VPAD_BUTTON_RIGHT))!=0;
                    bool ok=!adjust||audio_adjust(index-3,direction);
                    snprintf(view.settings_notice,sizeof(view.settings_notice),"%s",ok ? "" : cc_text(CC_TX_LEVEL_APPLIED_COULD_NOT_SAVE_TO_SD_0628));
                    if(adjust&&index==5) {
                        static const uint8_t vibration_sample[]={0xff};
                        controller_rumble_pulse(vibration_sample,8,(unsigned)audio_level(2));
                    } else if(adjust)audio_play(SOUND_KEY);
                } else if(view.settings_page==2 && index==11) {
                    audio_toggle_shared_playback();
                    view.settings_notice[0]=0;audio_play(SOUND_TAB);dirty=true;
                } else if(view.settings_page==2 && index==12) {
                    bool saved=audio_cycle_music_order((buttons&VPAD_BUTTON_LEFT)?-1:1);
                    snprintf(view.settings_notice,sizeof(view.settings_notice),"%s",saved?"":cc_text(CC_TX_COULD_NOT_SAVE_PREFERENCE_0677));
                    audio_play(SOUND_TAB);dirty=true;
                } else if(view.settings_page==2 && index>=9 && index<=10) {
                    if(index==9){view.settings_page=UI_EFFECTS_PAGE;view.settings_selected=0;audio_play(SOUND_OPEN);}
                    else {
                        /* A/touch follows exactly the other 0–100 sliders; the
                         * physical preview never passes through the TV mixer. */
                        if(buttons&(VPAD_BUTTON_LEFT|VPAD_BUTTON_RIGHT))audio_adjust_remote_speaker((buttons&VPAD_BUTTON_LEFT)?-1:1);
                    }
                    view.settings_notice[0]=0;dirty=true;
                } else if(view.settings_page==2 && index==8) {
                    audio_toggle_music_loop();
                    snprintf(view.settings_notice,sizeof(view.settings_notice),"%s",audio_loop_music()?cc_text(CC_TX_REPEAT_ENABLED_0880):cc_text(CC_TX_REPEAT_DISABLED_0881));
                    audio_play(SOUND_TAB);
                } else if (view.settings_page==2 && index==7) {
                    audio_picker_open(); view.settings_page=3; view.settings_selected=0; view.settings_notice[0]=0;
                } else if (view.settings_page==2 && index==6) {
                    view.settings_page=4;view.settings_selected=0;view.music_count=audio_list_tracks();
                    view.music_remove=false;view.settings_notice[0]=0;
                } else {
                    bool ok=index==1 ? audio_toggle_music() : audio_skip_track(index==0 ? -1 : 1);
                    snprintf(view.settings_notice,sizeof(view.settings_notice),"%s",ok ? cc_text(CC_TX_PREFERENCE_APPLIED_0773) : cc_text(CC_TX_COULD_NOT_OPEN_TRACK_0657));
                }
            }
            if (hit == UI_BACK || (buttons & VPAD_BUTTON_B)) {
                if(view.settings_page==13 && view.lan_rule_addresses) {
                    view.lan_rule_addresses=false;view.settings_selected=view.lan_rule_group;
                    view.settings_notice[0]=0;audio_play(SOUND_BACK);
                } else if (view.settings_page) {
                    unsigned previous=view.settings_page;
                    if(previous==12)speed_cancel();
                    if(previous==13)view.lan_rules_show_ip=false;
                    view.settings_page=previous==12&&view.diagnostics.speed_return?UI_DIAGNOSTICS_PAGE:previous==3 || previous==4 || previous==UI_EFFECTS_PAGE ? 2 : previous==12 || previous==13 ? 5 : 0;
                    view.settings_selected=previous==UI_EXPERIMENTAL_PAGE?UI_EXPERIMENTAL_TILE:previous==UI_MOVEMENT_PAGE?UI_MOVEMENT_TILE:previous==UI_LANGUAGE_PAGE ? UI_LANGUAGE_SETTINGS_TILE :previous==UI_INPUT_SETTINGS_PAGE ? UI_INPUT_SETTINGS_TILE :
                        previous==UI_EFFECTS_PAGE?9:previous==12 ? 3 : previous==13 ? 4 : previous==3 ? 7 : previous==4 ? 6 : previous==5 ? 3 :
                        previous==2 ? 2 : previous==6 ? 4 : previous==11 ? 6 : (previous>=7 && previous<=10) ? 5 : 0;
                    if(previous==12&&view.diagnostics.speed_return){view.diagnostics.speed_return=false;view.settings_selected=CC_DIAG_NETWORK;}
                    view.music_count=audio_list_tracks(); view.settings_notice[0]=0;
                } else if(view.cache_page==1&&view.cache_from_storage){
                    view.cache_from_storage=false;view.cache_page=0;view.settings_open=false;
                } else if (!view.cache_page) view.settings_open = false;
                else {
                    if(view.cache_page<4){
                        view.cache_page=view.cache_page==1?0:view.cache_page==3?2:1;
                        view.settings_selected=view.cache_page==2?0:view.cache_page==1?view.cache_group:1;
                        view.settings_notice[0]=0;
                    }
                }
            }
            if (buttons || hit != UI_NONE) dirty = true;
            buttons = 0;
            hit = UI_NONE;
        }
        if (view.queue_open && view.dock_close_confirm) {
            if (hit==UI_ALL || (buttons&VPAD_BUTTON_A)) {
                if(view.connection_count){
                    LanServer peers_to_close[CONNECTION_LIMIT];size_t n=0;
                    for(size_t i=0;i<view.connection_count&&n<CONNECTION_LIMIT;++i)peers_to_close[n++]=view.connections[i].device;
                    drop_open(peers_to_close,n,view.dock_stop_confirm,PREVIEW_PEER_LIMIT);
                }else if(view.dock_stop_confirm&&view.hosting){lan_host_stop();lan_enabled=false;listener_ready=false;view.hosting=false;}
                view.dock_close_confirm=view.dock_stop_confirm=false;
                view.dock_link_focus=-1;
            } else if(hit==UI_BACK || (buttons&VPAD_BUTTON_B) ||
                      (view.dock_stop_confirm?!view.hosting:!view.connection_count)) {
                view.dock_close_confirm=view.dock_stop_confirm=false;
                audio_play(SOUND_BACK);
            }
            if(hit!=UI_NONE || buttons || !view.dock_close_confirm)dirty=true;
            buttons=0;hit=UI_NONE;
        }
        if(view.queue_open && view.dock_details && view.dock_tab==DOCK_LINKS &&
           view.dock_focus<0 && view.dock_link_focus<0 && (buttons&VPAD_BUTTON_RIGHT)) {
            view.dock_link_focus=ui_dock_link_move(&view,-1,0,0);
            buttons&=~VPAD_BUTTON_RIGHT;
            dirty=true;
        }
        if(view.queue_open && view.dock_details && view.dock_tab==DOCK_LINKS && view.dock_link_focus>=0) {
            if(ui_dock_link_action(&view,view.dock_link_focus)==UI_NONE) {
                view.dock_link_focus=-1;
                dirty=true;
            } else {
                const int dx=(buttons&VPAD_BUTTON_LEFT)?-1:(buttons&VPAD_BUTTON_RIGHT)?1:0;
                const int dy=(buttons&VPAD_BUTTON_UP)?-1:(buttons&VPAD_BUTTON_DOWN)?1:0;
                if(dx || dy) {
                    if(view.dock_link_focus<DOCK_SESSION_IP && dy &&
                       ((dy<0 && view.dock_peer)||(dy>0 && view.dock_peer+1<view.connection_count)))
                        view.dock_peer=dy<0?view.dock_peer-1:view.dock_peer+1;
                    else view.dock_link_focus=ui_dock_link_move(&view,view.dock_link_focus,dx,dy);
                    buttons&=~(VPAD_BUTTON_LEFT|VPAD_BUTTON_RIGHT|VPAD_BUTTON_UP|VPAD_BUTTON_DOWN);
                    dirty=true;
                }
                if((buttons&VPAD_BUTTON_A) && view.dock_link_focus>=0) {
                    if(hit==UI_NONE)hit=ui_dock_link_action(&view,view.dock_link_focus);
                    buttons&=~VPAD_BUTTON_A;
                }
            }
        }
        if(view.queue_open&&(view.dock_tab==DOCK_DOWNLOADS||view.dock_tab==DOCK_TRANSFERS)&&
           !view.dock_close_confirm && !(buttons&(VPAD_BUTTON_L|VPAD_BUTTON_R|VPAD_BUTTON_ZR|VPAD_BUTTON_B)) &&
           hit!=UI_DOCK_DETAILS&&hit!=UI_BACK&&hit!=UI_DOCK_PREVIOUS&&hit!=UI_DOCK_NEXT&&
           hit!=UI_DOCK_LINKS&&hit!=UI_DOCK_QUEUE&&hit!=UI_DOCK_DOWNLOADS&&hit!=UI_DOCK_ALERTS){
            size_t count=ui_dock_transfer_count(&view);
            if(view.dock_transfer>=count){view.dock_transfer=count?count-1:0;view.dock_transfer_focus=-1;}
            const uint64_t current_transfer=ui_dock_transfer_key(&view);
            /* Never apply a stale row action after another transfer completes. */
            if(current_transfer!=view.dock_transfer_key && (hit==UI_DOCK_TRANSFER_PAUSE||hit==UI_DOCK_TRANSFER_CANCEL||hit==UI_DOCK_TRANSFER_PRIORITY||hit==UI_DOCK_UPDATE_NOTES||hit==UI_DOCK_UPDATE_OPEN||hit==UI_DOCK_OPERATION_OPEN||(buttons&VPAD_BUTTON_A))){
                hit=UI_NONE;buttons&=~VPAD_BUTTON_A;view.dock_transfer_focus=-1;dirty=true;
            }
            if(hit>=0&&(size_t)hit<count){view.dock_transfer=(size_t)hit;view.dock_transfer_focus=-1;}
            if(buttons&VPAD_BUTTON_UP){if(view.dock_transfer)--view.dock_transfer;view.dock_transfer_focus=-1;}
            if(buttons&VPAD_BUTTON_DOWN){if(view.dock_transfer+1<count)++view.dock_transfer;view.dock_transfer_focus=-1;}
            if(view.dock_details&&(buttons&VPAD_BUTTON_RIGHT)){for(int i=view.dock_transfer_focus+1;i<5;++i)if(ui_dock_transfer_action(&view,i)!=UI_NONE){view.dock_transfer_focus=i;break;}}
            if(buttons&VPAD_BUTTON_LEFT){int i=view.dock_transfer_focus-1;while(i>=0&&ui_dock_transfer_action(&view,i)==UI_NONE)--i;view.dock_transfer_focus=i;}
            view.dock_transfer_key=ui_dock_transfer_key(&view);
            if((buttons&VPAD_BUTTON_A)&&view.dock_transfer_focus>=0)hit=ui_dock_transfer_action(&view,view.dock_transfer_focus);
            if(hit==UI_DOCK_TRANSFER_PAUSE||hit==UI_DOCK_TRANSFER_CANCEL||hit==UI_DOCK_TRANSFER_PRIORITY)
                audio_play(ui_dock_transfer_control(&view,hit)?SOUND_ACCEPT:SOUND_ERROR);
            if((hit==UI_DOCK_UPDATE_NOTES||hit==UI_DOCK_UPDATE_OPEN)&&(view.dock_transfer_key>>60)==6u&&
               (update_background_active()||update_ready_available())){
                view.queue_open=false;
                if(ui_music_custom_is_dirty(&view)){
                    dirty|=ui_music_custom_request_exit(&view,0);hit=UI_NONE;buttons=0;
                }else{
                    open_section(UI_SETTINGS);view.settings_open=true;view.settings_page=UI_UPDATE_PAGE;
                    view.update_confirm=view.update_notes_current=view.update_notes_from_offer=false;
                    view.update_notes_full=hit==UI_DOCK_UPDATE_NOTES;view.update_scroll=0;view.settings_notice[0]=0;
                    if(hit==UI_DOCK_UPDATE_OPEN)update_open_ready();
                    audio_play(SOUND_OPEN);dirty=true;
                }
            }
            if(hit==UI_DOCK_OPERATION_OPEN&&ui_dock_transfer_action(&view,4)==UI_DOCK_OPERATION_OPEN){
                view.queue_open=false;view.dock_details=false;
                history_pending_entry=true;open_section(UI_HISTORY);
                audio_play(SOUND_OPEN);dirty=true;
            }
            if(hit==UI_DOCK_PIN_ROW0)ui_toggle_transfer_pin(&view,(int)(view.dock_transfer<2?view.dock_transfer:1));
            if(hit==UI_BACK||(buttons&VPAD_BUTTON_B)){view.queue_open=false;view.dock_transfer_focus=-1;}
            dirty=dirty||hit!=UI_NONE||buttons;
            buttons=0;hit=UI_NONE;
        }
        if (view.queue_open && (buttons & (VPAD_BUTTON_LEFT | VPAD_BUTTON_RIGHT))) {
            int from = view.dock_focus < 0 ? (int)view.dock_tab : view.dock_focus;
            view.dock_focus = (int)ui_dock_step(&view,(unsigned)from,(buttons&VPAD_BUTTON_LEFT)?-1:1);
            buttons &= ~(VPAD_BUTTON_LEFT | VPAD_BUTTON_RIGHT);
            dirty = true;
        }
        if (view.queue_open && view.dock_focus >= 0 && hit!=UI_DOCK_DETAILS && !(buttons&VPAD_BUTTON_ZR)) {
            if (buttons & VPAD_BUTTON_A) {
                const int tabs[] = {UI_DOCK_LINKS,UI_DOCK_QUEUE,UI_DOCK_DOWNLOADS,UI_DOCK_ALERTS};
                hit = tabs[view.dock_focus];
            } else if (buttons & (VPAD_BUTTON_UP | VPAD_BUTTON_DOWN)) {
                view.dock_focus = -1;
                dirty = true;
            }
        }
        if (view.queue_open && (hit == UI_DOCK_ALERTS || hit == UI_DOCK_LINKS || hit == UI_DOCK_QUEUE || hit == UI_DOCK_DOWNLOADS ||
                                hit == UI_DOCK_PREVIOUS || hit == UI_DOCK_NEXT || (buttons & (VPAD_BUTTON_L | VPAD_BUTTON_R)))) {
            view.dock_focus = view.dock_link_focus = -1;
            view.dock_transfer=0;view.dock_transfer_focus=-1;
            unsigned old_tab=view.dock_tab;
            view.dock_slide_direction=(hit==UI_DOCK_PREVIOUS||(buttons&VPAD_BUTTON_L))?-1:1;
            view.dock_tab = hit == UI_DOCK_ALERTS ? DOCK_ALERTS : hit == UI_DOCK_LINKS ? DOCK_LINKS :
                hit == UI_DOCK_QUEUE ? DOCK_TRANSFERS : hit == UI_DOCK_DOWNLOADS ? DOCK_DOWNLOADS :
                ui_dock_step(&view,view.dock_tab,view.dock_slide_direction);
            if(hit==UI_DOCK_LINKS||hit==UI_DOCK_DOWNLOADS||hit==UI_DOCK_QUEUE)
                view.dock_slide_direction=view.dock_tab<old_tab?1:-1;
            view.dock_transfer_key=ui_dock_transfer_key(&view);
            view.queue_detail = false;
            dirty = true;
            buttons = 0;
            hit = UI_NONE;
        }
        if(view.queue_open && view.dock_tab!=DOCK_ALERTS) {
            unsigned tabs[3],n=ui_dock_tabs(&view,tabs);
            bool found=false;
            for(unsigned i=0;i<n;++i)if(tabs[i]==view.dock_tab)found=true;
            if(!found && n){view.dock_tab=tabs[0];view.dock_focus=view.dock_link_focus=-1;view.queue_detail=false;dirty=true;}
            if(!n && dock_had_live_content){
                view.queue_open=false;view.dock_details=false;
                view.dock_close_confirm=view.dock_stop_confirm=false;view.dock_link_focus=view.dock_transfer_focus=-1;
                dock_had_live_content=false;hit=UI_NONE;buttons=0;dirty=true;
            }
            if(n)dock_had_live_content=true;
            if(n && !view.dock_close_confirm && !view.queue_detail && ui_dock_allows_expansion() && (hit==UI_DOCK_DETAILS || (buttons&VPAD_BUTTON_ZR))) {
                view.dock_details=!view.dock_details;view.dock_transfer_focus=-1;view.queue_detail=false;view.dock_show_ip=false;view.dock_focus=view.dock_link_focus=-1;
                hit=UI_NONE;buttons=0;dirty=true;
            } else if(view.dock_details && !view.queue_detail && (hit==UI_BACK || (buttons&VPAD_BUTTON_B))) {
                view.dock_details=false;view.dock_show_ip=false;view.dock_link_focus=-1;hit=UI_NONE;buttons=0;dirty=true;
            }
            if(!view.dock_details && view.dock_tab!=DOCK_LINKS) {
                if(hit==UI_BACK || (buttons&VPAD_BUTTON_B)){view.queue_open=false;dirty=true;}
                hit=UI_NONE;buttons=0;
            }
        }
        if (view.queue_open && view.dock_tab != DOCK_TRANSFERS) {
            if (view.dock_tab == DOCK_ALERTS) {
                if (hit >= 0 && (unsigned)hit < view.issue_count) view.alert_selected = (unsigned)hit;
                if ((buttons & VPAD_BUTTON_UP) && view.alert_selected) --view.alert_selected;
                if ((buttons & VPAD_BUTTON_DOWN) && view.alert_selected + 1 < view.issue_count) ++view.alert_selected;
                if(view.issue_count && (hit==UI_ISSUE_ACTIONS || (buttons&VPAD_BUTTON_A))) {
                    if(issue_open_actions(view.alert_selected,0))dirty=true;
                }
                if (hit == UI_DOCK_DISMISS || (buttons & VPAD_BUTTON_X)) remove_transfer_issue(view.alert_selected);
                if (hit != UI_NONE || buttons) dirty = true;
            }
            if (view.dock_tab == DOCK_LINKS) {
                if(view.connection_count && view.dock_peer>=view.connection_count){view.dock_peer=view.connection_count-1;dirty=true;}
                if(view.dock_details && (buttons&VPAD_BUTTON_STICK_R)){hit=UI_DOCK_PEER_IP;buttons&=~VPAD_BUTTON_STICK_R;}
                if(view.dock_details){
                    const int starts[]={UI_DOCK_PEER_IP_ROW0,UI_DOCK_CARD_TEST0,UI_DOCK_CARD_DROP0};
                    const int actions[]={UI_DOCK_PEER_IP,UI_TEST_LINK,UI_DROP_LINK};
                    for(unsigned i=0;i<3;++i)if(hit<=starts[i] && hit>starts[i]-2){
                        size_t first=ui_scroll_dock_base(view.dock_peer<2?0:view.dock_peer-1);
                        size_t target=first+(size_t)(starts[i]-hit);
                        hit=UI_NONE;
                        if(target<view.connection_count){view.dock_peer=target;hit=actions[i];}
                        break;
                    }
                }
                if(view.dock_details && hit==UI_DOCK_PEER_IP && view.dock_peer<view.connection_count){
                    ui_dock_peer_ip(&view,view.dock_peer,true);dirty=true;
                }
                if (hit>=0 && (size_t)hit<view.connection_count) { view.dock_peer=(size_t)hit;view.dock_link_focus=-1;dirty=true; }
                if (view.dock_details && (hit==UI_TEST_LINK || (buttons & VPAD_BUTTON_A)) && view.dock_peer<view.connection_count) {
                    if(connection_queue_probe(outbound,&view.connections[view.dock_peer].device,true))audio_play(SOUND_SEARCH);
                    dirty=true;
                }
                if (view.dock_details && (hit==UI_DROP_LINK || (buttons & VPAD_BUTTON_X)) && view.dock_peer<view.connection_count) {
                    LanServer device=view.connections[view.dock_peer].device;
                    connection_request_drop(outbound,&device,closing,&closing_count);dirty=true;
                }
                if (view.dock_details && view.connection_count && (hit==UI_ALL || (buttons & VPAD_BUTTON_Y))) {
                    LanServer peers_to_close[CONNECTION_LIMIT];
                    size_t n=view.connection_count<CONNECTION_LIMIT?view.connection_count:CONNECTION_LIMIT;
                    for(size_t i=0;i<n;++i)peers_to_close[i]=view.connections[i].device;
                    drop_open(peers_to_close,n,false,PREVIEW_PEER_LIMIT);
                    dirty=true;
                }
                if (view.dock_details && hit==UI_STOP && view.hosting) {
                    view.dock_close_confirm=view.dock_stop_confirm=true;
                    audio_play(SOUND_OPEN);dirty=true;
                }
                if ((buttons & VPAD_BUTTON_UP) && view.dock_peer) { --view.dock_peer; dirty = true; }
                if(buttons&VPAD_BUTTON_DOWN) {
                    if(view.dock_peer+1<view.connection_count)++view.dock_peer;
                    else if(view.dock_details && view.connection_count)view.dock_link_focus=ui_dock_link_move(&view,-1,0,0);
                    dirty=true;
                }
            }
            if (hit == UI_BACK || (buttons & VPAD_BUTTON_B)) { view.queue_open = false; dirty = true; }
            buttons = 0;
            hit = UI_NONE;
        }
        if (view.sent_open && !view.queue_open && !view.settings_open) {
            bool previous = (buttons & (VPAD_BUTTON_UP | VPAD_BUTTON_LEFT)) || hit == UI_PREVIOUS;
            bool next = (buttons & (VPAD_BUTTON_DOWN | VPAD_BUTTON_RIGHT)) || hit == UI_NEXT;
            bool sent = view.sent_open && !view.queue_open;
            size_t live = ui_queue_live_rows(&view);
            size_t count = live + queue_view.count;
            if (!view.queue_detail) {
                if (view.queue_cursor >= count) view.queue_cursor = count ? count - 1 : 0;
                if (hit >= 0 && (size_t)hit < count) view.queue_cursor = (size_t)hit;
                if (previous && view.queue_cursor) --view.queue_cursor;
                if (next && view.queue_cursor+1<count) ++view.queue_cursor;
                else if (next && count && !view.list_edge) { view.list_edge=OSGetSystemTime(); audio_play(SOUND_KEY); }
                if (view.queue_cursor >= live) view.queue_selected = view.queue_cursor - live;
            }
            if ((view.queue_detail || view.queue_cursor >= live) && view.queue_selected < queue_view.count) {
                const SendRow *row = &queue_view.rows[view.queue_selected];
                if (hit == UI_QUEUE_DETAIL || (buttons & VPAD_BUTTON_A)) {
                    view.queue_detail = true;
                    view.queue_notice[0] = 0;
                }
                if ((buttons & VPAD_BUTTON_X) || hit == UI_SEND) {
                    if (row->can_retry) {
                        bool ok = send_queue_retry_attempt(row->batch, row->target,row->attempts);
                        snprintf(view.queue_notice, sizeof(view.queue_notice), "%s",
                                 ok ? cc_text(CC_TX_RETRY_ADDED_TO_QUEUE_0873) : cc_text(CC_TX_TRANSFER_STATE_ALREADY_CHANGED_0390));
                    } else if(row->state==QUEUED||row->state==PACKING||row->state==UPLOADING||row->state==RECONNECTING)send_queue_cancel(row->batch,row->target);
                }
                if ((buttons & VPAD_BUTTON_PLUS) || hit == UI_QUEUE_LOG) {
                    bool ok = send_queue_save_log(sd ? WHBGetSdCardMountPath() : NULL, row);
                    snprintf(view.queue_notice, sizeof(view.queue_notice), "%s", ok ?
                             cc_text(CC_TX_SAVED_IN_CREAM_CLOUD_ENVIOS_LOG_0479) : cc_text(CC_TX_COULD_NOT_SAVE_LOG_TO_SD_0672));
                    audio_play(ok ? SOUND_SUCCESS : SOUND_ERROR);
                }
            }
            if (hit == UI_BACK || (buttons & VPAD_BUTTON_B)) {
                if(sent && view.activity_return)return_to_activity();
                else if (view.queue_detail) view.queue_detail = false;
                else if (sent) open_section(view.files_origin ? UI_FILES : UI_RECEIVED);
                else view.queue_open = false;
                view.queue_notice[0] = 0;
                audio_play(SOUND_BACK);
            } else if (previous || next || hit >= 0) audio_play(SOUND_MOVE);
            if (buttons || hit != UI_NONE) dirty = true;
            buttons = 0;
            hit = UI_NONE;
        }
        if(save_parent.kind==SAVE_PARENT_PENDING && view.saved){
            dirty|=save_parent_poll();
            /* Consume the input while restoring the original filter, but
               continue the same loop's background filter/profile workers. */
            buttons=0;hit=UI_NONE;
        }
        if (view.saved && view.account_panel && !view.queue_open && view.transfer.page == TRANSFER_NONE) {
            const int actions[] = {UI_ACCOUNT_GAMES, UI_ACCOUNT_MARKED, UI_ACCOUNT_COMPLETE, UI_ACCOUNT_ONLINE};
            uint32_t ids[12]; char names[12][64];
            size_t count = saves_accounts(ids,names);
            bool bulk=count&&view.account_selected>=count;
            if(bulk){
                if(view.save_panel_choice<2||view.save_panel_choice>3)view.save_panel_choice=2;
                if(buttons&(VPAD_BUTTON_UP|VPAD_BUTTON_DOWN))view.save_panel_choice=view.save_panel_choice==2?3:2;
            }else{
                if(view.save_panel_choice>3)view.save_panel_choice=0;
                if (buttons & VPAD_BUTTON_UP) view.save_panel_choice = (view.save_panel_choice + 3) % 4;
                if (buttons & VPAD_BUTTON_DOWN) view.save_panel_choice = (view.save_panel_choice + 1) % 4;
            }
            int selected = buttons & VPAD_BUTTON_A ? actions[view.save_panel_choice] : hit;
            if (hit == UI_BACK || (buttons & VPAD_BUTTON_B)) {
                view.account_panel = false;
            } else if (selected <= UI_ACCOUNT_GAMES && selected >= UI_ACCOUNT_ONLINE && count) {
                bool games = selected == UI_ACCOUNT_GAMES || (selected == UI_ACCOUNT_MARKED && !view.marked);
                if (games && view.account_selected < count) {
                    view.account_panel = false;
                    if (!view.account_games) {
                        view.account_games = true;
                        view.save_accounts = false;
                        view.game_selected = 0;
                        view.marked = 0;
                        view.query[0] = 0;
                        saves_filter_account(ids[view.account_selected], "");
                    }
                } else if (!games) {
                    view.account_panel = false;
                    view.transfer = (UiTransfer){.page = TRANSFER_ACTIONS, .account = true, .profile_backup = true,
                        .selection = selected == UI_ACCOUNT_MARKED, .all = selected != UI_ACCOUNT_ONLINE, .action = 2,
                        .account_scope_count=count,.account_scope_selection=view.account_selected};
                    memcpy(view.transfer.account_scope_ids,ids,count*sizeof(*ids));
                }
            }
            if (buttons || hit != UI_NONE) dirty = true;
            buttons = 0;
            hit = UI_NONE;
        }
        if (view.saved && view.save_panel && !view.queue_open && view.transfer.page == TRANSFER_NONE) {
            size_t games = saves_game_count();
            size_t next = view.game_selected;
            if (!games) view.save_panel = false;
            else if (next >= games) next = games - 1;
            if ((hit == UI_PREVIOUS || (buttons & VPAD_BUTTON_L)) && next) --next;
            if ((hit == UI_NEXT || (buttons & VPAD_BUTTON_R)) && next + 1 < games) ++next;
            if (next != view.game_selected) {
                view.game_selected = next;
                view.save_panel_start = OSGetSystemTime();
                audio_play(SOUND_MOVE);
            }
            if(hit==UI_SAVE_LAYER || hit==UI_SAVE_LAYER_PREVIOUS || (buttons&(VPAD_BUTTON_LEFT|VPAD_BUTTON_RIGHT))) {
                bool back=hit==UI_SAVE_LAYER_PREVIOUS || (buttons&VPAD_BUTTON_LEFT);
                view.save_panel_backward=back;
                view.save_panel_layer=(view.save_panel_layer+(back?SAVE_CONTEXT_LAYERS-1:1))%SAVE_CONTEXT_LAYERS;
                view.save_panel_choice=0;
                view.save_panel_start=OSGetSystemTime();
                audio_play(SOUND_MOVE);
            }
            const int *actions;
            unsigned choices=ui_save_actions(view.save_panel_layer,&actions);
            if(buttons&(VPAD_BUTTON_UP|VPAD_BUTTON_DOWN)){
                const unsigned step=(buttons&VPAD_BUTTON_UP)?choices-1:1;
                for(unsigned i=0;i<choices;++i){
                    view.save_panel_choice=(view.save_panel_choice+step)%choices;
                    if(ui_save_action(view.game_selected,actions[view.save_panel_choice],view.account_games).enabled)break;
                }
            }
            int action = buttons & VPAD_BUTTON_B ? UI_BACK :
                buttons & VPAD_BUTTON_A ? actions[view.save_panel_choice%choices] : hit;
            if (action == UI_BACK) {
                save_parent=(SaveParent){0};
                view.save_panel = false;
                view.game_selected = saves_refresh_view_order(view.game_selected);
            } else if (games && ui_save_action(view.game_selected,action,view.account_games).enabled) {
                if(action==UI_MARK){
                    save_parent=(SaveParent){0};view.save_panel=false;start_multi(view.game_selected);
                }else if (action == UI_SAVE_FAVORITE) {
                    bool favorite = toggle_saved_favorite();
                    if (favorite && saves_favorites_only()) {
                        view.game_selected = 0;
                        view.save_panel = false;
                    } else if (favorite) view.save_panel_start = OSGetSystemTime();
                }else if(action==UI_SAVE_COPY_ACCOUNT){
                    SaveParent origin;SaveExport game;
                    if(save_parent_capture(&origin,action,SAVE_PARENT_TRANSFER)&&saves_export_info(view.game_selected,&game)){
                        save_parent=origin;view.save_panel=false;
                        if(sd&&!send_queue_busy()&&!lan_transfer_active()&&!saves_background_busy()&&drive_local_copy_begin(&game)){
                            view.transfer=(UiTransfer){.page=TRANSFER_LOCAL_COPY};
                            audio_play(SOUND_OPEN);
                        }else{
                            drive_local_copy_unavailable(&game);
                            view.transfer=(UiTransfer){.page=TRANSFER_LOCAL_COPY};
                        }
                    }
                } else if(action==UI_COPY || action==UI_SEND_LAN || action==UI_DRIVE_UPLOAD) {
                    const unsigned destination=action==UI_SEND_LAN?1:action==UI_DRIVE_UPLOAD?2:0;
                    SaveParent origin;
                    if(save_parent_capture(&origin,action,SAVE_PARENT_TRANSFER)&&begin_save_scope(destination,true)){
                        save_parent=origin;view.save_panel=false;audio_play(SOUND_OPEN);
                    }else transfer_feedback(SOUND_ERROR);
                } else if(action==UI_SAVE_VERSION_HISTORY||action==UI_SAVE_REVIEW) {
                    SaveParent origin;SaveExport game;
                    if(!drive_view()->busy&&save_parent_capture(&origin,action,SAVE_PARENT_CLOUD)&&saves_export_info(view.game_selected,&game)){
                        save_parent=origin;save_parent_cloud_section(UI_SAVE_VERSION_HISTORY);
                        if(drive_history_game(origin.title,origin.usb,action==UI_SAVE_REVIEW,game.game)){
                            view.save_panel=false;view.received_picker=view.received_actions=false;audio_play(SOUND_OPEN);
                        }else{save_parent_return();audio_play(SOUND_ERROR);}
                    }
                }
            }
            if (buttons || hit != UI_NONE || !games) dirty = true;
            buttons = 0;
            hit = UI_NONE;
        }
        if (view.saved && !view.save_panel && !view.save_search && !view.queue_open &&
            !view.multi && view.transfer.page == TRANSFER_NONE) {
            if (!view.save_detail && !view.account_panel &&
                (hit == UI_SAVE_GAMES_TAB || hit == UI_SAVE_ACCOUNTS_TAB ||
                 (buttons & (VPAD_BUTTON_L | VPAD_BUTTON_R)))) {
                bool accounts = hit == UI_SAVE_ACCOUNTS_TAB || (buttons & VPAD_BUTTON_R);
                if (view.account_games) {
                    view.account_games = false;
                    saves_filter_account(0,view.query);
                }
                view.save_accounts = accounts;
                if (accounts) {view.account_selected=0;view.account_favorite_pending=true;saves_prefetch_accounts();}
                view.save_control = 0;
                audio_play(SOUND_OPEN);
                buttons = 0;
                hit = UI_NONE;
                dirty = true;
            } else if (view.save_accounts) {
                uint32_t ids[12];
                char names[12][64];
                size_t total = saves_accounts(ids, names);
                size_t count = total > 1 ? total + 1 : total;
                if(view.account_favorite_pending && !saves_loading()){
                    uint32_t favored=saves_favorite_account();
                    if(favored)for(size_t i=0;i<total;++i)if(ids[i]==favored){view.account_selected=i;break;}
                    view.account_favorite_pending=false;dirty=true;
                }
                if (view.account_selected >= count) view.account_selected = 0;
                if (hit == UI_BACK || (buttons & VPAD_BUTTON_B)) {
                    view.save_accounts = false;
                    audio_play(SOUND_BACK);
                    dirty = true;
                } else if (view.account_selected<total &&
                           (hit==UI_ACCOUNT_FAVORITE || (buttons&VPAD_BUTTON_X))) {
                    uint32_t id=ids[view.account_selected];
                    bool removing=saves_favorite_account()==id;
                    if(saves_toggle_favorite_account(id)){
                        audio_play(removing?SOUND_FAVORITE_REMOVE:SOUND_FAVORITE_ADD);
                    }else{
                        notify_dock(cc_source(CC_TX_COULD_NOT_SAVE_FAVORITE_ON_SD_0671));
                        audio_play(SOUND_ERROR);
                    }
                    dirty=true;
                } else if (hit == UI_ACCOUNT_NETWORK || (buttons & VPAD_BUTTON_Y)) {
                    view.account_network = (view.account_network + 1) % 3;
                    audio_play(SOUND_MOVE);
                    dirty = true;
                } else if (count && (hit == UI_PREVIOUS || (buttons & VPAD_BUTTON_LEFT))) {
                    if (view.account_selected > 0) {
                        --view.account_selected;
                        audio_play(SOUND_MOVE);
                        dirty = true;
                    }
                } else if (count && (hit == UI_NEXT || (buttons & VPAD_BUTTON_RIGHT))) {
                    if (view.account_selected + 1 < count) {
                        ++view.account_selected;
                        audio_play(SOUND_MOVE);
                        dirty = true;
                    }
                } else if (count && (hit >= 0 || hit == UI_TRANSFER || (buttons & (VPAD_BUTTON_A | VPAD_BUTTON_X)))) {
                    if (hit >= 0 && (size_t)hit < count) view.account_selected = (size_t)hit;
                    view.account_panel = true;
                    view.save_panel_start = OSGetSystemTime();
                    view.save_panel_choice = view.account_selected < total ? 0 : 2;
                    audio_play(SOUND_OPEN);
                    dirty = true;
                }
                buttons = 0;
                hit = UI_NONE;
            }
        }
        if (view.saved && view.account_games && !view.account_panel && !view.save_panel && !view.save_detail &&
            !view.queue_open && view.transfer.page == TRANSFER_NONE) {
            bool handled = true;
            if (hit == UI_BACK || (buttons & VPAD_BUTTON_B)) {
                view.account_games = view.multi = false;
                view.save_accounts = true;
                view.marked = 0;
                saves_filter_account(0,view.query);
            } else if (!saves_filter_busy() && (hit == UI_TRANSFER || hit == UI_COPY ||
                       (buttons & (VPAD_BUTTON_X | VPAD_BUTTON_PLUS)))) {
                view.account_panel = true;
                view.save_panel_choice = view.marked ? 1 : 2;
                view.save_panel_start = OSGetSystemTime();
            } else if (!view.multi && saves_game_count() &&
                       (hit == UI_MARK || hit >= 0 || (buttons & (VPAD_BUTTON_A | VPAD_BUTTON_ZL)))) {
                if (hit >= 0 && (size_t)hit < saves_game_count()) view.game_selected = (size_t)hit;
                start_multi(view.game_selected);
            } else handled = false;
            if (handled) {
                buttons = 0;
                hit = UI_NONE;
                dirty = true;
            }
        }
        if (view.saved && !view.account_games && !view.save_panel && !view.save_accounts && !view.save_search && !view.queue_open &&
            !view.multi && view.transfer.page == TRANSFER_NONE) {
            if(ui_saved_grid_active(&view)) {
                const size_t count=saves_game_count();
                if(count && view.game_selected>=count) { view.game_selected=count-1;dirty=true; }
                const uint32_t arrows=buttons&(VPAD_BUTTON_LEFT|VPAD_BUTTON_RIGHT|VPAD_BUTTON_UP|VPAD_BUTTON_DOWN);
                if(view.save_control) {
                    if(arrows&VPAD_BUTTON_DOWN){view.save_control=0;buttons &= ~arrows;dirty=true;}
                } else if(arrows) {
                    const int dx=(arrows&VPAD_BUTTON_LEFT)?-1:(arrows&VPAD_BUTTON_RIGHT)?1:0;
                    const int dy=(arrows&VPAD_BUTTON_UP)?-1:(arrows&VPAD_BUTTON_DOWN)?1:0;
                    const size_t previous=view.game_selected;
                    if(dy<0 && previous%SAVE_GRID_ROWS==0)view.save_control=1;
                    else view.game_selected=ui_save_grid_move(previous,count,dx,dy);
                    if(view.save_control || previous!=view.game_selected){audio_scroll_step(dx!=0,dx?dx:dy);dirty=true;}
                    buttons &= ~arrows;
                }
            } else {
                if (buttons & VPAD_BUTTON_DOWN) { view.save_control = 1; buttons = 0; dirty = true; }
                if (buttons & VPAD_BUTTON_UP) { view.save_control = 0; buttons = 0; dirty = true; }
            }
            if (view.save_control) {
                const unsigned last=view.save_detail?1:4;
                if(view.save_control>last)view.save_control=last;
                if(buttons&VPAD_BUTTON_LEFT){view.save_control=view.save_control>1?view.save_control-1:last;dirty=true;}
                if(buttons&VPAD_BUTTON_RIGHT){view.save_control=view.save_control<last?view.save_control+1:1;dirty=true;}
                if(buttons&VPAD_BUTTON_A) {
                    if(view.save_detail)hit=UI_PROFILE_BACKUP;
                    else if(view.save_control==1) {
                        open_saved_search();dirty=true;
                    } else if(view.save_control==2) {
                        switch_saved_favorites();dirty=true;
                    } else if(view.save_control==3) {
                        view.save_accounts=true;view.account_selected=0;view.save_control=0;view.account_favorite_pending=true;
                        saves_prefetch_accounts();audio_play(SOUND_TAB);dirty=true;
                    } else {hit=UI_SAVE_LOCATION_FILTER;}
                }
                buttons &= ~(VPAD_BUTTON_A | VPAD_BUTTON_LEFT | VPAD_BUTTON_RIGHT);
            }
        }
        if (view.saved && !view.save_panel && !view.save_accounts && !view.save_search && view.transfer.page == TRANSFER_NONE) {
            size_t index = view.save_detail ? view.profile_selected : view.game_selected;
            size_t count = view.save_detail ? saves_profile_count() : saves_game_count();
            uint32_t id = 0;
            const char *name = NULL;
            bool backup = view.save_detail && !view.multi &&
                hit == UI_PROFILE_BACKUP &&
                saves_export_profile(index, &id, &name) && id;
            if (!view.account_games && !view.multi && count && (hit == UI_MARK || (buttons & VPAD_BUTTON_ZL))) {
                start_multi(index);
                buttons = 0;
                hit = UI_NONE;
                dirty = true;
            }
            if (backup) {
                view.transfer = (UiTransfer){.page = TRANSFER_ACTIONS, .profile_backup = true};
                buttons = 0;
                hit = UI_NONE;
                dirty = true;
            } else if (!view.account_games && ((view.multi && view.marked) || (!view.multi && view.save_detail && count))) {
                if (hit == UI_TRANSFER || (buttons & VPAD_BUTTON_X) ||
                    (view.multi && (hit == UI_COPY || (buttons & VPAD_BUTTON_PLUS)))) {
                    view.transfer = (UiTransfer){.page = view.multi ? TRANSFER_ACTIONS : TRANSFER_SCOPE,
                        .selection = view.multi,.scope_favorite_pending=!view.multi};
                    buttons = 0;
                    hit = UI_NONE;
                    audio_play(SOUND_OPEN);
                    dirty = true;
                }
            }
        }
        if (view.transfer.page != TRANSFER_NONE) {
            UiTransfer *t = &view.transfer;
            const bool back = hit == UI_BACK || (buttons & VPAD_BUTTON_B);
            const bool accept = (buttons & VPAD_BUTTON_A) != 0;
            const bool previous = (buttons & (VPAD_BUTTON_LEFT | VPAD_BUTTON_UP)) != 0;
            const bool next = (buttons & (VPAD_BUTTON_RIGHT | VPAD_BUTTON_DOWN)) != 0;
            if (t->page == TRANSFER_SCOPE) {
                if (back) {
                    save_parent_finish_transfer();
                    audio_play(SOUND_BACK);
                } else if(!saves_loading() && saves_profile_count()) {
                    size_t n=saves_profile_count();
                    if(t->scope_favorite_pending){
                        size_t preferred;
                        if(saves_favorite_profile(&preferred)){
                            view.profile_selected=preferred;
                            t->scope_choice=1; /* Highlight, still require explicit accept and confirmation. */
                        }else if(view.profile_selected>=n)view.profile_selected=0;
                        t->scope_favorite_pending=false;dirty=true;
                    }
                    bool step_prev=hit==UI_SCOPE_PREV || (buttons&VPAD_BUTTON_UP);
                    bool step_next=hit==UI_SCOPE_NEXT || (buttons&VPAD_BUTTON_DOWN);
                    if(step_prev||step_next){
                        view.profile_selected=(view.profile_selected+n+(step_prev?n-1:1))%n;
                        t->scope_choice=1;dirty=true;audio_play(SOUND_MOVE);
                    }
                    if(buttons&VPAD_BUTTON_LEFT)t->scope_choice=1;
                    if(buttons&VPAD_BUTTON_RIGHT)t->scope_choice=2;
                    if(hit==UI_ONE||hit==UI_ALL)t->scope_choice=hit==UI_ALL?2:1;
                    if((accept||hit==UI_ONE||hit==UI_ALL) && choose_save_scope(t)){
                        t->scope_confirmed=false;
                        if(t->fixed_action){
                            t->page=t->action==1?TRANSFER_TARGETS:TRANSFER_CONFIRM;
                            if(t->action==1)collect_receivers(nearby,nearby_count);
                        }else t->page=TRANSFER_ACTIONS;
                        audio_play(SOUND_OPEN);
                    }
                }
                if (back || accept || hit != UI_NONE || previous || next) dirty = true;
            } else if(t->page==TRANSFER_LAN_REVIEW){
                dirty|=slot_review_poll(t);
                unsigned total=0;for(size_t i=0;i<t->count;i++)total+=!!(t->checked&(1u<<i));
                if((previous||hit==UI_PREVIOUS) && t->lan_slot_first)t->lan_slot_first--,dirty=true;
                if((next||hit==UI_NEXT) && t->lan_slot_first+4<total)t->lan_slot_first++,dirty=true;
                if(back){
                    atomic_store(&slot_review.stop,true);
                    t->lan_slot_approved=t->lan_slot_ready=t->lan_slot_painted=false;
                    t->page=t->account?TRANSFER_ACCOUNT_ONLINE:t->received?TRANSFER_TARGETS:TRANSFER_CONFIRM;
                    audio_play(SOUND_BACK);dirty=true;
                }else if(t->lan_slot_ready&&t->lan_slot_painted&&(accept||hit==UI_SCOPE_CONFIRM)){
                    if(!slot_review_unchanged(t)){
                        t->lan_slot_approved=false;t->page=TRANSFER_TARGETS;collect_receivers(nearby,nearby_count);
                        audio_play(SOUND_ERROR);
                    }else{
                        t->lan_slot_approved=true;enqueue_save(sd,false);
                    }
                    dirty=true;
                }
            } else if(t->page==TRANSFER_CONFIRM) {
                if(back){
                    t->page=t->action==1?TRANSFER_TARGETS:t->fixed_action?TRANSFER_SCOPE:TRANSFER_ACTIONS;
                    audio_play(SOUND_BACK);dirty=true;
                }else if(accept||hit==UI_SCOPE_CONFIRM){
                    if(!save_scope_valid(t)){
                        snprintf(t->message,sizeof(t->message),"%s",cc_text(CC_TX_SCOPE_REQUIRED));
                        t->page=TRANSFER_RESULT;audio_play(SOUND_ERROR);
                    }else{
                        bool targets_ok=true;
                        if(t->action==1){
                            targets_ok=t->checked!=0;
                            for(size_t i=0;i<t->count;++i)if((t->checked&(1u<<i)) &&
                              !includes_device(view.links,view.link_count,&t->devices[i]))targets_ok=false;
                        }
                        if(!targets_ok){
                            collect_receivers(nearby,nearby_count);
                            t->page=TRANSFER_TARGETS;
                            audio_play(SOUND_ERROR);
                        }else{
                            t->scope_confirmed=true;
                            if(t->action==2)start_scoped_cloud_upload(t);else enqueue_save(sd,t->action==0);
                        }
                    }
                    dirty=true;
                }
            } else if (t->page == TRANSFER_ACTIONS) {
                if (t->account && t->action==2 && (buttons & VPAD_BUTTON_X)) { t->all = !t->all; dirty = true; }
                if (previous || next) {
                    t->action = (t->action + (previous ? 2 : 1)) % 3;
                    audio_play(SOUND_MOVE);
                }
                bool choose = accept || hit == UI_COPY || hit == UI_SEND_LAN || hit == UI_DRIVE_UPLOAD;
                if (hit == UI_COPY) t->action = 0;
                if (hit == UI_SEND_LAN) t->action = 1;
                if (hit == UI_DRIVE_UPLOAD) t->action = 2;
                if (back) {
                    if(t->selection||t->profile_backup)save_parent_finish_transfer();
                    else t->page=TRANSFER_SCOPE;
                    audio_play(SOUND_BACK);
                } else if (choose) {
                    t->account_online=ACCOUNT_ONLINE_UNDECIDED;
                    if (t->action == 1) {
                        t->page = TRANSFER_TARGETS;
                        collect_receivers(nearby, nearby_count);
                        audio_play(SOUND_OPEN);
                    } else if(t->account){
                        t->page=TRANSFER_ACCOUNT_ONLINE;
                        audio_play(SOUND_OPEN);
                    } else t->page=TRANSFER_CONFIRM;
                }
                if (back || choose || previous || next) dirty = true;
            } else if(t->page==TRANSFER_ACCOUNT_ONLINE){
                if(back){
                    t->account_online=ACCOUNT_ONLINE_UNDECIDED;
                    t->page=t->action==1?TRANSFER_TARGETS:TRANSFER_ACTIONS;
                    audio_play(SOUND_BACK);dirty=true;
                }else{
                    if(previous)t->account_online=ACCOUNT_ONLINE_EXCLUDE;
                    if(next)t->account_online=ACCOUNT_ONLINE_INCLUDE;
                    if(hit==UI_ACCOUNT_WITHOUT_ONLINE)t->account_online=ACCOUNT_ONLINE_EXCLUDE;
                    if(hit==UI_ACCOUNT_WITH_ONLINE)t->account_online=ACCOUNT_ONLINE_INCLUDE;
                    bool choose=accept||hit==UI_ACCOUNT_WITHOUT_ONLINE||hit==UI_ACCOUNT_WITH_ONLINE;
                    if(choose&&t->account&&account_online_valid(t->account_online)){
                        if(!account_scope_valid(t)){
                            snprintf(t->message,sizeof(t->message),"%s",cc_text(CC_TX_SCOPE_REQUIRED));
                            t->account_online=ACCOUNT_ONLINE_UNDECIDED;t->page=TRANSFER_RESULT;
                            audio_play(SOUND_ERROR);
                        }else if(t->action==0)enqueue_save(sd,true);
                        else if(t->action==1){
                            bool targets_ok=t->checked!=0;
                            for(size_t i=0;i<t->count;++i)if((t->checked&(1u<<i))&&
                               !includes_device(view.links,view.link_count,&t->devices[i]))targets_ok=false;
                            if(targets_ok)enqueue_save(sd,false);
                            else{
                                collect_receivers(nearby,nearby_count);
                                t->account_online=ACCOUNT_ONLINE_UNDECIDED;
                                t->page=TRANSFER_TARGETS;audio_play(SOUND_ERROR);
                            }
                        }else{
                            static const char *const networks[]={"pretendo","protarium","both"};
                            if(!drive_view()->linked){
                                open_section(UI_CLOUD);
                                t->page=TRANSFER_NONE;
                                drive_link_for_upload();
                            }else if(drive_upload_accounts(view.account_selected,t->all,
                                    networks[view.account_network%3],
                                    t->selection?view.marked_games:NULL,t->account_online)){
                                save_parent_cloud_section(UI_CLOUD);t->page=TRANSFER_NONE;audio_play(SOUND_OPEN);
                            }else{
                                snprintf(t->message,sizeof(t->message),"%s",cc_text(CC_TX_COULD_NOT_PREPARE_ACCOUNT_CHECK_SD_AND_0694));
                                t->page=TRANSFER_RESULT;audio_play(SOUND_ERROR);
                            }
                        }
                    }
                    if(choose||previous||next||hit!=UI_NONE)dirty=true;
                }
            } else if (t->page == TRANSFER_TARGETS) {
                if (t->count && (previous || next)) {
                    t->selected = previous ? (t->selected + t->count - 1) % t->count :
                                  (t->selected + 1) % t->count;
                    audio_play(SOUND_MOVE);
                    dirty = true;
                }
                if (back) {
                    if(t->received||t->multimedia)save_parent_finish_transfer();
                    else t->page=t->fixed_action?TRANSFER_SCOPE:TRANSFER_ACTIONS;
                    audio_play(SOUND_BACK);
                    dirty = true;
                } else if (t->checked && (hit == UI_SEND || (buttons & VPAD_BUTTON_R))) {
                    if(t->account){
                        t->action=1;t->account_online=ACCOUNT_ONLINE_UNDECIDED;t->page=TRANSFER_ACCOUNT_ONLINE;
                        audio_play(SOUND_OPEN);
                    }else if(!t->received && !t->multimedia){
                        t->action=1;t->page=TRANSFER_CONFIRM;
                    }else enqueue_save(sd,false);
                    dirty = true;
                } else if (t->count && (accept || (hit >= 0 && (size_t)hit < t->count))) {
                    if (hit >= 0) t->selected = (size_t)hit;
                    const LanServer *device = &t->devices[t->selected];
                    if (includes_device(view.links, view.link_count, device)) {
                        t->checked ^= 1u << t->selected;
                        t->message[0] = 0;
                        audio_play(SOUND_ACCEPT);
                    } else {
                        if (connection_request_link(outbound,device,false)) {
                            snprintf(t->message,sizeof(t->message),cc_text(CC_TX_VERIFYING_70S_1058),device->name);
                        } else snprintf(t->message,sizeof(t->message),"%s",link_job.active ?
                            cc_text(CC_TX_ANOTHER_VERIFICATION_IS_IN_PROGRESS_0492) : cc_text(CC_TX_COULD_NOT_START_VERIFICATION_0686));
                    }
                    dirty = true;
                } else if (hit == UI_SEARCH || (buttons & (remote_current?VPAD_BUTTON_Y:VPAD_BUTTON_X))) {
                    if (discovery.started) {
                        atomic_store(&discovery.cancel,true);
                        view.activity=UI_IDLE;
                        snprintf(t->message,sizeof(t->message),"%s",cc_text(CC_TX_SEARCH_CANCELED_0234));
                        audio_play(SOUND_BACK);dirty=true;
                    } else {
                        if (!network) network = start_network(&ac);
                        if (network && start_scan(has_manual ? &manual : NULL)) {
                            view.activity = UI_SCANNING;
                            t->message[0]=0;
                            audio_play(SOUND_START);dirty = true;
                        }
                    }
                }
            } else if (t->page == TRANSFER_RESULT && (back || accept)) {
                if(back&&save_parent.kind==SAVE_PARENT_TRANSFER)save_parent_finish_transfer();
                else t->page = t->received || t->multimedia ? TRANSFER_TARGETS :
                   t->fixed_action?TRANSFER_SCOPE:TRANSFER_ACTIONS;
                audio_play(SOUND_BACK);
                dirty = true;
            }
            buttons = 0;
            hit = UI_NONE;
        }
        if (!view.saved) saved_search_feedback_after=0;
        if (view.saved && !view.save_detail) {
            /* Finish the real metadata catalogue even while its search
             * keyboard is open; this still uses only the committed filter. */
            if (saves_filter_step()&&!view.save_search) dirty=true;
            if (!view.save_search&&saved_search_feedback_after && OSGetSystemTime()>=saved_search_feedback_after &&
                !saves_loading() && !saves_filter_busy()) {
                saved_search_feedback_after=0;
                audio_play(saves_game_count()?SOUND_RESULTS:SOUND_NO_RESULTS);
            }
        }
        if (view.saved && !view.account_games && !view.multi && !view.save_detail && !view.save_search &&
            (hit == UI_FIND_GAME || (buttons & VPAD_BUTTON_X))) {
            open_saved_search();
            buttons = 0;
            hit = UI_NONE;
            dirty = true;
        }
        if (view.saved && !view.account_games && !view.save_search && !view.save_detail && !view.multi &&
            !view.queue_open && view.transfer.page == TRANSFER_NONE) {
            if(hit==UI_SAVE_LOCATION_FILTER){
                saves_cycle_location(view.query);
                view.game_selected=0;view.marked=0;audio_play(SOUND_TAB);dirty=true;hit=UI_NONE;
            } else if (hit == UI_SAVE_ORDER) {
                saves_cycle_order(view.query);
                view.game_selected = 0;
                dirty = true;
            } else if (hit == UI_SAVE_FAVORITES || (buttons & VPAD_BUTTON_Y)) {
                switch_saved_favorites();
                dirty = true;
            } else if (hit == UI_SAVE_FAVORITE && saves_game_count()) {
                if (!toggle_saved_favorite()) notify_dock(cc_source(CC_TX_COULD_NOT_SAVE_FAVORITE_ON_SD_0671));
                if (saves_favorites_only()) view.game_selected = 0;
                dirty = true;
            }
        }
        if ((view.saved && view.save_search) || (view.cloud && view.drive_rename_open)) {
            const bool rename_slot = view.drive_rename_open;
            int dx = !!(buttons & VPAD_BUTTON_RIGHT) - !!(buttons & VPAD_BUTTON_LEFT);
            int dy = !!(buttons & VPAD_BUTTON_DOWN) - !!(buttons & VPAD_BUTTON_UP);
            size_t focus = ui_move_key(&view,dx,dy);
            if (hit >= 0 && hit < UI_KEY_COUNT) focus = (size_t)hit;
            if (focus != view.key_selected) {
                view.key_selected = focus;
                dirty = true;
            }
            const bool action=(hit>=0 && hit<UI_KEY_COUNT)||(buttons&VPAD_BUTTON_A);
            if(!rename_slot){
                if(hit==UI_BACK || (action&&view.key_selected==UI_KEY_CLOSE))
                    finish_saved_search(false);
                else if((buttons&VPAD_BUTTON_PLUS)||(action&&(view.key_selected==UI_KEY_SUBMIT||
                        ui_search_pick(&view,view.key_selected))))
                    finish_saved_search(true);
                else{
                    if(action&&keyboard_edit(&view,view.key_selected))audio_play(keyboard_cue(view.key_selected));
                    if((buttons&VPAD_BUTTON_STICK_R)&&keyboard_edit(&view,UI_KEY_LAYER))audio_play(keyboard_cue(UI_KEY_LAYER));
                    if((buttons&VPAD_BUTTON_X)&&keyboard_edit(&view,UI_KEY_SPACE))audio_play(keyboard_cue(UI_KEY_SPACE));
                    if((buttons&VPAD_BUTTON_Y)&&keyboard_edit(&view,UI_KEY_SHIFT))audio_play(keyboard_cue(UI_KEY_SHIFT));
                    if((buttons&VPAD_BUTTON_B)&&keyboard_edit(&view,UI_KEY_ERASE))audio_play(keyboard_cue(UI_KEY_ERASE));
                }
                if(buttons||hit!=UI_NONE)dirty=true;
                buttons=0;hit=UI_NONE;
            }else{
                if ((hit >= 0 || (buttons & VPAD_BUTTON_A)) && view.key_selected == UI_KEY_CLOSE) {
                    hit = UI_BACK;
                    buttons &= ~VPAD_BUTTON_A;
                }
                if (hit >= 0 || (buttons & VPAD_BUTTON_A)) {
                    bool submit = view.key_selected == UI_KEY_SUBMIT;
                    if (rename_slot && submit) {
                        submit_drive_keyboard();
                    } else if (keyboard_edit(&view,view.key_selected) && !submit)
                        audio_play(keyboard_cue(view.key_selected));
                    if (submit) audio_play(rename_slot?SOUND_ACCEPT:SOUND_SEARCH);
                    dirty = true;
                }
                if (buttons & VPAD_BUTTON_STICK_R) {
                    keyboard_edit(&view, UI_KEY_LAYER);
                    dirty = true;
                }
                if (buttons & VPAD_BUTTON_X) {
                    if (keyboard_edit(&view, UI_KEY_SPACE)) audio_play(keyboard_cue(UI_KEY_SPACE));
                    dirty = true;
                }
                if (buttons & VPAD_BUTTON_Y) {
                    if (keyboard_edit(&view, UI_KEY_SHIFT)) audio_play(keyboard_cue(UI_KEY_SHIFT));
                    dirty = true;
                }
                if (buttons & VPAD_BUTTON_B) {
                    if (keyboard_edit(&view, UI_KEY_ERASE)) audio_play(keyboard_cue(UI_KEY_ERASE));
                    dirty = true;
                }
                if (hit == UI_BACK || (buttons & VPAD_BUTTON_PLUS)) {
                    if (rename_slot && (buttons & VPAD_BUTTON_PLUS)) submit_drive_keyboard();
                    else {
                        if (view.upload_prompt_step) drive_cancel_upload_prompt();
                        view.upload_prompt_step = 0;
                        view.save_search = view.drive_rename_open = false;
                    }
                    audio_play(rename_slot ? SOUND_BACK : SOUND_SEARCH);
                    dirty = true;
                }
                buttons = 0;
                hit = UI_NONE;
            }
        }
        if (view.saved && !view.save_search && !view.save_panel && !view.save_detail &&
            !view.save_accounts && !view.account_games && !view.account_panel && !view.multi &&
            !view.queue_open && view.transfer.page==TRANSFER_NONE && !cc_search_blank(view.query) &&
            (hit==UI_BACK||(buttons&VPAD_BUTTON_B))){
            clear_saved_search();audio_play(SOUND_BACK);dirty=true;buttons=0;hit=UI_NONE;
        }
        if (view.saved && !view.save_search && !view.save_panel) {
            const size_t entries = view.save_detail ? saves_profile_count() : saves_game_count();
            size_t *cursor = view.save_detail ? &view.profile_selected : &view.game_selected;
            if(ui_saved_grid_active(&view) && (hit==UI_PREVIOUS || hit==UI_NEXT)) {
                const size_t next=ui_save_grid_page(*cursor,entries,hit==UI_PREVIOUS?-1:1);
                if(ui_scroll_saved_page(cursor,entries,hit==UI_PREVIOUS?-1:1)){audio_play(SOUND_MOVE);dirty=true;}
                else if(next!=*cursor) { *cursor=next;audio_play(SOUND_MOVE);dirty=true; }
                view.save_control=0;hit=UI_NONE;
            }
            bool previous = hit == UI_PREVIOUS || (buttons & (VPAD_BUTTON_LEFT | VPAD_BUTTON_UP));
            bool next = hit == UI_NEXT || (buttons & (VPAD_BUTTON_RIGHT | VPAD_BUTTON_DOWN));
            if (entries && previous && *cursor > 0) {
                --*cursor;
                audio_play(SOUND_MOVE);
                dirty = true;
            } else if (entries && next && *cursor + 1 < entries) {
                ++*cursor;
                audio_play(SOUND_MOVE);
                dirty = true;
            }
            if (entries && hit >= 0 && (size_t)hit < entries) {
                *cursor = (size_t)hit;
                dirty = true;
            }
            if (view.multi && entries && (hit >= 0 || (buttons & VPAD_BUTTON_A))) {
                toggle_mark(*cursor);
                bool marked = view.save_detail ? view.marked_profiles[*cursor] : view.marked_games[*cursor];
                audio_play(marked ? SOUND_MARK : SOUND_UNMARK);
                dirty = true;
            } else if (view.multi && (hit == UI_BACK || (buttons & VPAD_BUTTON_B))) {
                view.multi = false;
                view.marked = 0;
                dirty = true;
            } else if (!view.save_detail && entries && (hit >= 0 || (buttons & VPAD_BUTTON_A))) {
                if (!saves_loading() && view.game_selected < saves_game_count()) {
                    audio_play(SOUND_PROFILE);
                    view.save_panel = true;
                    view.save_panel_layer = 0;
                    view.save_panel_choice = 0;
                    view.save_panel_start = OSGetSystemTime();
                    view.save_control = 0;
                    dirty = true;
                }
            } else if (view.save_detail && (hit == UI_BACK || (buttons & VPAD_BUTTON_B))) {
                if(save_parent.kind==SAVE_PARENT_PROFILES)save_parent_return();
                else{
                    view.save_detail = false;
                    view.save_control = 0;
                    view.game_selected = saves_refresh_view_order(view.game_selected);
                }
                audio_play(SOUND_BACK);
                dirty = true;
            } else if (buttons & VPAD_BUTTON_B) {
                return_to_service();
                dirty = true;
            }
        }
        if (view.saved) {
            buttons = 0;
            hit = UI_NONE;
        }
        if (!view.cloud && view.count &&
            (buttons & (VPAD_BUTTON_UP | VPAD_BUTTON_DOWN | VPAD_BUTTON_LEFT | VPAD_BUTTON_RIGHT))) {
            bool previous = (buttons & (VPAD_BUTTON_UP | VPAD_BUTTON_LEFT)) != 0;
            view.selected = previous ? (view.selected + view.count - 1) % view.count
                                     : (view.selected + 1) % view.count;
            show_selected(view.devices, view.count, view.selected);
            audio_play(SOUND_MOVE);
            dirty = true;
        }
        if (!view.settings_open && !view.saved && !view.cloud && active && (hit == UI_STOP || (!external_nunchuk_notch&&!view.nunchuk_control&&(buttons & VPAD_BUTTON_MINUS)))) {
            if(view.connection_count){
                LanServer selected[CONNECTION_LIMIT];size_t n=0;
                for(size_t i=0;i<view.connection_count&&n<CONNECTION_LIMIT;++i)selected[n++]=view.connections[i].device;
                drop_open(selected,n,true,PREVIEW_PEER_LIMIT);
            }else{
            cancel_link();
            view.target = NULL;
            for (size_t i = 0; i < LAN_MAX_SERVERS && closing_count < LAN_MAX_SERVERS; ++i)
                if (outbound[i].device.port && !outbound[i].disconnected) closing[closing_count++] = outbound[i].device;
            memset(outbound, 0, sizeof(outbound));
            lan_host_stop();
            test_batch = false;
            listener_ready = false;
            lan_enabled = false;
            search = false;
            atomic_store(&discovery.cancel, true);
            view.hosting = false;
            view.link_count = 0;
            view.peer = NULL;
            reconnecting = active = false;
            view.activity = UI_IDLE;
            own_ip[0] = 0;
            snprintf(notice, sizeof(notice), cc_text(CC_TX_CONNECTION_STOPPED_0300));
            audio_connection_notice(false);
            }
            dirty = true;
        } else if (!view.settings_open && !view.saved && !view.cloud && !active && (hit == UI_HOST || (buttons & VPAD_BUTTON_PLUS))) {
            if (!network) network = start_network(&ac);
            lan_enabled = true;
            if (network) listener_ready = start_host(own_ip);
            view.hosting = listener_ready;
            audio_play(listener_ready ? SOUND_START : SOUND_ERROR);
            snprintf(notice, sizeof(notice), "%s", view.hosting ? cc_text(CC_TX_SERVER_READY_FOR_INCOMING_CONNECTION_0928)
                                                               : cc_text(CC_TX_COULD_NOT_START_SERVER_0682));
            dirty = true;
        } else if (!view.queue_open && !view.settings_open && !view.saved && !view.cloud &&
                   (search || hit == UI_SEARCH || ((buttons & VPAD_BUTTON_X) && !(buttons & VPAD_BUTTON_B)))) {
            search = false;
            if (discovery.started) {
                atomic_store(&discovery.cancel, true);
                view.activity = UI_IDLE;
                snprintf(notice, sizeof(notice), cc_text(CC_TX_SEARCH_CANCELED_0234));
                audio_play(SOUND_BACK);
            } else {
                lan_enabled = true;
                if (!network) network = start_network(&ac);
                if (network) {
                    listener_ready = start_host(own_ip);
                    if (start_scan(has_manual ? &manual : NULL)) {
                        view.activity = UI_SCANNING;
                        snprintf(notice, sizeof(notice), cc_text(CC_TX_SEARCHING_FOR_DEVICES_0226));
                        audio_play(SOUND_START);
                    } else {
                        snprintf(notice, sizeof(notice), cc_text(CC_TX_COULD_NOT_START_SEARCH_0683));
                    }
                } else {
                    snprintf(notice, sizeof(notice), cc_text(CC_TX_OFFLINE_PRESS_X_TO_RETRY_0963));
                }
            }
            dirty = true;
        } else if (!view.queue_open && !view.settings_open && !view.saved && !view.cloud && network && view.count &&
                   (hit >= 0 || ((buttons & VPAD_BUTTON_A) && !(buttons & VPAD_BUTTON_B)))) {
            if (hit >= 0) view.selected = (size_t)hit;
            LanServer target = view.devices[view.selected];
            size_t slot = slot_for(outbound, &target);
            if (includes_device(links, view.link_count, &target)) {
                snprintf(notice, sizeof(notice), cc_text(CC_TX_80S_ALREADY_CONNECTED_0008), target.name);
            } else if (slot == CONNECTION_LIMIT) {
                snprintf(notice, sizeof(notice), cc_text(CC_TX_OUTGOING_CONNECTION_LIMIT_REACHED_0915));
            } else if (!view.target) {
                if (connection_request_link(outbound,&target,true)) {
                    visible_target = target;
                    view.target = &visible_target;
                    view.verification = 0;
                    view.verification_message[0] = 0;
                    view.activity = UI_VERIFYING;
                    animation_start = OSGetSystemTime();
                } else {
                    snprintf(notice, sizeof(notice), link_job.active ? cc_text(CC_TX_ANOTHER_VERIFICATION_IS_IN_PROGRESS_0492) : cc_text(CC_TX_COULD_NOT_START_CONNECTION_0684));
                }
            }
            dirty = true;
        }
        if (graphics && (buttons & VPAD_BUTTON_B) && (buttons & VPAD_BUTTON_PLUS) && view.cloud && sd) {
            char path[256];
            snprintf(path, sizeof(path), "%s/cream-cloud-captura.bmp", WHBGetSdCardMountPath());
            WHBLogPrint(ui_save_capture(path, &view) ? cc_text(CC_TX_SCREENSHOT_SAVED_0259) : cc_text(CC_TX_COULD_NOT_SAVE_SCREENSHOT_0674));
        }
        if (!view.cloud && (buttons & VPAD_BUTTON_B) && (buttons & VPAD_BUTTON_A) && view.peer && sd) {
            snprintf(notice, sizeof(notice), "%s",
                     send_file(view.peer, test_path) ? cc_text(CC_TX_PRUEBA_TXT_SENT_1182) : cc_text(CC_TX_COULD_NOT_SEND_PRUEBA_TXT_0669));
            dirty = true;
        }
        if ((buttons & VPAD_BUTTON_B) && (buttons & VPAD_BUTTON_X)) {
            if (diagnostic) stop_diagnostic();
            else if (sd) start_diagnostic();
        }

        if (!view.target && view.activity != UI_SCANNING) {
            bool recovering = false;
            for (size_t i = 0; i < LAN_MAX_SERVERS; ++i) recovering |= outbound[i].retries && outbound[i].retries <= 3;
            UiActivity state = recovering && !view.link_count ? UI_RECONNECTING : UI_IDLE;
            if (view.activity != state) dirty = true;
            view.activity = state;
        }
        if(!view.queue_open && !view.settings_open && view.cloud && view.cloud_progress && !view.alerts_modal && !view.workspace_nav){
            const DriveView *drive=drive_view();
            if(view.cloud_progress==1 && drive->transfer && !drive->transfer_cancelling &&
               (hit==UI_CLOUD_CANCEL_PROGRESS || (buttons&VPAD_BUTTON_X))){
                if(drive_transfer_control(TRANSFER_CANCEL))audio_play(SOUND_BACK);
            }else if(view.cloud_progress==2 &&
                      cloud_trash_dismiss(drive->trash_state,hit==UI_BACK||(buttons&VPAD_BUTTON_B),
                                         (buttons&VPAD_BUTTON_A)!=0)){
                view.cloud_progress=0;audio_play(SOUND_BACK);
            }else if(view.cloud_progress==1 && (hit==UI_BACK || (buttons&VPAD_BUTTON_B))){
                if(save_parent.kind==SAVE_PARENT_CLOUD)save_parent_return();
                else open_section(UI_SAVED);
                audio_play(SOUND_BACK);
            }
            if(buttons||hit!=UI_NONE)dirty=true;
            buttons=0;hit=UI_NONE;
        }
        if (!view.queue_open && !view.settings_open && view.cloud && !view.cloud_progress && view.transfer.page == TRANSFER_NONE) {
            const DriveView *drive = drive_view();
            const bool detail = drive->detail;
            const bool incidents = drive->page == DRIVE_INCIDENTS;
            if ((hit == UI_BACK || (buttons & VPAD_BUTTON_B)) && !detail && !drive->slot_source &&
                (drive->transfer || (!drive->busy && (drive->page != DRIVE_CLOUD || !drive->folder[0]))) &&
                !drive->pending) {
                if(save_parent.kind==SAVE_PARENT_CLOUD)save_parent_return();
                else if(drive->page==DRIVE_HISTORY)open_section(UI_SAVED);
                else if(view.activity_return)return_to_activity();
                else open_section(view.files_origin ? UI_FILES : UI_HOME);
                audio_play(SOUND_BACK);
                buttons = 0;
                hit = UI_NONE;
                dirty = true;
            }
            if (!detail || drive->review) view.received_actions = view.received_picker = false;
            if (detail && drive->backup.count && !drive->review && !drive->busy && (view.received_actions || view.received_picker ||
                hit == UI_RECEIVED_ACTIONS || (buttons & VPAD_BUTTON_A))) {
                uint32_t ids[12];
                char names[12][64];
                size_t accounts = saves_accounts(ids,names);
                if (view.received_picker) {
                    if (accounts && (hit == UI_NEXT || (buttons & VPAD_BUTTON_RIGHT))) view.received_user = (view.received_user+1)%accounts;
                    if (accounts && (hit == UI_PREVIOUS || (buttons & VPAD_BUTTON_LEFT))) view.received_user = (view.received_user+accounts-1)%accounts;
                    if (hit == UI_DRIVE_BACK || (buttons & VPAD_BUTTON_B)) view.received_picker = false;
                    else if (accounts && (hit == UI_RECEIVED_APPLY || (buttons & VPAD_BUTTON_A)) &&
                             drive_set_target(ids[view.received_user],names[view.received_user])) {
                        drive_prepare_restore();
                        view.received_actions = view.received_picker = false;
                    }
                } else if (view.received_actions) {
                    if (hit == UI_RECEIVED_MORE || (buttons & (VPAD_BUTTON_LEFT|VPAD_BUTTON_RIGHT))) {
                        view.received_more = !view.received_more;
                        view.received_choice = 0;
                    }
                    if (buttons & VPAD_BUTTON_UP) view.received_choice = (view.received_choice+3)%4;
                    if (buttons & VPAD_BUTTON_DOWN) view.received_choice = (view.received_choice+1)%4;
                    if (hit == UI_DRIVE_BACK || (buttons & VPAD_BUTTON_B)) view.received_actions = false;
                    else if (view.received_more && ((buttons & VPAD_BUTTON_A) || hit == UI_DRIVE_SLOT ||
                             hit == UI_DRIVE_EXPORT || hit == UI_DRIVE_STORAGE || hit == UI_DRIVE_REMOVE)) {
                        unsigned choice = hit == UI_DRIVE_SLOT ? 0 : hit == UI_DRIVE_EXPORT ? 1 :
                            hit == UI_DRIVE_STORAGE ? 2 : hit == UI_DRIVE_REMOVE ? 3 : view.received_choice;
                        if (choice == 0) drive_pick_slot_source();
                        else if (choice == 1) drive_export_opened();
                        else if (choice == 2) drive_storage();
                        else if(!drive->sd_source)view.delete_dialog = 3;
                        if (choice != 2) view.received_actions = false;
                    }
                    else if ((buttons & VPAD_BUTTON_A) || hit == UI_RECEIVED_PICK || hit == UI_DRIVE_SEND ||
                             hit == UI_DRIVE_UPLOAD || hit == UI_DRIVE_MATCH) {
                        unsigned choice = hit == UI_RECEIVED_PICK ? 0 : hit == UI_DRIVE_MATCH ? 1 :
                            hit == UI_DRIVE_SEND ? 2 : hit == UI_DRIVE_UPLOAD ? 3 : view.received_choice;
                        if (choice == 0 && accounts && drive->backup.profiles[drive->profile].id) {
                            view.received_user = 0;
                            view.received_picker = true;
                        } else if (choice == 1) {
                            drive_match_profiles();
                            drive_prepare_restore();
                            view.received_actions = false;
                        } else if (choice == 2 && drive_opened_path()) {
                            view.transfer = (UiTransfer){.page=TRANSFER_TARGETS,.received=true};
                            collect_receivers(nearby,nearby_count);
                            view.received_actions = false;
                        } else if (choice == 3 && drive->linked) {
                            drive_upload_opened();
                            view.received_actions = false;
                        }
                    }
                } else {
                    view.received_actions = true;
                    view.received_more = false;
                    view.received_choice = 0;
                    view.received_start = OSGetSystemTime();
                }
                dirty = true;
                hit = UI_NONE;
                buttons = 0;
            }
            if (hit == UI_DRIVE_CONTENTS || (view.cloud && (buttons & VPAD_BUTTON_ZL) && drive_can_browse_save())) {
                drive_browse_save();
                dirty = true;
            }
            if (detail && (hit == UI_DRIVE_GAME || (buttons & VPAD_BUTTON_R))) {
                drive_next_game();
                dirty = true;
            }
            if (hit == UI_DRIVE_EXPORT || (detail && drive->backup.game_count < 2 && (buttons & VPAD_BUTTON_R))) {
                drive_export_opened();
                dirty = true;
            }
            if (hit == UI_DRIVE_SEND || (detail && (buttons & VPAD_BUTTON_Y))) {
                if (drive_opened_path()) {
                    view.transfer = (UiTransfer){.page=TRANSFER_TARGETS,.received=true};
                    collect_receivers(nearby,nearby_count);
                    dirty = true;
                }
            }
            if (hit == UI_DRIVE_UPLOAD || (detail && (buttons & VPAD_BUTTON_X) && (buttons & VPAD_BUTTON_ZL))) {
                drive_upload_opened();
                buttons &= ~VPAD_BUTTON_X;
                dirty = true;
            }
            if (hit == UI_DRIVE_SLOT || (drive->page == DRIVE_LOCAL && (buttons & VPAD_BUTTON_PLUS))) {
                if (drive->slot_review) drive_replace_slot();
                else drive_pick_slot_source();
                buttons &= ~VPAD_BUTTON_PLUS;
                dirty = true;
            }
            if (drive->slot_review && (buttons & VPAD_BUTTON_PLUS)) {
                drive_replace_slot();
                buttons &= ~VPAD_BUTTON_PLUS;
                dirty = true;
            }
            if (!drive_cloud_media() && drive_name_available() && (hit == UI_DRIVE_RENAME || (buttons & VPAD_BUTTON_PLUS))) {
                view.drive_rename_open = true;
                view.rename[0] = 0;
                view.numeric_keys = false;
                view.shift_mode = 0;
                view.last_shift = 0;
            view.key_selected = 0;
                buttons = 0;
                hit = UI_NONE;
                dirty = true;
            }
            if (hit == UI_DRIVE_TRASH || (drive->page == DRIVE_CLOUD && (buttons & VPAD_BUTTON_Y))) {
                if (drive_trash_available()) view.delete_dialog = 2;
                dirty = true;
            }
            bool received_list=!detail && (drive->page==DRIVE_RECEIVED || drive->page==DRIVE_HISTORY || incidents);
            if (hit==UI_DRIVE_PAGE || (!received_list && (buttons & VPAD_BUTTON_RIGHT) && drive->page!=DRIVE_CLOUD)) {
                drive_page(1); dirty=true;
            }
            if (!received_list && (buttons & VPAD_BUTTON_LEFT) && drive->page!=DRIVE_CLOUD) { drive_page(-1); dirty=true; }
            if (drive->pending && (hit == UI_BACK || (buttons & VPAD_BUTTON_B))) {
                drive_unlink();
                hit = UI_NONE;
                buttons &= ~VPAD_BUTTON_B;
                dirty = true;
            }
            if (hit == UI_DRIVE_BACK || hit == UI_BACK || (buttons & VPAD_BUTTON_B && (detail || incidents || drive->slot_source || drive->transfer || drive->folder[0] || (drive->page==DRIVE_HISTORY && drive->busy)))) {
                drive_back(); dirty = true;
            }
            if (hit == UI_DRIVE_GAME && drive->page == DRIVE_CLOUD && !detail) {
                open_section(UI_SAVED);
                hit = UI_NONE;
                dirty = true;
            }
            if (hit == UI_DRIVE_TARGET) { drive_target(1); dirty = true; }
            if (hit == UI_DRIVE_CLONE_ALL || (detail && (buttons & VPAD_BUTTON_L) && (buttons & VPAD_BUTTON_X))) {
                drive_clone_all();
                buttons &= ~(VPAD_BUTTON_L | VPAD_BUTTON_X);
                dirty = true;
            }
            if (hit == UI_DRIVE_MATCH || (detail && (buttons & VPAD_BUTTON_L))) { drive_match_profiles(); dirty = true; }
            if (hit == UI_DRIVE_STORAGE || (detail && (buttons & VPAD_BUTTON_ZL))) { drive_storage(); dirty = true; }
            if (hit == UI_DRIVE_UNLINK || hit == UI_DRIVE_REMOVE ||
                (!external_nunchuk_notch&&!view.nunchuk_control&&(buttons & VPAD_BUTTON_MINUS)) ||
                (incidents && (buttons & VPAD_BUTTON_Y))) {
                if (detail) view.delete_dialog = 3;
                else if (incidents) drive_incident_discard();
                else if(drive->page!=DRIVE_HISTORY)drive_unlink();
                dirty = true;
            }
            if (hit == UI_DRIVE_LOG || (buttons & VPAD_BUTTON_PLUS) || (incidents && (buttons & VPAD_BUTTON_X))) {
                if (detail) drive_prepare_restore();
                else if (incidents) drive_incident_log();
                dirty = true;
            }
            if (hit >= 0) {
                bool already_selected=(size_t)hit==drive->selected;
                drive_choose((size_t)hit);
                if (!detail && (drive->page == DRIVE_CLOUD || drive->page==DRIVE_HISTORY) && !drive->busy && already_selected) hit = UI_DRIVE;
                dirty = true;
            }
            if ((buttons & VPAD_BUTTON_UP) || (received_list && (buttons & VPAD_BUTTON_LEFT))) { drive_select(-1); dirty = true; }
            if ((buttons & VPAD_BUTTON_DOWN) || (received_list && (buttons & VPAD_BUTTON_RIGHT))) {
                size_t count=detail ? drive->backup.count : drive->count;
                size_t selected=detail ? drive->profile : drive->selected;
                if (count && selected+1<count) drive_select(1);
                else if (count && !view.list_edge) {
                    view.list_edge=OSGetSystemTime();
                    audio_play(SOUND_KEY);
                }
                dirty=true;
            }
            if (hit == UI_DRIVE_REFRESH || (!incidents && (buttons & VPAD_BUTTON_X))) {
                if (detail) drive_toggle_profile();
                else {
                    if (drive->page == DRIVE_RECEIVED) drive_invalidate_received();
                    drive_refresh();
                }
                dirty = true;
            }
            if (hit == UI_DRIVE || (buttons & VPAD_BUTTON_A && !(buttons & VPAD_BUTTON_B))) {
                if (!detail && drive->page < DRIVE_RECEIVED && !network) network = start_network(&ac);
                if (detail && !drive->review) drive_prepare_restore();
                else if (network || drive->page >= DRIVE_RECEIVED) drive_action();
                dirty = true;
            }
        }
        update_input_finished:
        {
            static CcPadPressure press,stick;
            const uint64_t ms=OSTicksToMilliseconds(OSGetSystemTime());
            const int ch=active_controller_channel;
            const bool gamepad=active_controller_kind==CC_PAD_GAMEPAD;
            const bool remote=active_controller_kind==CC_PAD_REMOTE;
            const bool ext=ch>=0&&ch<4;
            const uint64_t sample=gamepad?gamepad_seen:ext?external_seen[ch]:0;
            const bool fresh=sample&&ms>=sample&&ms-sample<REST_INPUT_STALE_MS;
            const int source=fresh?(gamepad?0:ext?1+4*(int)active_controller_kind+ch+(remote&&nunchuk_present[ch]?24:0):-1):-1;
            const uint32_t held=fresh?(gamepad?gamepad_visual_held:ext?external_visual_held[ch]:0):0;
            const uint32_t direction=fresh&&ext&&remote&&nunchuk_present[ch]?external_visual_stick[ch]:0;
            const bool reduce=view.setup.active?view.setup.prefs.reduce:ui_notice_reduced_motion();
            dirty|=cc_pad_pressure(&press,source,held,ms,reduce,view.controller_press);
            dirty|=cc_pad_pressure(&stick,source,direction,ms,reduce,view.controller_stick_press);
        }
        {
            static unsigned last_notch_sound;
            const bool preview=view.settings_open && view.settings_page==UI_NOTCH_PREVIEW_PAGE;
            const unsigned level=preview?view.notch_preview_level:view.queue_open?(view.dock_details?2:1):0;
            if(!view.offer_open && level!=last_notch_sound)audio_notch_change(last_notch_sound,level);
            last_notch_sound=level;
        }
        if (view.list_edge) {
            if (OSGetSystemTime()-view.list_edge >= OSMillisecondsToTicks(160)) view.list_edge=0;
            dirty=true;
        }
        MediaSendEvent delivered;
        while(media_take_sent_notice(&delivered)){
            dirty=true; /* Activity journal supplies the rows, no duplicate success alert. */
        }
        drive_cloud_measure_visible(view.cloud&&view.cloud_workspace&&!view.setup.active&&
            !view.settings_open&&!view.resting&&!view.cloud_progress&&!view.cloud_account_open);
        if (drive_tick()) dirty = true;
        static LocalCopyPhase local_copy_heard=LOCAL_COPY_CLOSED;
        static uint64_t local_copy_last_draw;
        const LocalCopyView *copy_feedback=drive_local_copy_view();
        if(view.transfer.page==TRANSFER_LOCAL_COPY){
            if(copy_feedback->phase==LOCAL_COPY_RESULT&&local_copy_heard!=LOCAL_COPY_RESULT)
                transfer_feedback(copy_feedback->success?SOUND_SUCCESS:SOUND_ERROR);
            local_copy_heard=copy_feedback->phase;
            uint64_t ms=OSTicksToMilliseconds(OSGetSystemTime());
            if((copy_feedback->phase==LOCAL_COPY_SCAN||copy_feedback->phase==LOCAL_COPY_RUNNING)&&
                ms-local_copy_last_draw>=64){local_copy_last_draw=ms;dirty=true;}
        }else local_copy_heard=LOCAL_COPY_CLOSED;

        static unsigned heard_trash;
        const DriveView *trash_feedback=drive_view();
        if(cloud_trash_terminal(trash_feedback->trash_state)&&trash_feedback->trash_serial!=heard_trash){
            heard_trash=trash_feedback->trash_serial;
            const bool removed=trash_feedback->trash_state==CLOUD_TRASH_OK;
            if(!view.cloud_progress || view.cloud_progress!=2){
                transfer_toast(removed?ISSUE_SENT:ISSUE_GENERAL,cc_text(removed?CC_TX_CLOUD_TRASH_OK:CC_TX_CLOUD_TRASH_ERROR));
                snprintf(view.toast_message,sizeof(view.toast_message),"%s",drive_trash_result_message());
            }
            if(removed||trash_feedback->trash_error==CLOUD_TRASH_ERROR_START)
                transfer_feedback(removed?SOUND_SUCCESS:SOUND_ERROR);
            dirty=true;
        }
        static bool heard_restore_result;
        static int heard_restore_stage=-1;
        static unsigned heard_restore_progress;
        static uint64_t restored_save_title;
        static bool restored_save_usb;
        const DriveView *restore_feedback_view=drive_view();
        if(view.cloud && restore_feedback_view->restoring){
            const int stage=restore_feedback(restore_feedback_view->percent);
            if(stage!=heard_restore_stage){
                const SoundCue sounds[]={SOUND_START,SOUND_PROFILE,SOUND_OPEN,SOUND_SEARCH,SOUND_TAB,SOUND_MARK,SOUND_SUCCESS,SOUND_BACK};
                audio_play(sounds[stage]);
            }
            else if(stage==RESTORE_FEEDBACK_VERIFY && restore_feedback_view->percent/10>heard_restore_progress/10)audio_play(SOUND_MOVE);
            heard_restore_stage=stage;
            heard_restore_progress=restore_feedback_view->percent;
            heard_restore_result=false;dirty=true;
        }else heard_restore_stage=-1;
        if(view.cloud && restore_feedback_view->restore_finished && !restore_feedback_view->restoring){
            OSTime now=OSGetSystemTime();
            if(!heard_restore_result){
                heard_restore_result=true;view.restore_feedback_at=(uint64_t)now;
                audio_play(restore_feedback_view->restore_failed?SOUND_ERROR:SOUND_SUCCESS);
            }
            const unsigned elapsed=(unsigned)OSTicksToMilliseconds(now-(OSTime)view.restore_feedback_at);
            if(elapsed<220)dirty=true;
            if(!drive_history_scoped()&&!restore_feedback_view->restore_failed && elapsed>=950){
                restored_save_title=restore_feedback_view->restore_title_id;
                restored_save_usb=restore_feedback_view->usb;
                drive_dismiss_restore();
                open_section(UI_SAVED);
                view.query[0]=0;saves_set_filter(view.query);
                dirty=true;
            }else if(!restore_feedback_view->restore_failed)dirty=true;
        }else if(!restore_feedback_view->restoring)heard_restore_result=false;
        if(restored_save_title && (!view.saved || (!saves_loading() && !saves_filter_busy()))){
            if(view.saved){
                for(size_t i=0;i<saves_game_count();++i){
                    SaveExport item;
                    if(saves_export_info(i,&item) && item.title_id==restored_save_title && item.usb==restored_save_usb){
                        view.game_selected=i;view.save_panel=true;view.save_panel_choice=0;view.save_panel_layer=0;dirty=true;
                        break;
                    }
                }
            }
            restored_save_title=0;
        }
        unsigned healed=drive_take_resolved_ticket();bool drive_notice_cleared=false;
        if(healed)for(unsigned j=view.issue_count;j--;)
            if(view.issues[j].drive_ticket==healed){remove_transfer_issue(j);dirty=drive_notice_cleared=true;}
        MediaItem recent_media;
        while(media_take_received(NULL,&recent_media)){cc_runtime_event(CC_LOG_RECEIVE,1);dirty=true;}
        char issue_title[95], issue_error[160];
        unsigned issue = drive_take_issue(issue_title,sizeof(issue_title),issue_error,sizeof(issue_error));
        if(drive_notice_cleared && !issue)audio_notice(AUDIO_NOTICE_RESOLVED);
        if(issue)cc_runtime_event(CC_LOG_DRIVE_ERROR,-1);
        if (issue) {
            add_transfer_issue(issue,0,issue_title,issue_error,AUDIO_NOTICE_ERROR);
            media_record_transfer_error(issue,issue_title,"Google Drive",issue==ISSUE_RECEIVED?"Google Drive":issue==ISSUE_SENT?"Wii U":"",
                issue==ISSUE_RECEIVED?"Wii U":issue==ISSUE_SENT?"Google Drive":"","drive",issue_error);
            view.issues[0].notice_cloud=view.issues[0].notice_error=true;view.issues[0].drive_ticket=drive_issue_ticket();
            if(view.issues[0].drive_ticket)view.issues[0].notice_kind=NC_DRIVE;
            dirty = true;
        }
        if (view.cloud && drive_view()->upload_prompt && !view.upload_prompt_step) {
            view.upload_prompt_step = drive_slot_replacing()?2:1;
            view.drive_rename_open = true;
            if(drive_slot_replacing())snprintf(view.rename,sizeof(view.rename),"%s",drive_slot_previous_note());
            else view.rename[0] = 0;
            view.numeric_keys = false;
            view.shift_mode = 0;
            view.last_shift = 0;
            view.key_selected = 0;
            dirty = true;
        }
        int upload_result = drive_take_upload_result();
        if (upload_result) {
            cc_runtime_event(CC_LOG_UPLOAD,upload_result);
            transfer_feedback(upload_result > 0 ? SOUND_SUCCESS : SOUND_ERROR);
            dirty = true;
        }
        if ((view.save_panel || view.account_panel) && OSGetSystemTime()-view.save_panel_start < OSMillisecondsToTicks(220)) dirty = true;
        if (view.received_actions && OSGetSystemTime()-view.received_start < OSMillisecondsToTicks(220)) dirty = true;
        if (drive_take_media() && view.cloud && view.transfer.page == TRANSFER_NONE) {
            dirty = true;
        }
        if (drive_take_received_media()) {
            viewing_received_file = true;
            view.cloud = false;
            view.gallery = view.received_images = view.media_detail = true;
            view.media_info = view.media_multi = false;
            view.media_delete[0] = 0;
            dirty = true;
        }
        const unsigned underruns=audio_music_take_underruns(),recoveries=audio_music_take_recoveries();
        if(underruns)cc_runtime_event(CC_LOG_MUSIC_UNDERRUN,(int)underruns);
        if(recoveries)cc_runtime_event(CC_LOG_MUSIC_RECOVERY,(int)recoveries);
        const unsigned callback_gaps=audio_music_take_callback_gaps();
        if(callback_gaps)cc_runtime_event(CC_LOG_MUSIC_CALLBACK_GAP,(int)callback_gaps);
        audio_effect_audition(view.settings_open&&!view.cache_page&&view.settings_page==UI_EFFECTS_PAGE);
        {
            const int ch=active_controller_channel;const uint32_t lateral=VPAD_BUTTON_LEFT|VPAD_BUTTON_RIGHT;
            const bool remote_source=ch>=0&&ch<4&&external_seen[ch]&&controller_now>=external_seen[ch]&&controller_now-external_seen[ch]<=REST_INPUT_STALE_MS;
            const uint32_t held=active_controller_kind==CC_PAD_GAMEPAD?gamepad_slider_held:remote_source?external_slider_held[ch]:0;
            const bool owns= !view.now_playing&&!view.concentration.target.kind&&ui_audio_slider_valid(&view,3)&&
                (view.audio_slider_active==4 || (view.settings_selected==10&&(held&lateral)!=0&&(held&lateral)!=lateral));
            audio_remote_preview_hold(owns);
        }
        static uint32_t last_rest_second=UINT32_MAX;
        uint32_t rest_position,rest_duration;
        if(view.resting&&!view.rest_rockola&&!audio_loop_music()&&audio_music_timeline(&rest_position,&rest_duration)){
            if(rest_position/1000u!=last_rest_second){last_rest_second=rest_position/1000u;dirty=true;}
        }else last_rest_second=UINT32_MAX;
        static RemoteSampleStatus last_remote_sample;
        RemoteSampleStatus current_remote_sample=audio_remote_sample_status();
        if(current_remote_sample!=last_remote_sample){
            if(view.settings_open && !view.cache_page && view.settings_page==2)dirty=true;
            last_remote_sample=current_remote_sample;
        }
        static bool last_music_paused,last_music_buffering,last_music_waiting;
        const bool music_paused_now=audio_paused_music(),music_buffering_now=audio_music_buffering(),
                   music_waiting_now=audio_music_read_waiting();
        if(last_music_buffering!=music_buffering_now || last_music_waiting!=music_waiting_now) {
            if(ui_notch_music_available(&view)||view.resting || (view.settings_open && view.settings_page==2))dirty=true;
            last_music_buffering=music_buffering_now;last_music_waiting=music_waiting_now;
        }
        if(last_music_paused!=music_paused_now) {
            if(ui_notch_music_available(&view)||view.resting || (view.settings_open && view.settings_page==2))dirty=true;
            last_music_paused=music_paused_now;
        }
        const int scanned_music=audio_picker_scan_tick();
        if(scanned_music) {
            cc_runtime_event(CC_LOG_MUSIC_SCAN,scanned_music);
            const char *notice=scanned_music==-2?cc_text(CC_TX_SCAN_CANCELED_0566):scanned_music==-1?
                cc_text(CC_TX_COULD_NOT_READ_THIS_FOLDER_0691):"";
            if(view.resting) {
                snprintf(view.rest_music_notice,sizeof(view.rest_music_notice),"%s",
                    scanned_music==1 && audio_picker_busy()?cc_text(CC_TX_PREPARING_TRACK_0782):notice);
                if(view.rest_rockola_cursor>=audio_rockola_count())view.rest_rockola_cursor=0;
            } else if(view.settings_open && view.settings_page==3) {
                snprintf(view.settings_notice,sizeof(view.settings_notice),"%s",notice);
                if(view.settings_selected>=audio_picker_count())view.settings_selected=0;
            }
            if(scanned_music<0)audio_play(scanned_music==-2?SOUND_BACK:SOUND_ERROR);
            dirty=true;
        }
        const bool rockola_import=audio_picker_rockola_pending();
        const bool automatic_rockola=audio_picker_rockola_automatic();
        const int imported=audio_picker_tick();
        if(imported)cc_runtime_event(CC_LOG_MUSIC_IMPORT,imported);
        if(imported && rockola_import){
            snprintf(view.rest_music_notice,sizeof(view.rest_music_notice),"%s",imported==1?
                (audio_rockola_builtin_active()?cc_text(CC_TX_PLAYING_BUNDLED_TRACK_0889):cc_text(CC_TX_PLAYING_FROM_SD_0887)):
                imported==-2?cc_text(CC_TX_SELECTION_CANCELED_0925):cc_text(CC_TX_TRACK_COULD_NOT_BE_PLAYED_0546));
            if(imported==1&&!automatic_rockola)view.rest_rockola=false;
            if(!view.resting && view.settings_open && view.settings_page==2)
                snprintf(view.settings_notice,sizeof(view.settings_notice),"%s",view.rest_music_notice);
            if(!automatic_rockola)audio_play(imported==1?SOUND_SUCCESS:imported==-2?SOUND_BACK:SOUND_ERROR);
            dirty=true;
        } else if(imported && view.settings_open && view.settings_page==3){
            if(imported==1){
                view.music_count=audio_list_tracks();
                view.settings_page=2;view.settings_selected=7;
            }
            snprintf(view.settings_notice,sizeof(view.settings_notice),"%s",imported==1?cc_text(CC_TX_TRACK_ADDED_TO_LIBRARY_0768):
                imported==-2?cc_text(CC_TX_IMPORT_CANCELED_0506):cc_text(CC_TX_COULD_NOT_IMPORT_CHECK_FORMAT_DURATION_0680));
            audio_play(imported==1?SOUND_SUCCESS:imported==-2?SOUND_BACK:SOUND_ERROR);
            dirty=true;
        }
        media_set_visible((view.gallery || view.file_preview) && !view.resting && !view.settings_open);
        media_set_detail(view.file_preview || (view.gallery && view.media_detail && !view.media_info));
        media_defer_preview(view.gallery && view.media_detail && !view.media_info && video_status()==VIDEO_PLAYING);
        if (media_tick() && (view.gallery || view.file_preview)) dirty = true;
        const MediaItem *clip=view.gallery && view.media_detail ? media_item(media_selected()) : NULL;
        const bool has_clip=video_supported() && clip && media_playable(clip->name);
        const bool watching_video=has_clip && !view.media_info;
        const bool audio_clip=clip&&!strncmp(media_mime(clip->name),"audio/",6);
        audio_update_preview_art_revision(audio_clip?clip->path:NULL,audio_clip?clip->bytes:0,audio_clip?clip->date:0);
        if(audio_music_tick())dirty=true;
        const bool artwork_was_pending=audio_music_art_pending();
        if(audio_cover_tick()){
            view.now_music.art_revision++;
            if(artwork_was_pending&&!audio_music_art_pending()&&audio_music_art_available())
                view.now_music.art_ready_since=OSTicksToMilliseconds(OSGetSystemTime());
            dirty=true;
        }
        {
            uint64_t np_now=OSTicksToMilliseconds(OSGetSystemTime());
            const bool eligible=ui_now_playing_allowed(&view)&&!watching_video;
            if(np_observe_art_ready(&view.now_music,&view.now_playing,audio_music_revision(),*audio_current()&&(view.now_playing||!audio_music_silenced()),eligible,audio_music_art_pending(),audio_music_art_available(),np_now))dirty=true;
            if(!audio_now_playing_enabled()&&(view.now_music.since||view.now_music.art_wait_since||view.now_music.late_art_wait)){
                view.now_music.since=view.now_music.art_wait_since=0;view.now_music.late_art_wait=false;dirty=true;
            }
            if(view.now_playing){
                const NowPlayingState *player=&view.now_music;
                const bool order_moving=player->order_phase&&!ui_notice_reduced_motion()&&rest_order_age(player->order_since,np_now)<REST_ORDER_MOTION_MS;
                unsigned wait=np_open_progress(player,np_now,ui_notice_reduced_motion())<1000||order_moving?32:500;
                if((wait==500&&view.now_music.last_level_paint<view.now_music.opened+NP_OPEN_MS)||np_elapsed(np_now,view.now_music.last_level_paint)>=wait){view.now_music.last_level_paint=np_now;dirty=true;}
            }
        }
        audio_video_focus(watching_video && !view.resting);
        const bool resume_changed=has_clip?
            strcmp(resume_clip.path,clip->path) || resume_clip.bytes!=clip->bytes || resume_clip.date!=clip->date:
            resume_clip.path[0]!=0;
        if(resume_changed) {
            if(resume_clip.path[0] && !media_resume_pending() && !media_resume_busy())media_resume_store(&resume_clip,video_position(),video_duration());
            media_resume_offer(0);
            resume_clip=(MediaItem){0};
            if(has_clip){resume_clip=*clip;media_resume_lookup(clip);}
            dirty=true;
        }
        if(media_resume_tick() && has_clip)dirty=true;
        video_set_path(has_clip?clip->path:NULL);
        video_background(view.resting || view.queue_open || view.settings_open || view.alerts_modal || view.offer_open || view.media_info || view.transfer.page!=TRANSFER_NONE);
        if(video_tick() && clip && !view.resting && !view.queue_open && !view.settings_open &&
           !view.offer_open && ui_video_needs_redraw(&view))dirty=true;
        if(file_browser_progress_tick() && view.files_open && view.file_storage && !view.resting &&
            !view.queue_open && !view.settings_open && !view.offer_open)dirty=true;
        if(system_inventory_tick() && view.files_open && view.file_storage && !view.settings_open)dirty=true;
        if (file_browser_tick() && view.files_open) {
            const BrowserView *files=file_browser_view();
            if(!view.file_storage)++view.file_content_revision;
            if(files->scan_result!=SD_SCAN_NONE)cc_runtime_event(CC_LOG_SD_SCAN,files->scan_result);
            if(files->scan_result==SD_SCAN_SUCCESS)view.storage_reveal=OSGetSystemTime();
            dirty=true;
        }
        const DriveView *save_scene=drive_view();
        const bool save_catalog_visible=view.saved||(view.cloud&&(!view.cloud_workspace||
            save_scene->detail||save_scene->restoring||save_scene->restore_finished));
        if (saves_poll_loading() && save_catalog_visible) {
            if (view.save_accounts) saves_prefetch_accounts();
            dirty = true;
        }
        if (saves_poll_icons() && save_catalog_visible && !saves_filter_busy()) dirty = true;
        if(ui_search_suggestions_tick(&view))dirty=true;
#ifdef CREAM_PERF
        perf_logic(logic_begin, (unsigned)discovery.started + link_job.active +
                   saves_loading() + saves_thumbnails_loading() + (queue_view.active != 0));
#endif
        if(ui_debug_scroll_sync(&view))dirty=true;
        if(graphics)ui_hover_sample(&view,ir.visible && remote_current && !ir.held && !ir.grab_block && !gamepad_action,
                ir.x,ir.y,OSTicksToMilliseconds(OSGetSystemTime()));
        static bool notices_last_open,notices_last_demo;static unsigned notices_motion_frame;
        const bool noticed_demo=view.settings_open&&view.settings_page==UI_NOTCH_PREVIEW_PAGE;
        const bool notices_immediate=view.offer_open||view.drop_plan||view.setup.active||view.update_layer||view.now_playing||
            view.concentration.target.kind||view.update_notice_return[0]||view.update_notice_request[0]||view.update_previous_request||noticed_demo!=notices_last_demo;
        notices_last_demo=noticed_demo;
        if(nc_motion_tick(view.alerts_modal,notices_immediate,ui_notice_reduced_motion(),OSTicksToMilliseconds(OSGetSystemTime()),
            &notices_last_open,&view.alerts_motion_since,&view.alerts_motion_closing,&notices_motion_frame))dirty=true;
        const bool scroll_redraw=ui_scroll_draw_due(OSTicksToMilliseconds(OSGetSystemTime()));
        if (graphics && (dirty || scroll_redraw) && ui_ready()) {
            const uint64_t drawn_ms=OSTicksToMilliseconds(OSGetSystemTime());
            if(dirty)ui_draw(&view);else ui_draw_scroll(&view);
            if(view.concentration.wait_first_paint&&ui_concentration_first_painted(&view.concentration)){
                view.concentration.visual_started=OSTicksToMilliseconds(OSGetSystemTime());
                view.concentration.wait_first_paint=false;
            }
            if(view.cloud&&drive_history_scoped()&&!drive_view()->busy&&
               (drive_view()->review||drive_view()->history_recovery_review||view.received_picker)&&
               !view.queue_open&&!view.alerts_modal&&!view.offer_open&&!view.workspace_nav&&!view.update_layer&&
               !view.now_playing&&!view.concentration.target.kind&&!ui_update_sheet(&view))view.game_backup_review_painted=true;
            if(view.transfer.page==TRANSFER_LOCAL_COPY&&drive_local_copy_view()->phase==LOCAL_COPY_REVIEW&&
               !view.queue_open&&!view.alerts_modal&&!view.offer_open&&!view.workspace_nav&&!view.now_playing&&
               !view.concentration.target.kind&&!view.update_layer&&!view.resting)view.transfer.local_copy_painted=true;
            if(view.transfer.page==TRANSFER_LAN_REVIEW && view.transfer.lan_slot_ready && !view.queue_open && !view.alerts_modal && !view.offer_open && !view.workspace_nav && !view.now_playing && !view.concentration.target.kind && !view.update_layer && !view.resting) view.transfer.lan_slot_painted=true;
            update_first_draw=true;
            if(update_entry_pending && view.settings_open && view.settings_page==UI_UPDATE_PAGE){
                cc_runtime_event(CC_LOG_UPDATE,201);update_entry_pending=false;
            }
            ui_scroll_did_draw(drawn_ms);
            rest_display_presented(&view.rest_display,drawn_ms);
            if (lan_result_cue != SOUND_CUE_COUNT) {
                transfer_feedback(lan_result_cue);
                lan_result_cue=SOUND_CUE_COUNT;
            }
            dirty = false;
        } else if (graphics && !dirty && ui_ready() && ui_scroll_overlay_allowed(OSTicksToMilliseconds(OSGetSystemTime())) && ui_animating(&view)) {
            const uint64_t drawn_ms=OSTicksToMilliseconds(OSGetSystemTime());
            ui_animate(&view);
            ui_scroll_did_animate(drawn_ms);
            rest_display_presented(&view.rest_display,drawn_ms);
        } else if (graphics) {
            if (!dirty) ui_idle(&view);
        } else {
            if(view.setup.active){
                /* No graphics: retain the first-run fence and report the same focus
                   and actions on the console without spamming on every poll. */
                static SetupWizard previous;static bool shown;
                SetupWizard *w=&view.setup;
                if(!shown || previous.step!=w->step || previous.focus!=w->focus || previous.error!=w->error ||
                    memcmp(&previous.prefs,&w->prefs,sizeof(w->prefs))){
                    unsigned n=setup_rows(w->step),i=w->focus;
                    unsigned id=w->step==SETUP_WELCOME?2034:i==n?(w->step==SETUP_REVIEW?2033:2019):i>n?(w->step && i==n+1?2020:2032):
                        w->step==0?(i==0?2012:i==1?1227:1226):w->step==1?(i<7?2015:2016+i-7):w->step==SETUP_PRIVACY?(i<2?2025+i:CC_TX_HIGHLIGHT_ALERTS_0891):w->step==SETUP_CONTROLS?CC_TX_SETUP_CONTROL_TITLE:2029;
                    WHBLogPrintf("%s: %s",cc_text_in(w->step==SETUP_WELCOME?2000:w->step==SETUP_CONTROLS?CC_TX_SETUP_CONTROL_TITLE:w->step==SETUP_PRIVACY?CC_TX_SETUP_PRIVACY_TITLE:w->step==SETUP_DRIVE?2005:w->step==SETUP_LAN?CC_TX_SETUP_LAN_TITLE:w->step==SETUP_NOTIFICATIONS?CC_TX_SETUP_NOTIFICATIONS_TITLE:w->step==SETUP_REVIEW?2006:2002+w->step,w->prefs.lang),cc_text_in(id,w->prefs.lang));
                    previous=*w;shown=true;
                }
            }
            WHBLogConsoleDraw();
        }
        if (home_menu_locked)
            home_menu_update(drive_view()->busy || lan_transfer_active() || send_queue_busy() ||
                             media_work_active() || saves_background_busy() ||
                             discovery.started || link_job.active || online_job.active || update_staging(update_view()->phase));
#ifdef CREAM_PERF_BASELINE
        OSSleepTicks(OSMillisecondsToTicks(8));
#else
        if (!graphics || !ui_accelerated()) OSSleepTicks(OSMillisecondsToTicks(2));
        else OSSleepTicks(OSMillisecondsToTicks(1));
#endif
    }

    if(graphics && update_exit_requested)ui_exit_screen(false,update_restart_requested);
    controller_rumble_stop();
#ifdef CREAM_PERF
    if (perf_enabled()) perf_toggle(sd ? WHBGetSdCardMountPath() : NULL, ui_backend());
#endif
    for(unsigned retry=0;rest_lcd_owned && retry<4;++retry) {
        if(rest_wake_gamepad(&rest_lcd_owned))break;
        OSSleepTicks(OSMillisecondsToTicks(45));
    }
    if (discovery.started) {
        atomic_store(&discovery.cancel, true);
        pthread_join(discovery.thread, NULL);
    }
    cancel_link();
    cc_cache_sweep_close(&maintenance);
    online_export_shutdown();
    update_shutdown();
    slot_review_stop();
    send_queue_shutdown();
    speed_shutdown();
    drive_shutdown();
    system_inventory_shutdown();
    file_browser_shutdown();
    if(resume_clip.path[0] && !media_resume_pending() && !media_resume_busy())media_resume_store(&resume_clip,video_position(),video_duration());
    video_shutdown();
    media_shutdown();
    saves_close();
    lan_host_stop();lan_dispose_partials();
    if (network) curl_global_cleanup();
    if (ac) ACFinalize();
    stop_diagnostic();
    if (graphics) {
        if(update_exit_requested)ui_exit_screen(true,update_restart_requested);
        audio_shutdown();
        ui_shutdown();
    }
    else WHBLogConsoleFree();
    int update_apply_result=CC_UPDATE_APPLY_NOT_STAGED;
    if(update_exit_requested) {
        update_apply_result=update_apply_on_exit();
        cc_runtime_event(CC_LOG_UPDATE,update_apply_result<0?update_apply_result:100+update_apply_result);
    }
    cc_runtime_shutdown();
    if (sd) {
        // Old versions persisted ordinary notices. Leave recovery journals intact.
        char old_notices[360];
        const char *mount = WHBGetSdCardMountPath();
        if (mount && *mount) {
            int n = snprintf(old_notices,sizeof(old_notices),"%s" CREAM_CONFIG_DIR "/transfer-issues.bin",mount);
            if (n > 0 && (size_t)n < sizeof(old_notices)) remove(old_notices);
        }
        WHBUnmountSdCard();
    }
    KPADShutdown();
    home_menu_update(false);
    if(!update_exit_requested)update_release_loader();
    if(update_exit_requested) {
        /* process_running() deliberately ended our application loop without
         * a ProcUI EXITING event. Ask the OS to leave and process its messages
         * until WHB performs ProcUIShutdown. No SYS exit shortcut. */
        /* Never restart the previous, failed or unverified package. The
           documented Aroma launch export is optional; a synchronous failure
           is handled by the ordinary menu route. */
        const bool restarted=update_restart_requested&&update_restart_after_apply(update_apply_result);
        update_release_loader();
        if(!restarted)SYSLaunchMenu();
        const OSTime deadline=OSGetSystemTime()+OSMillisecondsToTicks(6000);
        while(WHBProcIsRunning()){
            if(OSGetSystemTime()>=deadline){
                /* The menu request was already issued; do not wait without
                 * bound for a late foreground callback. Still let WHB run
                 * its ProcUI shutdown path. */
                WHBProcStopRunning();
                (void)WHBProcIsRunning();
                break;
            }
            OSSleepTicks(OSMillisecondsToTicks(16));
        }
    }
    WHBProcShutdown();
    return 0;
}
