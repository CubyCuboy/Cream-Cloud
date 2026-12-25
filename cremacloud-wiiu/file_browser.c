#include "file_browser.h"
#include "display_bytes.h"
#include "cream_paths.h"
#include "system_inventory_policy.h"
#include "drive.h"
#include "home_menu.h"
#include "media.h"
#include "local_cache.h"
#include "send_queue.h"
#include "runtime_health.h"

#include <coreinit/thread.h>
#include <coreinit/time.h>
#include <coreinit/filesystem_fsa.h>
#include <dirent.h>
#include <errno.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <unistd.h>
#include <time.h>

#define ONLINE_DIR CREAM_CONFIG_DIR "/Online"
#define CAPTURE_DIR "/wiiu/screenshots"

static const char *const categories[] = {
    [FILE_MULTIMEDIA] = CREAM_MEDIA_DIR, [FILE_RECEIVED] = CREAM_RECEIVED_DIR,
    [FILE_BACKUP] = CREAM_BACKUP_DIR, [FILE_ONLINE] = ONLINE_DIR, [FILE_CAPTURE] = CAPTURE_DIR
};
static BrowserView view, pending;
static BrowserEntry *entries;
static char mount_path[128];
static atomic_bool done;
static atomic_int work_state, work_phase;
static atomic_uint work_entries;
static pthread_t thread;
static bool active, available, reopen, measure, fetch_snapshot;
static bool shortcut_root;
static unsigned worker_entries;
static OSTime next_progress_poll;
_Static_assert((int)FILE_KIND_COUNT==(int)CC_STORAGE_CATEGORIES,"storage cache categories");

static bool snapshot_path(char out[512])
{
    int n=snprintf(out,512,"%s" CREAM_CONFIG_DIR "/almacenamiento-v1.txt",mount_path);
    return n>0 && n<512;
}

static void restore_snapshot(BrowserView *result)
{
    CcStorageSnapshot snapshot;
    char path[512];
    if(!snapshot_path(path) || !cc_storage_load(path,&snapshot))return;
    result->total=snapshot.total;
    result->free=snapshot.free;
    result->scanned_at=snapshot.date;
    result->cached=true;
    result->cache_failed=false;
    memcpy(result->used,snapshot.categories,sizeof(result->used));
}

static bool scan_cancelled(void)
{
    return atomic_load_explicit(&work_state,memory_order_acquire)==SD_WORK_CANCELLED;
}

static void scan_stage(SdScanPhase phase)
{
    atomic_store_explicit(&work_entries,worker_entries,memory_order_relaxed);
    atomic_store_explicit(&work_phase,phase,memory_order_release);
}

/* Wii U scheduling is cooperative, and storage is shared with music and video.
 * Release the CPU and give other SD requests room instead of issuing an
 * unrestricted stream of stat/read directory requests. No application lock is
 * held when sleeping. */
static void scan_visit(bool report)
{
    ++worker_entries;
    if(report && (worker_entries&7u)==0)
        atomic_store_explicit(&work_entries,worker_entries,memory_order_relaxed);
    if(cc_runtime_pressure()) { if((worker_entries&7u)==0)OSSleepTicks(OSMillisecondsToTicks(4)); }
    else if((worker_entries&7u)==0)OSSleepTicks(OSMillisecondsToTicks(1));
}

static const char *shortcut_path(unsigned kind)
{
    return kind == FILE_APP ? CREAM_SD_DIR : categories[kind];
}

const BrowserView *file_browser_view(void) { return &view; }

static bool inside(const char *path, const char *prefix)
{
    size_t n = strlen(prefix);
    return !strncasecmp(path,prefix,n) && (!path[n] || path[n] == '/');
}

static bool child_path(char *out, size_t capacity, const char *parent, const char *name)
{
    if (!name[0] || !strcmp(name,".") || !strcmp(name,"..") || strpbrk(name,"/\\:")) return false;
    int n = snprintf(out,capacity,"%s%s%s",parent,!strcmp(parent,"/") ? "" : "/",name);
    return n >= 0 && (size_t)n < capacity;
}

static bool full_path(char *out, size_t capacity, const char *path)
{
    if(strcmp(mount_path,"fs:" SYS_SD_VOLUME)||!sys_sd_relative(path))return false;
    int n = snprintf(out,capacity,"%s%s",mount_path,path);
    return n >= 0 && (size_t)n < capacity;
}

static unsigned file_kind(const char *path)
{
    for (unsigned i = FILE_MULTIMEDIA; i <= FILE_CAPTURE; ++i)
        if (inside(path,categories[i])) return i;
    return inside(path,CREAM_SD_DIR) || inside(path,CREAM_APP_DIR) ? FILE_APP : FILE_EXTERNAL;
}

static bool visible(const char *path, const char *name)
{
    return name[0] != '.' && !(inside(path,CREAM_RECEIVED_DIR) && !strcasecmp(name,"origen.txt")) &&
           (!inside(path,CREAM_CONFIG_DIR) || inside(path,ONLINE_DIR)) && !inside(path,CREAM_TEMP_DIR);
}

static bool removable(unsigned kind, const char *name)
{
    const char *ext = strrchr(name,'.');
    if (kind == FILE_MULTIMEDIA) return true;
    if (kind == FILE_RECEIVED || kind == FILE_BACKUP || kind == FILE_ONLINE)
        return ext && !strcasecmp(ext,".zip");
    return kind == FILE_CAPTURE && !strncmp(media_mime(name),"image/",6);
}

static int read_stat(const char *path, struct stat *info)
{
    int result = lstat(path,info);
    // The mounted SD uses FAT. Older devoptab versions only expose stat.
    return result && (errno == ENOSYS || errno == ENOTSUP) ? stat(path,info) : result;
}

static bool sd_directory(const char *path)
{
    char checked[900];
    const int n=snprintf(checked,sizeof(checked),"%s",path);
    const size_t root=sizeof("fs:" SYS_SD_VOLUME)-1;
    if(n<0||n>=(int)sizeof(checked)||strncmp(checked,"fs:",3)||!sys_sd_path(checked+3)){errno=EINVAL;return false;}
    struct stat st;
    for(char *p=checked+root;;++p){
        if(*p && *p!='/')continue;
        const char separator=*p;*p=0;
        const int result=read_stat(checked,&st);
        if(!result&&!S_ISDIR(st.st_mode))errno=ENOTDIR;
        const bool ok=result==0&&S_ISDIR(st.st_mode);
        *p=separator;
        if(!ok){if(!errno)errno=ENOTDIR;return false;}
        if(!separator)return true;
    }
}
static uint64_t directory_size(const char *path,const char *exclude,bool *complete)
{
    enum { MAX_LEVELS = 20 };
    struct WalkLevel { DIR *dir; char path[900]; };
    struct WalkLevel *levels = calloc(MAX_LEVELS,sizeof(*levels));
    if (!levels) { *complete=false; return 0; }
    uint64_t total = 0;
    unsigned depth = 0;
    snprintf(levels[0].path,sizeof(levels[0].path),"%s",path);
    levels[0].dir = sd_directory(path)?opendir(path):NULL;
    if (!levels[0].dir && errno!=ENOENT)*complete=false;
    if (levels[0].dir) {
        while (!scan_cancelled()) {
            struct WalkLevel *level = &levels[depth];
            errno=0;
            struct dirent *item = readdir(level->dir);
            if (!item) {
                if(errno)*complete=false;
                closedir(level->dir);
                level->dir = NULL;
                if (!depth) break;
                --depth;
                continue;
            }
            char child[900];
            struct stat info;
            if (!strcmp(item->d_name,".") || !strcmp(item->d_name,".."))continue;
            if (!child_path(child,sizeof(child),level->path,item->d_name)){*complete=false;continue;}
            if(exclude && !strcasecmp(child,exclude))continue;
            scan_visit(true);
            if (scan_cancelled())break;
            if (read_stat(child,&info) != 0) {
                if(errno!=ENOENT)*complete=false;
                continue;
            }
            if (S_ISREG(info.st_mode) && info.st_size > 0) {
                if((uint64_t)info.st_size<=UINT64_MAX-total)total+=(uint64_t)info.st_size;
                else *complete=false;
            }
            if (S_ISDIR(info.st_mode)) {
                if(depth+1>=MAX_LEVELS){*complete=false;continue;}
                DIR *dir = opendir(child);
                if (!dir) { if(errno!=ENOENT)*complete=false; continue; }
                ++depth;
                levels[depth].dir = dir;
                snprintf(levels[depth].path,sizeof(levels[depth].path),"%s",child);
            }
        }
        while (levels[depth].dir) {
            closedir(levels[depth].dir);
            if (!depth) break;
            --depth;
        }
    }
    free(levels);
    return total;
}

static int sort_entries(const void *left, const void *right)
{
    const BrowserEntry *a = left, *b = right;
    if (a->shortcut != b->shortcut) return a->shortcut ? -1 : 1;
    if (a->folder != b->folder) return a->folder ? -1 : 1;
    return strcasecmp(a->name,b->name);
}

static bool append(BrowserEntry **items, size_t *count, size_t *capacity, const char *name,
                   unsigned kind, bool folder, bool shortcut, uint64_t size)
{
    if (*count == *capacity) {
        size_t next = *capacity ? *capacity*2 : 32;
        if (next < *capacity || next > SIZE_MAX / sizeof(**items)) return false;
        BrowserEntry *resized = realloc(*items,next*sizeof(**items));
        if (!resized) return false;
        *items = resized;
        *capacity = next;
    }
    BrowserEntry *item = &(*items)[(*count)++];
    *item = (BrowserEntry){.size=size,.kind=kind,.folder=folder,.shortcut=shortcut,
                           .removable=!folder && removable(kind,name)};
    snprintf(item->name,sizeof(item->name),"%s",name);
    return true;
}

bool sd_free_space(const char *mount, uint64_t *bytes)
{
    if (!mount || !*mount) return false;
    const char *path = strchr(mount, ':');
    FSAClientHandle client = FSAAddClient(NULL);
    if (client > 0) {
        bool ok = FSAGetFreeSpaceSize(client, path ? path+1 : mount, bytes) >= 0;
        FSADelClient(client);
        if (ok) return true;
    }
    struct statvfs disk;
    if (statvfs(mount,&disk) != 0) return false;
    *bytes = (uint64_t)(disk.f_frsize ? disk.f_frsize : disk.f_bsize)*disk.f_bavail;
    return true;
}

static void measure_sd(BrowserView *result)
{
    // WUT's statvfs may return ENOSYS for the default SD mount.
    const char *path = strchr(mount_path,':');
    path = path ? path+1 : mount_path;
    FSAClientHandle client = FSAAddClient(NULL);
    if (client > 0) {
        FSADeviceInfo info = {0};
        uint64_t free_bytes = 0;
        if (FSAGetDeviceInfo(client,path,&info) >= 0 &&
            FSAGetFreeSpaceSize(client,path,&free_bytes) >= 0 &&
            info.deviceSectorSize && info.deviceSizeInSectors <= UINT64_MAX/info.deviceSectorSize) {
            uint64_t capacity = info.deviceSizeInSectors*info.deviceSectorSize;
            if (capacity && free_bytes <= capacity) {
                result->total = capacity;
                result->free = free_bytes;
            }
        }
        FSADelClient(client);
    }
    if (result->total) return;
    struct statvfs disk = {0};
    if (statvfs(mount_path,&disk) == 0) {
        uint64_t block = disk.f_frsize ? disk.f_frsize : disk.f_bsize;
        if(block && disk.f_blocks && disk.f_blocks<=UINT64_MAX/block && disk.f_bfree<=disk.f_blocks) {
            result->total=(uint64_t)disk.f_blocks*block;
            result->free=(uint64_t)disk.f_bfree*block;
        }
    }
}

static void scan_storage(void)
{
    BrowserView measured={0};
    char path[900],excluded[900];
    scan_stage(SD_SCAN_CAPACITY);
    if(scan_cancelled())return;
    measure_sd(&measured);
    bool complete=measured.total!=0;
    for(unsigned i=FILE_MULTIMEDIA;i<=FILE_CAPTURE&&complete&&!scan_cancelled();++i) {
        scan_stage((SdScanPhase)(SD_SCAN_MULTIMEDIA+i-FILE_MULTIMEDIA));
        complete=full_path(path,sizeof(path),categories[i]);
        if(complete)measured.used[i]=directory_size(path,NULL,&complete);
    }
    if(complete && !scan_cancelled()) {
        scan_stage(SD_SCAN_APP);
        complete=full_path(path,sizeof(path),CREAM_APP_DIR) &&
                 full_path(excluded,sizeof(excluded),ONLINE_DIR);
        /* Online accounts were counted already. Skip that subtree instead of
           reading it a second time to subtract its total. */
        if(complete)measured.used[FILE_APP]=directory_size(path,excluded,&complete);
    }
    if(complete && !scan_cancelled()) {
        scan_stage(SD_SCAN_TEMPORARY);
        complete=full_path(path,sizeof(path),CREAM_TEMP_DIR);
        const uint64_t temporary=complete?directory_size(path,NULL,&complete):0;
        if(temporary<=UINT64_MAX-measured.used[FILE_APP])measured.used[FILE_APP]+=temporary;
        else complete=false;
    }
    if(scan_cancelled())return;
    if(!complete) {
        pending.scan_result=SD_SCAN_FAILED;
        snprintf(pending.notice,sizeof(pending.notice),"No se pudo completar el análisis. Se conserva el anterior si existe.");
        return;
    }
    const time_t now=time(NULL);
    CcStorageSnapshot snapshot={.total=measured.total,.free=measured.free,.date=now>0?(int64_t)now:0};
    memcpy(snapshot.categories,measured.used,sizeof(snapshot.categories));
    if(!sd_claim_work(&work_state,SD_WORK_COMMITTING))return;
    scan_stage(SD_SCAN_SAVE);
    char cache_path[512];
    pending.cache_failed=!(snapshot_path(cache_path) && cc_storage_save(cache_path,&snapshot));
    pending.total=snapshot.total;
    pending.free=snapshot.free;
    pending.scanned_at=snapshot.date;
    pending.cached=false;
    pending.scan_result=SD_SCAN_SUCCESS;
    memcpy(pending.used,snapshot.categories,sizeof(pending.used));
}

static void scan_folder(void)
{
    if(fetch_snapshot && !scan_cancelled())restore_snapshot(&pending);
    if(scan_cancelled())return;
    char path[900];
    BrowserEntry *items=NULL;
    size_t capacity=0;
    const bool root=!strcmp(pending.path,"/");
    DIR *dir=!root && full_path(path,sizeof(path),pending.path)&&sd_directory(path)?opendir(path):NULL;
    if(root) {
        append(&items,&pending.count,&capacity,"Capturas de pantalla",FILE_CAPTURE,true,true,0);
        append(&items,&pending.count,&capacity,"Respaldos de cuentas online",FILE_ONLINE,true,true,0);
        append(&items,&pending.count,&capacity,"CreamCloud SD",FILE_APP,true,true,0);
    } else if(!dir)snprintf(pending.notice,sizeof(pending.notice),"No se pudo abrir esta carpeta.");
    if(dir) {
        struct dirent *item;
        while(!scan_cancelled() && (item=readdir(dir))) {
            char relative[768],absolute[900];
            struct stat info;
            if(!child_path(relative,sizeof(relative),pending.path,item->d_name) || !visible(relative,item->d_name) ||
               !full_path(absolute,sizeof(absolute),relative))continue;
            scan_visit(false);
            if(scan_cancelled())break;
            if(read_stat(absolute,&info)!=0)continue;
            const bool folder=S_ISDIR(info.st_mode);
            if(!folder && !S_ISREG(info.st_mode))continue;
            const unsigned kind=file_kind(relative);
            const uint64_t bytes=folder||info.st_size<0?0:(uint64_t)info.st_size;
            if(!append(&items,&pending.count,&capacity,item->d_name,kind,folder,false,bytes)) {
                snprintf(pending.notice,sizeof(pending.notice),"No hay memoria para listar todos los archivos.");
                break;
            }
            items[pending.count-1].date=(int64_t)info.st_mtime;
        }
        closedir(dir);
    }
    if(items && !scan_cancelled())qsort(items,pending.count,sizeof(*items),sort_entries);
    pending.entries=items;
}

static void *scan(void *unused)
{
    (void)unused;
    OSThread *self=OSGetCurrentThread();
    OSSetThreadAffinity(self,OS_THREAD_ATTRIB_AFFINITY_ANY);
    if(OSGetThreadPriority(self)<25)OSSetThreadPriority(self,25);
    worker_entries=0;
    if(measure){
        /* Give the newly published scanning state a presentation interval
           before the first synchronous FSA request. The scan is still real. */
        OSSleepTicks(OSMillisecondsToTicks(20));
        scan_storage();
    }
    else scan_folder();
    atomic_store_explicit(&done,true,memory_order_release);
    return NULL;
}

static bool start(const char *path,bool refresh_storage,bool load_snapshot)
{
    if(active || !available || !sys_sd_relative(path))return false;
    pending=(BrowserView){.total=view.total,.free=view.free,.cached=view.cached,
        .cache_failed=view.cache_failed,.scanned_at=view.scanned_at};
    memcpy(pending.used,view.used,sizeof(pending.used));
    measure=refresh_storage;
    fetch_snapshot=load_snapshot;
    snprintf(pending.path,sizeof(pending.path),"%s",path);
    if(!measure) {
        snprintf(view.path,sizeof(view.path),"%s",path);
        view.count=0;
    }
    view.notice[0]=0;
    view.scan_result=SD_SCAN_NONE;
    view.scan_items=0;
    view.scan_cancelling=false;
    view.scan_phase=measure?SD_SCAN_CAPACITY:SD_SCAN_IDLE;
    next_progress_poll=0;
    atomic_store_explicit(&work_state,SD_WORK_RUNNING,memory_order_relaxed);
    atomic_store_explicit(&work_phase,view.scan_phase,memory_order_relaxed);
    atomic_store_explicit(&work_entries,0,memory_order_relaxed);
    atomic_store_explicit(&done,false,memory_order_relaxed);
    active=pthread_create(&thread,NULL,scan,NULL)==0;
    view.loading=active;
    view.scanning=active && measure;
    if(!active) {
        view.scan_phase=SD_SCAN_IDLE;
        snprintf(view.notice,sizeof(view.notice),"No se pudo iniciar la lectura de la SD.");
    }
    return active;
}

static void open_root(void)
{
    shortcut_root=false;
    if(view.total && !view.cache_failed)view.cached=true;
    start("/",false,!view.cache_failed);
}

void file_browser_open(const char *mount)
{
    // Validate before queuing a reopen; an invalid mount cannot reuse the
    // last SD's entries or keep a pending navigation alive.
    if(!sys_sd_mounted(mount)){
        file_browser_close();
        view.count=0;view.path[0]=0;
        snprintf(view.notice,sizeof(view.notice),"La tarjeta SD no está disponible.");
        return;
    }
    available=true;
    if(active) {
        reopen=true;
        return;
    }
    snprintf(mount_path,sizeof(mount_path),"fs:" SYS_SD_VOLUME);
    open_root();
}

void file_browser_close(void)
{
    available=false;reopen=false;
    if(active)sd_claim_work(&work_state,SD_WORK_CANCELLED);
}

bool file_browser_cancel_analysis(void)
{
    if(!active || !measure || !sd_claim_work(&work_state,SD_WORK_CANCELLED))return false;
    view.scan_cancelling=true;
    return true;
}

bool file_browser_progress_tick(void)
{
    if(!active || !measure)return false;
    const SdScanPhase phase=(SdScanPhase)atomic_load_explicit(&work_phase,memory_order_acquire);
    const OSTime now=OSGetSystemTime();
    if(phase==view.scan_phase && now<next_progress_poll)return false;
    next_progress_poll=now+OSMillisecondsToTicks(165);
    const unsigned count=atomic_load_explicit(&work_entries,memory_order_relaxed);
    const bool changed=phase!=view.scan_phase || count!=view.scan_items;
    view.scan_phase=phase;
    view.scan_items=count;
    return changed;
}

bool file_browser_tick(void)
{
    if(!active || !atomic_load_explicit(&done,memory_order_acquire))return false;
    pthread_join(thread,NULL);
    active=view.loading=view.scanning=view.scan_cancelling=false;
    view.scan_phase=SD_SCAN_IDLE;
    if(scan_cancelled()) {
        free((void *)pending.entries);
        pending.entries=NULL;
        if(measure) {
            view.scan_result=SD_SCAN_ABORTED;
            snprintf(view.notice,sizeof(view.notice),view.total?
                "Análisis cancelado. Se conserva el anterior.":"Análisis cancelado.");
        }
    } else if(measure) {
        view.total=pending.total;
        view.free=pending.free;
        view.cached=pending.cached;
        view.scanned_at=pending.scanned_at;
        view.cache_failed=pending.cache_failed;
        view.scan_result=pending.scan_result;
        memcpy(view.used,pending.used,sizeof(view.used));
        snprintf(view.notice,sizeof(view.notice),"%s",pending.notice);
    } else {
        free(entries);
        view=pending;
        entries=(BrowserEntry *)view.entries;
    }
    if(reopen) {
        reopen=false;
        open_root();
    }
    return true;
}

void file_browser_shutdown(void)
{
    file_browser_close();
    if(active) {
        pthread_join(thread,NULL);
        free((void *)pending.entries);
    }
    free(entries);
}

static bool entry_path(size_t index, char out[768])
{
    if (!available || active || !sys_sd_relative(view.path) || index >= view.count) return false;
    const BrowserEntry *entry = &view.entries[index];
    if (entry->shortcut) {
        if(strcmp(view.path,"/") || (entry->kind!=FILE_APP&&entry->kind!=FILE_ONLINE&&entry->kind!=FILE_CAPTURE))return false;
        snprintf(out,768,"%s",shortcut_path(entry->kind));
        return true;
    }
    return child_path(out,768,view.path,entry->name);
}

static bool listed_path(size_t index, char *path, size_t capacity)
{
    char relative[768];
    return entry_path(index,relative) && full_path(path,capacity,relative);
}
static bool listed_parent(void)
{
    char folder[900];
    return full_path(folder,sizeof(folder),view.path)&&sd_directory(folder);
}
bool file_browser_get_path(size_t index, char *path, size_t capacity)
{
    struct stat st;
    return listed_path(index,path,capacity)&&listed_parent()&&read_stat(path,&st)==0&&S_ISREG(st.st_mode);
}

bool file_browser_enter(size_t index)
{
    char relative[768];
    if (!entry_path(index,relative) || !view.entries[index].folder) return false;
    if (view.entries[index].shortcut) shortcut_root = true;
    return start(relative,false,false);
}

bool file_browser_up(void)
{
    if (!available || active || !sys_sd_relative(view.path) || !strcmp(view.path,"/")) return false;
    char parent[768];
    strcpy(parent,view.path);
    if (shortcut_root && (!strcmp(parent,CAPTURE_DIR) || !strcmp(parent,ONLINE_DIR) || !strcmp(parent,CREAM_SD_DIR))) {
        shortcut_root = false;
        strcpy(parent,"/");
    } else {
        char *slash = strrchr(parent,'/');
        if (slash == parent) slash[1] = 0;
        else *slash = 0;
    }
    return start(parent,false,false);
}

void file_browser_refresh(void)
{
    char current[768];
    snprintf(current,sizeof(current),"%s",view.path[0]?view.path:"/");
    start(current,false,false);
}

bool file_browser_analyze(void)
{
    return start(view.path[0]?view.path:"/",true,false);
}

uint64_t file_browser_entry_size(const BrowserEntry *entry)
{
    if(!entry || entry->kind>=FILE_KIND_COUNT)return 0;
    if(entry->shortcut) {
        if(entry->kind==FILE_APP)
            return view.used[FILE_MULTIMEDIA]+view.used[FILE_RECEIVED]+view.used[FILE_BACKUP];
        return view.used[entry->kind];
    }
    if(entry->folder && entry->kind>FILE_EXTERNAL && entry->kind<FILE_APP) {
        char relative[768];
        if(child_path(relative,sizeof(relative),view.path,entry->name) &&
           !strcasecmp(relative,categories[entry->kind]))return view.used[entry->kind];
    }
    return entry->size;
}

bool file_browser_delete(size_t index)
{
    char relative[768], path[900];
    struct stat st;
    if (!entry_path(index,relative) || !view.entries[index].removable ||
        !full_path(path,sizeof(path),relative) || !listed_parent() || read_stat(path,&st) != 0 || !S_ISREG(st.st_mode) ||
        send_queue_uses_file(path)) return false;
    home_menu_protect();
    if (remove(path) != 0) return false;
    if (file_kind(relative) == FILE_MULTIMEDIA) {
        char receipt[900];
        int n = snprintf(receipt,sizeof(receipt),"%s" CREAM_MEDIA_DIR "/.receipts/%s",
                         mount_path,strrchr(relative,'/')+1);
        if (n >= 0 && (size_t)n < sizeof(receipt)) remove(receipt);
        media_invalidate_inbox();
    }
    drive_invalidate_received();
    if(view.total && !view.cache_failed)view.cached=true;
    file_browser_refresh();
    return true;
}

void file_browser_size(char *out, size_t capacity, uint64_t bytes)
{
    cream_display_bytes(out, capacity, bytes);
}

/* A local Online identity backup is private; never hand its ZIP or contents
 * to Gallery or drive restore/upload targets. Ordinary media uses Gallery. */
bool file_browser_open_media(size_t index)
{
    if(!available||active||index>=view.count||!listed_parent())return false;
    const BrowserEntry *picked=&view.entries[index];
    if(picked->folder||picked->kind==FILE_ONLINE||
       (!media_playable(picked->name)&&strncmp(media_mime(picked->name),"image/",6)))return false;
    /* Snapshot the already enumerated folder in its displayed order. No
       recursive traversal, private Online files, or repeated per-item stat. */
    size_t candidates=0;
    for(size_t i=0;i<view.count;++i){
        const BrowserEntry *entry=&view.entries[i];
        if(!entry->folder&&entry->kind!=FILE_ONLINE&&
           (media_playable(entry->name)||!strncmp(media_mime(entry->name),"image/",6)))++candidates;
    }
    if(!candidates||candidates>SIZE_MAX/sizeof(MediaItem))return false;
    MediaItem *items=calloc(candidates,sizeof(*items));
    if(!items)return false;
    size_t count=0,selected=SIZE_MAX;
    for(size_t i=0;i<view.count;++i){
        const BrowserEntry *entry=&view.entries[i];
        if(entry->folder||entry->kind==FILE_ONLINE||
           (!media_playable(entry->name)&&strncmp(media_mime(entry->name),"image/",6)))continue;
        MediaItem *item=&items[count];
        if(strlen(entry->name)>=sizeof(item->name)||!listed_path(i,item->path,sizeof(item->path)))continue;
        snprintf(item->name,sizeof(item->name),"%s",entry->name);
        item->bytes=entry->size;item->date=entry->date;
        snprintf(item->origin,sizeof(item->origin),"%s","SD");
        if(i==index)selected=count;
        ++count;
    }
    /* Confirm the selected file still exists without following a changed
       symlink/shortcut. A stale listing is not authorization to open it. */
    struct stat actual;
    if(selected==SIZE_MAX||read_stat(items[selected].path,&actual)!=0||!S_ISREG(actual.st_mode)){
        free(items);return false;
    }
    items[selected].bytes=actual.st_size>0?(uint64_t)actual.st_size:0;
    items[selected].date=actual.st_mtime;
    if(media_open_folder(items,count,selected))return true;
    free(items);return false;
}

bool file_browser_entry_openable(const BrowserEntry *entry)
{
    if(!entry)return false;
    if(entry->folder)return true;
    if(entry->kind==FILE_ONLINE)return false;
    const char *mime=media_mime(entry->name);
    return media_playable(entry->name)||!strncmp(mime,"image/",6)||!strcmp(mime,"application/zip");
}
