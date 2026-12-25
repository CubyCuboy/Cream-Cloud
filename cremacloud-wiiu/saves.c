#include "home_menu.h"
#include "cream_paths.h"
#include "saves.h"
#include "cache_sweep.h"
#include "cover_residency.h"
#include "cover_disk_policy.h"
#include "cloud_mii.h"
#include "favorite_account.h"

#include <coreinit/thread.h>
#include <coreinit/filesystem.h>
#include <coreinit/mcp.h>
#include <nn/acp/client.h>
#include <nn/acp/save.h>
#include <nn/acp/title.h>
#include <nn/pdm/pdm_c.h>
#include <png.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <strings.h>
#include <dirent.h>
#include <errno.h>
#include <sys/stat.h>
#include <zlib.h>
#include <coreinit/time.h>

extern uint32_t act_init(void) asm("Initialize__Q2_2nn3actFv");
extern uint32_t act_finish(void) asm("Finalize__Q2_2nn3actFv");
extern bool act_occupied(uint8_t slot) asm("IsSlotOccupied__Q2_2nn3actFUc");
extern uint32_t act_id(uint8_t slot) asm("GetPersistentIdEx__Q2_2nn3actFUc");
extern uint32_t act_name(uint16_t *name, uint8_t slot) asm("GetMiiNameEx__Q2_2nn3actFPwUc");
extern uint32_t act_image(size_t *size, void *data, size_t capacity, int type, uint8_t slot)
    asm("GetMiiImageEx__Q2_2nn3actFPUiPvUi15ACTMiiImageTypeUc");

typedef struct __attribute__((packed)) {
    uint64_t title; uint32_t minutes; uint16_t sessions, first, last, unknown;
} PlayStats;
extern uint32_t play_stats(PlayStats *, uint32_t, uint64_t)
    asm("GetPlayStatsOfTitleId__Q2_2nn3pdmFPQ3_2nn3pdm9PlayStatsiUL");
extern bool act_network(uint8_t slot) asm("IsNetworkAccountEx__Q2_2nn3actFUc");

enum { MAX_TITLES = 4096, MAX_SAVE_DIRS = 128, ICON_MAX = 256, CACHE_SIZE = CC_COVER_SLOTS };
typedef struct { uint64_t id; ACPDeviceType device; char name[256], full_name[256]; bool pinned; } SaveTitle;
static SaveTitle titles[MAX_TITLES * 2];
static uint64_t ids[MAX_TITLES] __attribute__((aligned(64)));
static uint16_t filter_account;
static unsigned filter_location,filter_date;
static bool account_scan_dates,date_scan_cached;
/* Real root-directory modification dates, not inferred dates of individual
   files. Index by title and account (12 plus shared/unknown). */
static uint16_t modified_year[MAX_TITLES*2][13];
static bool account_scan_active, account_scan_cached;
static pthread_t account_scan_thread;
static atomic_bool account_scan_done;
static uint16_t account_matches[MAX_TITLES * 2];
static ACPMetaXml metadata __attribute__((aligned(64)));
static ACPSaveDirInfo dirs[MAX_SAVE_DIRS] __attribute__((aligned(64)));
static uint8_t image_data[320 * 1024] /* RGBA 256x256 plus TGA/PNG headers */ __attribute__((aligned(64)));
static uint32_t mii_pixels[ICON_MAX * ICON_MAX];
static FSClient fs;
static FSCmdBlock command, account_command;
static bool fs_open, accounts_open, pdm_open, opened, failed;
static pthread_t loader;
static atomic_bool loader_done;
static bool loading_catalog, loading_profile;
static size_t selected_title;
static struct {
    uint32_t id;
    uint8_t slot;
    char name[64];
    bool image_checked, has_image;
    OSTime last_image_check;
    uint32_t pixels[SAVE_ICON * SAVE_ICON];
} accounts[12];
static size_t title_count, profile_count;
typedef struct { uint64_t id; unsigned visits, recent; bool favorite,pinned; } GamePreference;
static GamePreference preferences[MAX_TITLES * 2];
static size_t preference_count;
static unsigned visit_sequence, game_order;
static bool favorites_only;
static char preference_path[256], cache_path[256],favorite_account_path[256];
static uint32_t favorite_account;
static uint32_t catalog_key;
static bool names_changed, saved_query_checked;
static unsigned suggest_revision,suggest_names_revision;
static pthread_mutex_t disk_cache_lock = PTHREAD_MUTEX_INITIALIZER;

typedef struct {
    uint32_t magic, fingerprint;
    char name[96];
} ImageHeader;

static bool cache_file(char out[320], const char *name)
{
    if (!*cache_path) return false;
    int length = snprintf(out,320,"%s/%s",cache_path,name);
    return length >= 0 && length < 320;
}

static bool read_picture(const char *path, const uint32_t *fingerprint, uint32_t *pixels, char *name)
{
    FILE *file = fopen(path,"rb");
    if (!file) return false;
    ImageHeader header;
    const size_t pixels_count = SAVE_ICON*SAVE_ICON;
    bool ok = fread(&header,sizeof(header),1,file) == 1 && header.magic == 0x43434931 &&
        (!fingerprint || header.fingerprint == *fingerprint) &&
        fread(pixels,sizeof(*pixels),pixels_count,file) == pixels_count &&
        fgetc(file) == EOF && !ferror(file);
    if (ok && name && memchr(header.name,0,sizeof(header.name)) && strlen(header.name)<95)
        snprintf(name,256,"%.95s",header.name);
    fclose(file);
    return ok;
}

static bool cache_commit(FILE *file, const char *temp, const char *path, bool ok)
{
    if (fclose(file) != 0) ok = false;
    if (ok && rename(temp,path) == 0) return true;
    if (ok) {
        char previous[340];
        int length = snprintf(previous,sizeof(previous),"%s.previous",path);
        if (length >= 0 && (size_t)length < sizeof(previous) && rename(path,previous) == 0) {
            if (rename(temp,path) == 0) {
                remove(previous);
                return true;
            }
            rename(previous,path);
        }
    }
    remove(temp);
    return false;
}

static bool write_picture(const char *path, uint32_t fingerprint, const char *name, const uint32_t *pixels)
{
    char temp[330];
    snprintf(temp,sizeof(temp),"%s.tmp",path);
    FILE *file = fopen(temp,"wb");
    if (!file) return false;
    ImageHeader header = {.magic=0x43434931,.fingerprint=fingerprint};
    snprintf(header.name,sizeof(header.name),"%.95s",name);
    bool ok = fwrite(&header,sizeof(header),1,file) == 1 &&
        fwrite(pixels,sizeof(*pixels),SAVE_ICON*SAVE_ICON,file) == SAVE_ICON*SAVE_ICON;
    return cache_commit(file,temp,path,ok);
}

bool saves_cache_writable(void) { return *cache_path != 0; }


static bool cache_directory(const char *path)
{
    struct stat info;
    return mkdir(path,0777) == 0 ||
        (errno == EEXIST && stat(path,&info) == 0 && S_ISDIR(info.st_mode));
}

static bool parse_game_preference(const char *line,GamePreference *out)
{
    char *end;
    uint64_t id=strtoull(line,&end,16);
    unsigned visits,recent,favorite,pinned=0;
    if(!id || end==line || sscanf(end,"%u %u %u %u",&visits,&recent,&favorite,&pinned)<3)return false;
    *out=(GamePreference){id,visits,recent,favorite!=0,pinned!=0};
    return true;
}

void saves_catalog_preferences(const char *mount)
{
    if (!mount) return;
    static const char *folders[] = {"wiiu","wiiu/apps",CREAM_APP_DIR+1, CREAM_CONFIG_DIR+1, CREAM_CONFIG_DIR "/cache"+1};
    for (size_t i = 0; i < sizeof(folders)/sizeof(folders[0]); ++i) {
        int length = snprintf(cache_path,sizeof(cache_path),"%s/%s",mount,folders[i]);
        if (length < 0 || (size_t)length >= sizeof(cache_path) || !cache_directory(cache_path)) {
            cache_path[0] = 0;
            break;
        }
    }
    favorite_account=0;
    int favorite_len=snprintf(favorite_account_path,sizeof(favorite_account_path),"%s" CREAM_CONFIG_DIR "/cuenta-favorita.txt",mount);
    if(favorite_len<0 || (size_t)favorite_len>=sizeof(favorite_account_path))favorite_account_path[0]=0;
    if(*favorite_account_path){
        FILE *favorite_file=fopen(favorite_account_path,"rb");
        if(!favorite_file && errno==ENOENT){
            char previous[280];snprintf(previous,sizeof(previous),"%s.previous",favorite_account_path);
            favorite_file=fopen(previous,"rb");
        }
        if(favorite_file){
            char serialized[11]={0};
            if(fread(serialized,1,sizeof(serialized)-1,favorite_file)==9 && feof(favorite_file))
                (void)favorite_account_parse(serialized,&favorite_account);
            fclose(favorite_file);
        }
    }
    snprintf(preference_path,sizeof(preference_path),"%s" CREAM_CONFIG_DIR "/juegos.txt",mount);
    FILE *file = fopen(preference_path,"r");
    if (!file) {
        char previous[280];
        snprintf(previous,sizeof(previous),"%s.previous",preference_path);
        file = fopen(previous,"r");
    }
    if (!file) return;
    char line[128];
    while (preference_count < sizeof(preferences)/sizeof(preferences[0]) && fgets(line,sizeof(line),file)) {
        GamePreference preference;
        if(!parse_game_preference(line,&preference))continue;
        preferences[preference_count++]=preference;
        if(preference.recent>visit_sequence)visit_sequence=preference.recent;
    }
    fclose(file);
}

static GamePreference *game_preference(uint64_t id, bool create)
{
    for (size_t i = 0; i < preference_count; ++i)
        if (preferences[i].id == id) return &preferences[i];
    if (!create || preference_count == sizeof(preferences)/sizeof(preferences[0])) return NULL;
    GamePreference *entry = &preferences[preference_count++];
    *entry = (GamePreference){.id=id};
    return entry;
}

static bool write_game_preferences(void)
{
    if (!*preference_path) return false;
    char temporary[280];
    snprintf(temporary,sizeof(temporary),"%s.part",preference_path);
    FILE *file = fopen(temporary,"w");
    if (!file) return false;
    bool ok = true;
    for (size_t i = 0; i < preference_count && ok; ++i) {
        const GamePreference *entry = &preferences[i];
        ok=fprintf(file,"%016llx %u %u %u %u\n",(unsigned long long)entry->id,entry->visits,
                   entry->recent,(unsigned)entry->favorite,(unsigned)entry->pinned)>0;
    }
    return cache_commit(file,temporary,preference_path,ok);
}

static size_t matches[MAX_TITLES * 2], match_count, filter_cursor;
static char filter[CC_SEARCH_TITLE_CAP], filter_words[CC_SEARCH_TITLE_CAP];
static const char *terms[CC_SEARCH_TITLE_CAP/2];
static size_t term_count;
static SaveItem profiles[MAX_SAVE_DIRS];
static uint32_t profile_ids[MAX_SAVE_DIRS];
static CcCoverKey cover_keys[CACHE_SIZE];
static uint64_t cover_clock;
static CcDiskCovers cover_disk;
static struct { bool icon_ready; OSTime retry_after; SaveItem item; uint32_t grid[SAVE_GRID_COVER*SAVE_GRID_COVER]; } cache[CACHE_SIZE];
static void invalidate_game_covers(void)
{
    /* Invalidate all keys without clearing >3 MiB of discarded pixel bytes
     * in the render loop; each reused slot reinitializes its metadata. */
    memset(cover_keys,0,sizeof(cover_keys));
    cover_clock=0;cover_disk.scanned=false;
}
static struct {
    pthread_t thread;
    atomic_bool done;
    bool active, found;
    size_t index;
    uint64_t id;
    ACPDeviceType device;
    bool needs_name, name_only, account_only;
    size_t account_index;
    char name[256];
    size_t name_count;
    char names[8][256], full_names[8][256];
    ACPMetaXml meta __attribute__((aligned(64)));
    uint8_t data[ICON_MAX * ICON_MAX * 4 + 4096] __attribute__((aligned(64)));
    uint32_t original[ICON_MAX * ICON_MAX];
    uint32_t pixels[SAVE_ICON * SAVE_ICON], grid[SAVE_GRID_COVER*SAVE_GRID_COVER];
    bool opaque;
} icon_job;
static void prepare_cover_rasters(void)
{
    /* Called only on the low-priority decode worker, even on disk hits. */
    icon_job.opaque=true;
    for(unsigned i=0;i<SAVE_ICON*SAVE_ICON;++i)if((icon_job.pixels[i]&255)!=255){icon_job.opaque=false;break;}
    for(unsigned y=0;y<SAVE_GRID_COVER;++y)for(unsigned x=0;x<SAVE_GRID_COVER;++x){
        uint32_t c=icon_job.pixels[(y*SAVE_ICON/SAVE_GRID_COVER)*SAVE_ICON+x*SAVE_ICON/SAVE_GRID_COVER];
        icon_job.grid[y*SAVE_GRID_COVER+x]=(c&255)>=80?(c|255):0;
    }
}

static int compare_saved_title(const void *a, const void *b)
{
    const SaveTitle *x = a, *y = b;
    if (x->id != y->id) return x->id < y->id ? -1 : 1;
    return (x->device > y->device) - (x->device < y->device);
}

static void restore_catalog_names(void)
{
    char path[320];
    if (!cache_file(path,"catalog-v2.bin")) return;
    FILE *file = fopen(path,"rb");
    if (!file) return;
    uint32_t count;
    if (fread(&count,sizeof(count),1,file) == 1 && count <= MAX_TITLES*2) {
        SaveTitle *records = count ? malloc(count*sizeof(*records)) : NULL;
        if (records && fread(records,sizeof(*records),count,file) == count) {
            qsort(records,count,sizeof(*records),compare_saved_title);
            for (size_t i = 0; i < title_count; ++i) {
                const SaveTitle *record = bsearch(&titles[i],records,count,sizeof(*records),compare_saved_title);
                if (record) {
                    snprintf(titles[i].name,sizeof(titles[i].name),"%.255s",record->name);
                    snprintf(titles[i].full_name,sizeof(titles[i].full_name),"%.255s",record->full_name);
                }
            }
        }
        free(records);
    }
    fclose(file);
}

static void store_catalog_names(void)
{
    char path[320], temp[330];
    if (!names_changed || !cache_file(path,"catalog-v2.bin")) return;
    snprintf(temp,sizeof(temp),"%s.tmp",path);
    FILE *file = fopen(temp,"wb");
    if (!file) return;
    uint32_t count = (uint32_t)title_count;
    bool ok = fwrite(&count,sizeof(count),1,file) == 1 &&
              fwrite(titles,sizeof(titles[0]),count,file) == count;
    if (cache_commit(file,temp,path,ok)) names_changed = false;
}

static uint32_t pixel(uint8_t r, uint8_t g, uint8_t b, uint8_t a)
{
    return ((uint32_t)r << 24) | ((uint32_t)g << 16) | ((uint32_t)b << 8) | a;
}

static uint32_t blend_channel(uint32_t a, uint32_t b, unsigned weight)
{
    uint32_t rb = (((a & 0x00ff00ffu) * (256 - weight) + (b & 0x00ff00ffu) * weight) >> 8) & 0x00ff00ffu;
    uint32_t ga = (((a >> 8 & 0x00ff00ffu) * (256 - weight) +
                    (b >> 8 & 0x00ff00ffu) * weight) >> 8) & 0x00ff00ffu;
    return rb | ga << 8;
}

static void resize_icon(const uint32_t *source, unsigned width, unsigned height, uint32_t *out)
{
    for (unsigned y = 0; y < SAVE_ICON; ++y) {
        unsigned fy = y * (height - 1) * 256 / (SAVE_ICON - 1);
        unsigned sy = fy >> 8, ny = sy + (sy + 1 < height);
        for (unsigned x = 0; x < SAVE_ICON; ++x) {
            unsigned fx = x * (width - 1) * 256 / (SAVE_ICON - 1);
            unsigned sx = fx >> 8, nx = sx + (sx + 1 < width);
            uint32_t a = blend_channel(source[sy * width + sx], source[sy * width + nx], fx & 255);
            uint32_t b = blend_channel(source[ny * width + sx], source[ny * width + nx], fx & 255);
            out[y * SAVE_ICON + x] = blend_channel(a, b, fy & 255);
        }
    }
}

static bool decode_tga_pixels(const uint8_t *data, int size, uint32_t *original,unsigned *w,unsigned *h)
{
    if (size < 18 || data[1] || (data[2] != 2 && data[2] != 10)) return false;
    const bool rle = data[2] == 10;
    unsigned width = data[12] | data[13] << 8, height = data[14] | data[15] << 8;
    unsigned bytes = data[16] / 8, offset = 18 + data[0];
    if (!width || width > ICON_MAX || !height || height > ICON_MAX ||
        (bytes != 3 && bytes != 4) || offset > (unsigned)size) return false;

    for (unsigned i = 0, pixels = width * height; i < pixels;) {
        unsigned count = pixels - i;
        bool repeated = false;
        if (rle) {
            if (offset >= (unsigned)size) return false;
            unsigned code = data[offset++];
            count = (code & 127) + 1;
            repeated = (code & 128) != 0;
        }
        if (count > pixels - i || offset + (repeated ? 1 : count) * bytes > (unsigned)size) return false;
        for (unsigned k = 0; k < count; ++k, ++i) {
            unsigned y = i / width, x = i % width;
            if (!(data[17] & 0x20)) y = height - 1 - y;
            if (data[17] & 0x10) x = width - 1 - x;
            const uint8_t *bgr = data + offset + (repeated ? 0 : k) * bytes;
            original[y * width + x] = pixel(bgr[2], bgr[1], bgr[0],
                bytes == 4 && (data[17] & 15) ? bgr[3] : 255);
        }
        offset += (repeated ? 1 : count) * bytes;
    }
    *w=width;*h=height;
    return true;
}
static bool decode_tga(const uint8_t *data,int size,uint32_t *original,uint32_t *pixels_out)
{
    unsigned width,height;
    if(!decode_tga_pixels(data,size,original,&width,&height))return false;
    resize_icon(original,width,height,pixels_out);
    return true;
}

static int read_icon_file(const char *path, FSCmdBlock *cmd, uint8_t *data, size_t capacity)
{
    if (!fs_open) return -1;
    FSFileHandle file;
    if (FSOpenFile(&fs, cmd, path, "r", &file, FS_ERROR_FLAG_ALL) < 0) return -1;
    int size = FSReadFile(&fs, cmd, data, 1, capacity, file, 0, FS_ERROR_FLAG_ALL);
    FSCloseFile(&fs, cmd, file, FS_ERROR_FLAG_ALL);
    return size;
}

static bool tga_icon(const char *path)
{
    int size = read_icon_file(path, &command, icon_job.data, sizeof(icon_job.data));
    return decode_tga(icon_job.data, size, icon_job.original, icon_job.pixels);
}

static void read_title_name(uint64_t id, ACPDeviceType device, ACPMetaXml *meta, char out[256])
{
    const char *location = device == ACP_DEVICE_TYPE_USB ? "USB" : "Consola";
    memset(meta, 0, sizeof(*meta));
    if (ACPGetTitleSaveMetaXml(id, meta, device) == ACP_RESULT_SUCCESS ||
        ACPGetTitleMetaXml(id, meta) == ACP_RESULT_SUCCESS) {
        const char *name = meta->shortname_es[0] ? meta->shortname_es :
                           meta->shortname_en[0] ? meta->shortname_en : meta->longname_ja;
        if (name[0]) {
            snprintf(out, 256, "%.235s · %s", name, location);
            return;
        }
    }
    snprintf(out, 256, "%016llX · %s", (unsigned long long)id, location);
}

static void *load_icon(void *unused)
{
    (void)unused;
    OSThread *background_thread=OSGetCurrentThread();
    OSSetThreadAffinity(background_thread,OS_THREAD_ATTRIB_AFFINITY_ANY);
    /* Bulk I/O and packing must not preempt audio or the interactive UI. */
    if(OSGetThreadPriority(background_thread)<23)OSSetThreadPriority(background_thread,23);
    if (icon_job.name_only) {
        for (size_t i = 0; i < icon_job.name_count; ++i) {
            const SaveTitle *title = &titles[icon_job.index + i];
            read_title_name(title->id, title->device, &icon_job.meta, icon_job.names[i]);
            const ACPMetaXml *meta = &icon_job.meta;
            const char *full = meta->longname_es[0] ? meta->longname_es :
                               meta->longname_en[0] ? meta->longname_en : icon_job.names[i];
            snprintf(icon_job.full_names[i],256,"%.255s",full);
        }
        atomic_store(&icon_job.done, true);
        return NULL;
    }
    icon_job.name[0] = 0;
    char cache_name[40], cached[320];
    snprintf(cache_name,sizeof(cache_name),"game-%016llx-%u.bin",(unsigned long long)icon_job.id,(unsigned)icon_job.device);
    bool disk = cache_file(cached,cache_name);
    pthread_mutex_lock(&disk_cache_lock);
    icon_job.found = disk && read_picture(cached,NULL,icon_job.pixels,icon_job.needs_name ? icon_job.name : NULL);
    if(icon_job.found)cc_disk_hit(&cover_disk,cache_name);
    pthread_mutex_unlock(&disk_cache_lock);
    if (icon_job.needs_name && !icon_job.name[0])
        read_title_name(icon_job.id,icon_job.device,&icon_job.meta,icon_job.name);
    if (icon_job.found) {
        prepare_cover_rasters();atomic_store(&icon_job.done,true);
        return NULL;
    }
    const char *volume = icon_job.device == ACP_DEVICE_TYPE_USB ? "storage_usb01" : "storage_mlc01";
    unsigned high = (unsigned)(icon_job.id >> 32), low = (unsigned)icon_job.id;
    char path[160];
    snprintf(path, sizeof(path), "/vol/%s/usr/title/%08x/%08x/meta/iconTex.tga", volume, high, low);
    icon_job.found = tga_icon(path);
    if (!icon_job.found) {
        snprintf(path, sizeof(path), "/vol/%s/usr/save/%08x/%08x/meta/iconTex.tga", volume, high, low);
        icon_job.found = tga_icon(path);
    }
    if (!icon_job.found) {
        char dir[128] = {0};
        if (ACPGetTitleMetaDirByDevice(icon_job.id, dir, sizeof(dir), icon_job.device) == ACP_RESULT_SUCCESS && dir[0]) {
            snprintf(path, sizeof(path), "%.127s/iconTex.tga", dir);
            icon_job.found = tga_icon(path);
        }
    }
    if(disk && icon_job.found){
        pthread_mutex_lock(&disk_cache_lock);
        if(cc_disk_admit(&cover_disk,cache_path,cache_name,sizeof(ImageHeader)+sizeof(icon_job.pixels)) &&
           !write_picture(cached,0,icon_job.needs_name?icon_job.name:titles[icon_job.index].name,icon_job.pixels))
            cover_disk.scanned=false;
        pthread_mutex_unlock(&disk_cache_lock);
    }
    if(icon_job.found)prepare_cover_rasters();
    atomic_store(&icon_job.done, true);
    return NULL;
}

bool saves_thumbnails_loading(void) { return icon_job.active; }

bool saves_poll_icons(void)
{
    if (!icon_job.active || !atomic_load(&icon_job.done)) return false;
    pthread_join(icon_job.thread, NULL);
    icon_job.active = false;
    if (icon_job.account_only) {
        accounts[icon_job.account_index].image_checked = true;
        accounts[icon_job.account_index].has_image = icon_job.found;
        return true;
    }
    if (icon_job.name_only) {
        names_changed = true;
        ++suggest_names_revision;
        for (size_t i = 0; i < icon_job.name_count; ++i) {
            SaveTitle *title = &titles[icon_job.index + i];
            if (!title->name[0]) memcpy(title->name, icon_job.names[i], sizeof(title->name));
            memcpy(title->full_name,icon_job.full_names[i],sizeof(title->full_name));
        }
        return true;
    }
    SaveTitle *title = &titles[icon_job.index];
    if (icon_job.needs_name && !title->name[0]){
        memcpy(title->name, icon_job.name, sizeof(title->name));
        ++suggest_names_revision;
    }
    const size_t i=cc_cover_find(cover_keys,CACHE_SIZE,icon_job.id,(unsigned)icon_job.device);
    if(i<CACHE_SIZE){
        cache[i].icon_ready = true;
        cache[i].item.pending_icon = false;
        cache[i].item.has_icon = icon_job.found;
        if(icon_job.found){
            memcpy(cache[i].item.pixels,icon_job.pixels,sizeof(icon_job.pixels));
            memcpy(cache[i].grid,icon_job.grid,sizeof(icon_job.grid));
            cache[i].item.grid_pixels=cache[i].grid;cache[i].item.cover_opaque=icon_job.opaque;
        }
        snprintf(cache[i].item.name, sizeof(cache[i].item.name), "%s", title->name);
    }
    return true;
}

static bool start_title_job(size_t index, bool name_only)
{
    if (icon_job.active) return false;
    icon_job.account_only = false;
    icon_job.index = index;
    icon_job.id = titles[index].id;
    icon_job.device = titles[index].device;
    icon_job.needs_name = !titles[index].name[0];
    icon_job.name_only = name_only;
    icon_job.name_count = title_count - index;
    if (icon_job.name_count > 8) icon_job.name_count = 8;
    atomic_store(&icon_job.done, false);
    home_menu_protect();
    icon_job.active = pthread_create(&icon_job.thread, NULL, load_icon, NULL) == 0;
    return icon_job.active;
}

static void request_icon(size_t slot, size_t index)
{
    if(icon_job.active || cache[slot].icon_ready ||
       (cache[slot].retry_after && OSGetSystemTime()<cache[slot].retry_after))return;
    if(!start_title_job(index,false)){
        /* Never fall back to synchronous ACP or filesystem I/O from paint. */
        cache[slot].retry_after=OSGetSystemTime()+OSMillisecondsToTicks(750);
        cache[slot].item.pending_icon=false;
    } else {cache[slot].retry_after=0;cache[slot].item.pending_icon=true;}
}

static bool decode_account_raster(int bytes,unsigned *width,unsigned *height)
{
    if (decode_tga_pixels(image_data,bytes,mii_pixels,width,height)) return true;
    if (bytes <= 0) return false;
    png_image image = {.version = PNG_IMAGE_VERSION};
    bool decoded = png_image_begin_read_from_memory(&image, image_data, (size_t)bytes);
    image.format = PNG_FORMAT_RGBA;
    decoded = decoded && image.width && image.height && image.width <= ICON_MAX &&
              image.height <= ICON_MAX && png_image_finish_read(&image, NULL, mii_pixels, 0, NULL);
    if(decoded){*width=image.width;*height=image.height;}
    png_image_free(&image);
    return decoded;
}

static bool decode_account_image(int bytes, uint32_t *out)
{
    unsigned width,height;
    if(!decode_account_raster(bytes,&width,&height))return false;
    resize_icon(mii_pixels,width,height,out);
    return true;
}

static bool mii_from_source(size_t user, const char *cached, int bytes)
{
    if (bytes <= 0 || (size_t)bytes > sizeof(image_data)) return false;
    uint32_t fingerprint = crc32(0,image_data,(uInt)bytes);
    if (cached && read_picture(cached,&fingerprint,accounts[user].pixels,NULL)) return true;
    if (!decode_account_image(bytes,accounts[user].pixels)) return false;
    if (cached) write_picture(cached,fingerprint,accounts[user].name,accounts[user].pixels);
    return true;
}

static bool mii_icon(size_t user)
{
    char path[128], name[32], cached[320];
    snprintf(name,sizeof(name),"mii-%08x.bin",(unsigned)accounts[user].id);
    const char *destination = cache_file(cached,name) ? cached : NULL;
    bool found = false;
    pthread_mutex_lock(&disk_cache_lock);
    for (int type = 0; type <= 1 && !found; ++type) {
        size_t bytes = 0;
        if (act_image(&bytes,image_data,sizeof(image_data),type,accounts[user].slot) == 0 &&
            bytes <= sizeof(image_data))
            found = mii_from_source(user,destination,(int)bytes);
    }
    if (!found) {
        snprintf(path,sizeof(path),"/vol/storage_mlc01/usr/save/system/act/%08x/miiimg00.dat",(unsigned)accounts[user].id);
        int bytes = read_icon_file(path,&account_command,image_data,sizeof(image_data));
        found = mii_from_source(user,destination,bytes) ||
            (destination && read_picture(destination,NULL,accounts[user].pixels,NULL));
    }
    pthread_mutex_unlock(&disk_cache_lock);
    accounts[user].last_image_check = OSGetSystemTime();
    return found;
}

static void cloud_avatar_source(int bytes,CloudMiiRaster *out,unsigned *best,const uint8_t *legacy)
{
    unsigned width,height;
    if(bytes<=0||(size_t)bytes>sizeof(image_data)||
       !decode_account_raster(bytes,&width,&height)||width*height<=*best)return;
    /* ACT/TGA pixels are in native Wii U RGBA byte order; PNG decodes RGBA. */
    CloudMiiRaster *candidate=malloc(sizeof(*candidate));
    if(!candidate)return;
    if(cloud_mii_make_square((const uint8_t *)mii_pixels,width,height,candidate)&&
       (!legacy||cloud_mii_source_matches((const uint8_t *)mii_pixels,width,height,candidate,legacy))){
        out->side=candidate->side;
        memcpy(out->rgba,candidate->rgba,(size_t)out->side*out->side*4);
        *best=width*height;
    }
    free(candidate);
}

bool saves_cloud_avatar_for_preview(uint32_t id,CloudMiiRaster *out,const uint8_t *legacy)
{
    if(!id||!out||!accounts_open||loading_catalog)return false;
    out->side=0;
    unsigned best=0;
    pthread_mutex_lock(&disk_cache_lock);
    for(uint8_t slot=1;slot<=12;++slot) {
        if(!act_occupied(slot)||act_id(slot)!=id)continue;
        for(int type=0;type<=1;++type) {
            size_t bytes=0;
            if(act_image(&bytes,image_data,sizeof(image_data),type,slot)==0 &&
               bytes>0&&bytes<=sizeof(image_data)&&act_id(slot)==id)
                cloud_avatar_source((int)bytes,out,&best,legacy);
        }
        break;
    }
    char path[128];
    snprintf(path,sizeof(path),"/vol/storage_mlc01/usr/save/system/act/%08x/miiimg00.dat",(unsigned)id);
    const int bytes=read_icon_file(path,&account_command,image_data,sizeof(image_data));
    cloud_avatar_source(bytes,out,&best,legacy);
    pthread_mutex_unlock(&disk_cache_lock);
    return best!=0&&out->side!=0;
}

bool saves_cloud_avatar(uint32_t id,CloudMiiRaster *out)
{
    return saves_cloud_avatar_for_preview(id,out,NULL);
}

static void *load_account_picture(void *unused)
{
    (void)unused;
    icon_job.found = mii_icon(icon_job.account_index);
    atomic_store(&icon_job.done,true);
    return NULL;
}

static void mii_name(char *out, const uint16_t *name)
{
    for (size_t i = 0; i < 11 && name[i]; ++i) {
        unsigned c = name[i];
        if (c >= 0xd800 && c <= 0xdbff && i + 1 < 11 &&
            name[i + 1] >= 0xdc00 && name[i + 1] <= 0xdfff)
            c = 0x10000 + ((c - 0xd800) << 10) + (name[++i] - 0xdc00);
        else if (c >= 0xd800 && c <= 0xdfff)
            c = 0xfffd;
        if (c < 0x80) *out++ = c;
        else if (c < 0x800) {
            *out++ = 0xc0 | (c >> 6);
            *out++ = 0x80 | (c & 63);
        } else {
            if (c >= 0x10000) {
                *out++ = 0xf0 | (c >> 18);
                *out++ = 0x80 | ((c >> 12) & 63);
            } else *out++ = 0xe0 | (c >> 12);
            *out++ = 0x80 | ((c >> 6) & 63);
            *out++ = 0x80 | (c & 63);
        }
    }
    *out = 0;
}

static bool game_save_title(uint64_t id)
{
    if ((id >> 32) != 0x00050000) return false;
    switch ((uint32_t)id) {
    case 0x10105700: /* YouTube */
    case 0x10105A00: /* Netflix */
    case 0x10102D00: case 0x10104C00: /* Hulu */
    case 0x10102E00: case 0x10102F00: /* Amazon Instant Video */
    case 0x10172A00: case 0x10172B00: /* Crunchyroll */
    case 0x10100D00: case 0x10102500: /* Wii Karaoke U */
    case 0x10102900: case 0x10102A00: /* Demae-can, YNN */
        return false;
    default:
        return true;
    }
}

static MCPTitleListType *installed_titles(uint32_t *count)
{
    *count = 0;
    int handle = MCP_Open();
    if (handle < 0) return NULL;
    int available = MCP_TitleCount(handle);
    size_t size = available > 0 && available <= 16384 ? (size_t)available * sizeof(MCPTitleListType) : 0;
    MCPTitleListType *result = size ? aligned_alloc(64, (size + 63) & ~(size_t)63) : NULL;
    if (result && (MCP_TitleList(handle,count,result,size) < 0 || *count > (unsigned)available)) {
        free(result);
        result = NULL;
    }
    MCP_Close(handle);
    return result;
}

static bool title_is_installed(const MCPTitleListType *installed, uint32_t count, uint64_t id)
{
    if (!installed) return true;
    for (uint32_t i = 0; i < count; ++i)
        if (installed[i].titleId == id) return true;
    return false;
}

static void *load_catalog(void *unused)
{
    (void)unused;
    OSThread *background_thread=OSGetCurrentThread();
    OSSetThreadAffinity(background_thread,OS_THREAD_ATTRIB_AFFINITY_ANY);
    /* Bulk I/O and packing must not preempt audio or the interactive UI. */
    if(OSGetThreadPriority(background_thread)<23)OSSetThreadPriority(background_thread,23);
    ACPInitialize();
    accounts_open = act_init() == 0;
    pdm_open = PDMInitialize() == 0;
    if (accounts_open) for (uint8_t slot = 1; slot <= 12; ++slot) {
        if (!act_occupied(slot)) continue;
        accounts[slot - 1].id = act_id(slot);
        accounts[slot - 1].slot = slot;
        uint16_t name[11] = {0};
        if (act_name(name, slot) == 0 && name[0]) mii_name(accounts[slot - 1].name, name);
    }
    FSInit();
    fs_open = FSAddClient(&fs, FS_ERROR_FLAG_ALL) >= 0;
    FSInitCmdBlock(&command);
    FSInitCmdBlock(&account_command);

    const ACPDeviceType devices[] = { ACP_DEVICE_TYPE_MLC, ACP_DEVICE_TYPE_USB };
    bool readable = false;
    uint32_t installed_count;
    MCPTitleListType *installed = installed_titles(&installed_count);
    for (size_t d = 0; d < sizeof(devices) / sizeof(devices[0]); ++d) {
        uint32_t count = 0;
        if (ACPGetSaveDataTitleIdList(devices[d], ids, MAX_TITLES, &count) != ACP_RESULT_SUCCESS) continue;
        readable = true;
        for (uint32_t i = 0; i < count && i < MAX_TITLES; ++i)
            if (game_save_title(ids[i]) && title_is_installed(installed, installed_count, ids[i]))
                titles[title_count++] = (SaveTitle){.id = ids[i], .device = devices[d]};
    }
    free(installed);
    failed = !readable;
    pthread_mutex_lock(&disk_cache_lock);
    restore_catalog_names();
    pthread_mutex_unlock(&disk_cache_lock);
    catalog_key = 3; /* reject old 41-byte query cache records */
    for (size_t i = 0; i < title_count; ++i) {
        catalog_key = crc32(catalog_key,(const unsigned char *)&titles[i].id,sizeof(titles[i].id));
        catalog_key = crc32(catalog_key,(const unsigned char *)&titles[i].device,sizeof(titles[i].device));
    }
    atomic_store(&loader_done, true);
    return NULL;
}

bool saves_open(void)
{
    if (opened || loading_catalog) return true;
    atomic_store(&loader_done, false);
    home_menu_protect();
    loading_catalog = pthread_create(&loader, NULL, load_catalog, NULL) == 0;
    if (!loading_catalog) failed = true;
    return loading_catalog;
}

bool saves_loading(void) { return loading_catalog || loading_profile; }
bool saves_background_busy(void)
{
    return saves_loading() || icon_job.active || (account_scan_active && !atomic_load(&account_scan_done));
}

bool saves_poll_loading(void)
{
    if (!saves_loading() || !atomic_load(&loader_done)) return false;
    pthread_join(loader, NULL);
    if(loading_catalog) {
        opened=true;
        ++suggest_revision;
        for(size_t i=0;i<title_count;++i)titles[i].pinned=false;
        for(size_t i=0;i<preference_count;++i)if(preferences[i].pinned)
            for(size_t j=0;j<title_count;++j)if(titles[j].id==preferences[i].id)titles[j].pinned=true;
    }
    loading_catalog = loading_profile = false;
    return true;
}

void saves_close(void)
{
    ++suggest_revision;
    if (account_scan_active) {
        pthread_join(account_scan_thread, NULL);
        account_scan_active = false;
    }
    filter_account = 0;filter_location=filter_date=0;
    account_scan_cached = date_scan_cached = false;
    if (saves_loading()) {
        pthread_join(loader, NULL);
        if (loading_catalog) opened = true;
        loading_catalog = loading_profile = false;
    }
    if (!opened) return;
    if (icon_job.active) {
        pthread_join(icon_job.thread, NULL);
        icon_job.active = false;
    }
    if (fs_open) FSDelClient(&fs, FS_ERROR_FLAG_ALL);
    if (accounts_open) act_finish();
    if (pdm_open) PDMFinalize();
    ACPFinalize();
    opened = fs_open = accounts_open = failed = false;
    title_count = profile_count = match_count = filter_cursor = 0;
    filter[0] = 0;
    term_count = 0;
    memset(accounts, 0, sizeof(accounts));
    invalidate_game_covers();
}

static const char *title_name(SaveTitle *title)
{
    if (!title->name[0]) {read_title_name(title->id,title->device,&metadata,title->name);++suggest_names_revision;}
    return title->name;
}

static void search_text(const char *input, char *out, size_t capacity)
{
    char *start = out;
    while (*input && capacity > 1) {
        unsigned char c = *input++;
        if (c >= 'A' && c <= 'Z') c += 'a' - 'A';
        if (c == 0xc3 && ((unsigned char)*input & 0xc0) == 0x80) {
            unsigned char tail = (unsigned char)*input++ | 0x20;
            switch (tail) {
                case 0xa0: case 0xa1: case 0xa2: case 0xa3: case 0xa4: c = 'a'; break;
                case 0xa8: case 0xa9: case 0xaa: case 0xab: c = 'e'; break;
                case 0xac: case 0xad: case 0xae: case 0xaf: c = 'i'; break;
                case 0xb1: c = 'n'; break;
                case 0xb2: case 0xb3: case 0xb4: case 0xb5: case 0xb6: c = 'o'; break;
                case 0xb9: case 0xba: case 0xbb: case 0xbc: c = 'u'; break;
                default: c = ' '; break;
            }
        } else if ((c & 0xc0) == 0x80) continue;
        else if (c >= 0x80) c = ' ';
        bool word = (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9');
        if (!word && (out == start || out[-1] == ' ')) continue;
        *out++ = word ? c : ' ';
        --capacity;
    }
    *out = 0;
}

static bool common_term(const char *word)
{
    const char *words[] = {"the", "of", "a", "an", "and", "el", "la", "de", "del", "los", "las", "y"};
    for (size_t i = 0; i < sizeof(words) / sizeof(words[0]); ++i)
        if (!strcmp(word, words[i])) return true;
    return false;
}

static bool close_word(const char *word, size_t size, const char *term, size_t length)
{
    if (length < 3) return false;
    size_t limit = length >= 7 ? 2 : 1;
    if (size + limit < length || length + limit < size) return false;
    unsigned rows[3][CC_SEARCH_TITLE_CAP];
    for (size_t j = 0; j <= length; ++j) rows[0][j] = (unsigned)j;
    for (size_t i = 1; i <= size; ++i) {
        unsigned *row = rows[i % 3], *prev = rows[(i - 1) % 3];
        row[0] = (unsigned)i;
        for (size_t j = 1; j <= length; ++j) {
            unsigned cost = prev[j-1] + (word[i-1] != term[j-1]);
            if (prev[j]+1 < cost) cost = prev[j]+1;
            if (row[j-1]+1 < cost) cost = row[j-1]+1;
            if (i > 1 && j > 1 && word[i-1] == term[j-2] && word[i-2] == term[j-1]) {
                unsigned swap = rows[(i-2)%3][j-2]+1;
                if (swap < cost) cost = swap;
            }
            row[j] = cost;
        }
    }
    return rows[size%3][length] <= limit;
}

static int title_score(const char *name)
{
    char title[256];
    snprintf(title, sizeof(title), "%s", name);
    char *suffix = strrchr(title, ' ');
    if (suffix && (!strcmp(suffix, " USB") || !strcmp(suffix, " Consola"))) *suffix = 0;
    char normalized[256];
    search_text(title, normalized, sizeof(normalized));
    int score = 0;
    size_t matched = 0;
    for (size_t i = 0; i < term_count; ++i) {
        const char *term = terms[i];
        size_t length = strlen(term);
        int best = 4;
        for (const char *word = normalized; *word;) {
            size_t size = strcspn(word, " ");
            if (size == length && !memcmp(word, term, length)) { best = 0; break; }
            if (size >= length && !memcmp(word, term, length) && best > 1) best = 1;
            else if (best > 2 && close_word(word, size, term, length)) best = 2;
            word += size;
            if (*word) ++word;
        }
        if (best == 4) {
            if (length >= 3 && strstr(normalized, term)) best = 1;
        }
        if (best < 4) ++matched;
        score += best < 4 ? best : 8;
    }
    return !term_count || (matched && matched >= (term_count+1)/2) ? score : -1;
}

static int compare_matches(const void *left, const void *right)
{
    size_t a = *(const size_t *)left, b = *(const size_t *)right;
    if(titles[a].pinned!=titles[b].pinned)return titles[a].pinned?-1:1;
    if (game_order >= 2) {
        const GamePreference *left_pref=game_preference(titles[a].id,false);
        const GamePreference *right_pref=game_preference(titles[b].id,false);
        unsigned x = left_pref ? (game_order == 2 ? left_pref->recent : left_pref->visits) : 0;
        unsigned y = right_pref ? (game_order == 2 ? right_pref->recent : right_pref->visits) : 0;
        if (x != y) return game_order == 2 ? (x < y ? 1 : -1) : (x < y ? -1 : 1);
    }
    int difference = strcasecmp(titles[a].name,titles[b].name);
    if (difference) return game_order == 1 ? (difference < 0 ? 1 : -1) : difference;
    return (a > b) - (a < b);
}

void saves_set_filter(const char *query)
{
    ++suggest_revision;
    search_text(query, filter, sizeof(filter));
    snprintf(filter_words, sizeof(filter_words), "%s", filter);
    term_count = match_count = filter_cursor = 0;
    saved_query_checked = false;
    char *context = NULL;
    for (char *term = strtok_r(filter_words, " ", &context); term && term_count < sizeof(terms) / sizeof(terms[0]);
         term = strtok_r(NULL, " ", &context)) terms[term_count++] = term;
    if (term_count > 1) {
        size_t useful = 0;
        for (size_t i = 0; i < term_count; ++i) useful += !common_term(terms[i]);
        if (useful) {
            size_t keep = 0;
            for (size_t i = 0; i < term_count; ++i)
                if (!common_term(terms[i])) terms[keep++] = terms[i];
            term_count = keep;
        }
    }
}

typedef struct {
    uint32_t catalogue, order, favorites, count, selection;
    char query[CC_SEARCH_TITLE_CAP];
} QueryCache;

static QueryCache query_key(void)
{
    QueryCache key = {.catalogue=catalog_key,.order=game_order,.favorites=favorites_only};
    for(size_t i=0;i<preference_count;++i) {
        const GamePreference *entry=&preferences[i];
        if(!entry->pinned && !favorites_only && game_order<2)continue;
        uint32_t values[]={(uint32_t)(entry->id>>32),(uint32_t)entry->id,
            game_order>=2?entry->visits:0,game_order>=2?entry->recent:0,
            favorites_only?entry->favorite:0,entry->pinned};
        key.selection=crc32(key.selection,(const unsigned char *)values,sizeof(values));
    }
    snprintf(key.query,sizeof(key.query),"%s",filter);
    return key;
}

enum { QUERY_SLOTS = 8 };

static bool query_path(char path[320], unsigned slot)
{
    char name[32];
    snprintf(name,sizeof(name),"search-v2-%u.bin",slot);
    return cache_file(path,name);
}

static unsigned query_slot(const QueryCache *key)
{
    if (!key->query[0]) return 0;
    return 1 + crc32(0,(const unsigned char *)key->query,strlen(key->query)) % (QUERY_SLOTS-1);
}

static bool restore_query(void)
{
    char path[320];
    QueryCache expected = query_key(), saved;
    if (!query_path(path,query_slot(&expected))) return false;
    FILE *file = fopen(path,"rb");
    if (!file) return false;
    bool ok = fread(&saved,sizeof(saved),1,file) == 1 &&
        saved.catalogue == expected.catalogue && saved.order == expected.order &&
        saved.favorites == expected.favorites && saved.selection == expected.selection &&
        !memcmp(saved.query,expected.query,sizeof(saved.query)) && saved.count <= title_count &&
        fread(matches,sizeof(matches[0]),saved.count,file) == saved.count;
    for (size_t i = 0; ok && i < saved.count; ++i) ok = matches[i] < title_count;
    fclose(file);
    if (ok) {
        match_count = saved.count;
        filter_cursor = title_count;
    }
    return ok;
}

static void store_query(void)
{
    char path[320], temp[330];
    QueryCache key = query_key();
    if (!query_path(path,query_slot(&key))) return;
    snprintf(temp,sizeof(temp),"%s.tmp",path);
    FILE *file = fopen(temp,"wb");
    if (!file) return;
    key.count = (uint32_t)match_count;
    bool ok = fwrite(&key,sizeof(key),1,file) == 1 &&
        fwrite(matches,sizeof(matches[0]),match_count,file) == match_count;
    cache_commit(file,temp,path,ok);
}

static void *scan_account_games(void *unused)
{
    (void)unused;
    OSThread *background_thread=OSGetCurrentThread();
    OSSetThreadAffinity(background_thread,OS_THREAD_ATTRIB_AFFINITY_ANY);
    /* Bulk I/O and packing must not preempt audio or the interactive UI. */
    if(OSGetThreadPriority(background_thread)<23)OSSetThreadPriority(background_thread,23);
    ACPSaveDirInfo entries[MAX_SAVE_DIRS] __attribute__((aligned(64)));
    FSClient date_client;
    FSCmdBlock date_command;
    const bool date_open=account_scan_dates&&FSAddClient(&date_client,FS_ERROR_FLAG_ALL)>=0;
    if(date_open)FSInitCmdBlock(&date_command);
    if(account_scan_dates)memset(modified_year,0,sizeof(modified_year));
    for (size_t i = 0; i < title_count; ++i) {
        const SaveTitle *title = &titles[i];
        uint32_t count = 0;
        if (ACPGetTitleSaveDirEx(title->id,title->device,0,entries,MAX_SAVE_DIRS,&count) != ACP_RESULT_SUCCESS &&
            ACPGetTitleSaveDirExWithoutMetaCheck(title->id,title->device,0,entries,MAX_SAVE_DIRS,&count) != ACP_RESULT_SUCCESS)
            count = 0;
        uint16_t owners = 0;
        for (uint32_t j = 0; j < count && j < MAX_SAVE_DIRS; ++j)
            for (size_t user = 0; user < 12; ++user)
                if (accounts[user].id && entries[j].persistentId == accounts[user].id)
                    owners |= 1u << user;
        account_matches[i] = owners;
        if(date_open)for(uint32_t j=0;j<count&&j<MAX_SAVE_DIRS;++j){
            char path[144];unsigned owner=12;
            for(unsigned a=0;a<12;++a)if(accounts[a].id&&entries[j].persistentId==accounts[a].id){owner=a;break;}
            int len=snprintf(path,sizeof(path),"/vol/storage_%s01/usr/save/%08x/%08x/user/%08x",
                title->device==ACP_DEVICE_TYPE_USB?"usb":"mlc",(unsigned)(title->id>>32),(unsigned)title->id,(unsigned)entries[j].persistentId);
            FSStat stat;OSCalendarTime tm;
            if(len<=0||(size_t)len>=sizeof(path)||FSGetStat(&date_client,&date_command,path,&stat,FS_ERROR_FLAG_ALL)!=FS_STATUS_OK||!stat.modified)continue;
            FSTimeToCalendarTime(stat.modified,&tm);
            if(tm.tm_year>=2000&&tm.tm_year<=9999&&tm.tm_year>modified_year[i][owner])modified_year[i][owner]=(uint16_t)tm.tm_year;
        }
    }
    if(date_open)FSDelClient(&date_client,FS_ERROR_FLAG_ALL);
    atomic_store(&account_scan_done,true);
    return NULL;
}

void saves_prefetch_accounts(void)
{
    if(!opened&&!loading_catalog&&filter_date&&!date_scan_cached){memset(modified_year,0,sizeof(modified_year));date_scan_cached=true;}
    if (!opened || loading_catalog || account_scan_active || (account_scan_cached&&(!filter_date||date_scan_cached))) return;
    account_scan_dates=filter_date&&!date_scan_cached;
    atomic_store(&account_scan_done,false);
    home_menu_protect();
    account_scan_active = pthread_create(&account_scan_thread,NULL,scan_account_games,NULL) == 0;
    if(!account_scan_active&&account_scan_dates){memset(modified_year,0,sizeof(modified_year));date_scan_cached=true;}
}

void saves_filter_account(uint32_t id, const char *query)
{
    filter_account = 0;
    for (size_t user = 0; id && user < 12; ++user) {
        if (accounts[user].id != id) continue;
        filter_account = 1u << user;
        break;
    }
    saves_set_filter(query);
    if (filter_account) saves_prefetch_accounts();
}

unsigned saves_location_filter(void){return filter_location;}
unsigned saves_date_filter(void){return filter_date;}
void saves_cycle_location(const char *query){filter_location=(filter_location+1)%SAVE_LOCATION_COUNT;saves_set_filter(query);}
void saves_cycle_date(const char *query){
    filter_date=(filter_date+1)%SAVE_DATE_COUNT;saves_set_filter(query);
    if(filter_date&&!date_scan_cached)saves_prefetch_accounts();
}
static bool save_location_matches(size_t i){
    return filter_location==SAVE_LOCATION_ALL||
        (filter_location==SAVE_LOCATION_USB)==(titles[i].device==ACP_DEVICE_TYPE_USB);
}
static bool save_date_matches(size_t i,unsigned this_year){
    if(!filter_date)return true;
    unsigned year=0;
    for(unsigned a=0;a<13;++a){
        if(filter_account&&(a>=12||!(filter_account&(1u<<a))))continue;
        if(modified_year[i][a]>year)year=modified_year[i][a];
    }
    if(!this_year||year>this_year)year=0;
    if(filter_date==SAVE_DATE_UNKNOWN)return year==0;
    if(!year)return false;
    return filter_date==SAVE_DATE_THIS_YEAR?year==this_year:year<this_year;
}
/* At most 256 resident metadata records per tick; commit the complete top
 * three together. No I/O, cover requests, ACT lookups, or filter mutations. */
bool saves_search_suggestions(const char *draft,CcSearchSuggestions *out)
{
    static struct {
        bool valid,complete;
        unsigned revision,names_revision,year;
        size_t cursor;
        char query[CC_SEARCH_TITLE_CAP];
        CcSearchSuggestions found;
    } job;
    const CcSearchSuggestions empty={0};
    char query[CC_SEARCH_TITLE_CAP];
    if(!cc_suggest_fold(draft,query,sizeof query)||loading_catalog||!opened||
       (filter_account&&!account_scan_cached)||(filter_date&&!date_scan_cached)){
        job.valid=false;return cc_suggest_publish(out,&empty);
    }
    bool changed=false;
    const bool new_scope=!job.valid||job.revision!=suggest_revision||strcmp(job.query,query);
    if(new_scope||(job.complete&&job.names_revision!=suggest_names_revision)){
        job.valid=true;job.complete=false;job.revision=suggest_revision;job.names_revision=suggest_names_revision;job.cursor=0;
        job.found=empty;strcpy(job.query,query);job.year=0;
        if(filter_date){OSCalendarTime now;OSTicksToCalendarTime(OSGetTime(),&now);
            if(now.tm_year>=2000&&now.tm_year<=9999)job.year=(unsigned)now.tm_year;}
        /* Additional name jobs don't discard a valid suggestion set or
         * perpetually restart a long catalogue scan. Recheck after the
         * current bounded scan completes. */
        if(new_scope)changed=cc_suggest_publish(out,&empty);
    }
    if(job.complete)return cc_suggest_publish(out,&job.found)||changed;
    for(unsigned work=0;work<256&&job.cursor<title_count;++work){
        const size_t i=job.cursor++;const SaveTitle *title=&titles[i];
        if(filter_account&&!(account_matches[i]&filter_account))continue;
        if(!save_location_matches(i)||!save_date_matches(i,job.year))continue;
        if(favorites_only&&!filter_account){const GamePreference *p=game_preference(title->id,false);if(!p||!p->favorite)continue;}
        char name[CC_SEARCH_TITLE_CAP],full[CC_SEARCH_TITLE_CAP];
        unsigned short_score=cc_suggest_game_name(title->name,name)?cc_suggest_match(query,name):0;
        unsigned full_score=cc_suggest_game_name(title->full_name,full)?cc_suggest_match(query,full):0;
        /* Prefer the real short name when equally relevant, not two chips
         * for the exact same game. Deduplicate the same title across drives. */
        if(short_score>=full_score&&short_score)cc_suggest_offer(&job.found,name,short_score,sizeof job.query);
        else if(full_score)cc_suggest_offer(&job.found,full,full_score,sizeof job.query);
    }
    if(job.cursor==title_count){job.complete=true;changed=cc_suggest_publish(out,&job.found)||changed;}
    return changed;
}
bool saves_filter_busy(void) { return loading_catalog || filter_cursor < title_count ||
                                     ((filter_account||filter_date) && account_scan_active) ||
                                     (filter_date&&!date_scan_cached); }

bool saves_filter_step(void)
{
    if (loading_catalog) return false;
    if (account_scan_active && atomic_load(&account_scan_done)) {
        pthread_join(account_scan_thread,NULL);
        account_scan_active = false;
        account_scan_cached = true;
        ++suggest_revision;
        if(account_scan_dates)date_scan_cached=true;
    }
    if(filter_date&&!date_scan_cached&&!account_scan_active)saves_prefetch_accounts();
    if (!saves_filter_busy() || ((filter_account||filter_date)&&account_scan_active)) return false;
    if (!saved_query_checked) {
        saved_query_checked = true;
        if (!filter_account && !filter_location && !filter_date && restore_query()) return true;
    }
    OSCalendarTime now;unsigned this_year=0;
    if(filter_date){OSTicksToCalendarTime(OSGetTime(),&now);if(now.tm_year>=2000&&now.tm_year<=9999)this_year=(unsigned)now.tm_year;}
    size_t budget = filter_account && account_scan_cached ? title_count : 24;
    for (size_t batch = 0; batch < budget && filter_cursor < title_count; ++batch) {
        if (filter_account && (!account_scan_cached || !(account_matches[filter_cursor] & filter_account))) { ++filter_cursor; continue; }
        if(!save_location_matches(filter_cursor)||!save_date_matches(filter_cursor,this_year)){++filter_cursor;continue;}
        if (!titles[filter_cursor].full_name[0] &&
            (icon_job.active || start_title_job(filter_cursor, true))) return false;
        int score = title_score(title_name(&titles[filter_cursor]));
        if (score < 0) score = title_score(titles[filter_cursor].full_name);
        const GamePreference *entry = favorites_only ? game_preference(titles[filter_cursor].id,false) : NULL;
        if (score >= 0 && (filter_account || !favorites_only || (entry && entry->favorite))) matches[match_count++] = filter_cursor;
        ++filter_cursor;
    }
    if (saves_filter_busy()) return false;
    qsort(matches, match_count, sizeof(matches[0]), compare_matches);
    store_catalog_names();
    if (!filter_account&&!filter_location&&!filter_date) store_query();
    return true;
}

size_t saves_game_count(void) { return saves_filter_busy() ? 0 : match_count; }
bool saves_read_failed(void) { return !loading_catalog && failed; }
size_t saves_profile_count(void) { return loading_profile ? 0 : profile_count; }
const SaveItem *saves_profile(size_t index) { return !loading_profile && index < profile_count ? &profiles[index] : NULL; }

static const SaveItem *game_item_at(size_t index)
{
    bool hit=false;
    const uint64_t pinned=icon_job.active && !icon_job.account_only && !icon_job.name_only?icon_job.id:0;
    size_t next=cc_cover_use(cover_keys,CACHE_SIZE,titles[index].id,(unsigned)titles[index].device,
                             &cover_clock,pinned,(unsigned)icon_job.device,&hit);
    if(next==CACHE_SIZE)return NULL;
    if(hit){request_icon(next,index);return &cache[next].item;}
    cache[next].icon_ready=false;cache[next].retry_after=0;
    SaveItem *item=&cache[next].item;
    item->has_icon=false;item->pending_icon=true;item->cover_opaque=false;item->grid_pixels=NULL;
    if (titles[index].name[0])
        snprintf(item->name, sizeof(item->name), "%s", titles[index].name);
    else
        snprintf(item->name, sizeof(item->name), "%016llX", (unsigned long long)titles[index].id);
    request_icon(next, index);
    return item;
}

const SaveItem *saves_game(size_t index)
{
    if (index >= saves_game_count()) return NULL;
    return game_item_at(matches[index]);
}

void saves_warm_edges(size_t first,size_t visible,size_t total)
{
    if(icon_job.active || saves_filter_busy() || !visible || first>=total || total!=saves_game_count())return;
    const size_t indexes[]={first+visible,first?first-1:total};
    for(unsigned j=0;j<2 && !icon_job.active;++j)if(indexes[j]<total){
        const size_t index=matches[indexes[j]];
        const size_t i=cc_cover_find(cover_keys,CACHE_SIZE,titles[index].id,(unsigned)titles[index].device);
        if(i==CACHE_SIZE || !cache[i].icon_ready)(void)game_item_at(index);
    }
}

const SaveItem *saves_game_by_title(uint64_t id)
{
    if (!id || !opened || loading_catalog) return NULL;
    for (size_t i = 0; i < title_count; ++i)
        if (titles[i].id == id) return game_item_at(i);
    return NULL;
}

const uint32_t *saves_account_picture(uint32_t id, const char *name)
{
    if (!opened || loading_catalog || loading_profile || !id || !name) return NULL;
    for (size_t i = 0; i < 12; ++i) {
        if (accounts[i].id != id || strcasecmp(accounts[i].name,name)) continue;
        if (icon_job.active && icon_job.account_only && icon_job.account_index == i) return NULL;
        if (!icon_job.active && (!accounts[i].image_checked ||
            OSGetSystemTime()-accounts[i].last_image_check >= (OSTime)OSSecondsToTicks(30))) {
            icon_job.account_index = i;
            icon_job.account_only = true;
            atomic_store(&icon_job.done,false);
            home_menu_protect();
            icon_job.active = pthread_create(&icon_job.thread,NULL,load_account_picture,NULL) == 0;
            if (icon_job.active) return NULL;
        }
        return accounts[i].has_image ? accounts[i].pixels : NULL;
    }
    return NULL;
}

static void *load_profiles(void *unused)
{
    (void)unused;
    profile_count = 0;
    const SaveTitle *title = &titles[selected_title];
    uint32_t count = 0;
    if (ACPGetTitleSaveDirEx(title->id, title->device, 0, dirs, MAX_SAVE_DIRS, &count) != ACP_RESULT_SUCCESS &&
        ACPGetTitleSaveDirExWithoutMetaCheck(title->id, title->device, 0, dirs,
                                           MAX_SAVE_DIRS, &count) != ACP_RESULT_SUCCESS) count = 0;
    for (uint32_t i = 0; i < count && i < MAX_SAVE_DIRS; ++i) {
        const uint32_t id = dirs[i].persistentId;
        bool duplicate = false;
        for (uint32_t j = 0; j < i; ++j) duplicate |= dirs[j].persistentId == id;
        if (duplicate) continue;
        profile_ids[profile_count] = id;
        SaveItem *item = &profiles[profile_count++];
        item->has_icon = false;
        item->detail[0] = 0;
        if (!id) {
            snprintf(item->name, sizeof(item->name), "Guardado compartido");
            continue;
        }
        snprintf(item->name, sizeof(item->name), "Usuario %08X", (unsigned)id);
        for (size_t user = 0; user < 12; ++user) {
            if (!accounts[user].slot || accounts[user].id != id) continue;
            uint8_t slot = accounts[user].slot;
            if (accounts[user].name[0]) snprintf(item->name, sizeof(item->name), "%s", accounts[user].name);
            if (!accounts[user].image_checked ||
                OSGetSystemTime()-accounts[user].last_image_check >= (OSTime)OSSecondsToTicks(30)) {
                accounts[user].has_image = mii_icon(user);
                accounts[user].image_checked = true;
            }
            item->has_icon = accounts[user].has_image;
            if (item->has_icon) memcpy(item->pixels, accounts[user].pixels, sizeof(item->pixels));
            const char *kind = act_network(slot) ? "Cuenta en línea" : "Cuenta local";
            PlayStats stats = {0};
            if (pdm_open && play_stats(&stats, slot, title->id) == 0 && (stats.sessions || stats.minutes))
                snprintf(item->detail, sizeof(item->detail), "%s · %u h %u min", kind,
                         (unsigned)stats.minutes / 60, (unsigned)stats.minutes % 60);
            else snprintf(item->detail, sizeof(item->detail), "%s · Sin registro de juego", kind);
            break;
        }
    }
    atomic_store(&loader_done, true);
    return NULL;
}

const char *saves_order_name(void)
{
    static const char *names[] = {"A–Z","Z–A","Recientes","Menos vistos"};
    return names[game_order];
}

bool saves_favorites_only(void) { return favorites_only; }

void saves_cycle_order(const char *query)
{
    game_order = (game_order + 1) % 4;
    saves_set_filter(query);
}

void saves_switch_favorites(const char *query)
{
    favorites_only = !favorites_only;
    saves_set_filter(query);
}

bool saves_game_favorite(size_t index)
{
    if (index >= saves_game_count()) return false;
    const GamePreference *entry = game_preference(titles[matches[index]].id,false);
    return entry && entry->favorite;
}

bool saves_toggle_favorite(size_t index, const char *query)
{
    if (index >= saves_game_count()) return false;
    GamePreference *entry = game_preference(titles[matches[index]].id,true);
    if (!entry) return false;
    entry->favorite = !entry->favorite;
    if (!write_game_preferences()) {
        entry->favorite = !entry->favorite;
        return false;
    }
    if (favorites_only) saves_set_filter(query);
    return true;
}

bool saves_game_pinned(size_t index)
{
    return index<saves_game_count() && titles[matches[index]].pinned;
}

bool saves_toggle_pin(size_t *index)
{
    if(!index || *index>=saves_game_count() || saves_filter_busy())return false;
    const size_t entry_index=matches[*index];
    GamePreference *entry=game_preference(titles[entry_index].id,true);
    if(!entry)return false;
    entry->pinned=!entry->pinned;
    if(!write_game_preferences()){entry->pinned=!entry->pinned;return false;}
    for(size_t j=0;j<title_count;++j)if(titles[j].id==entry->id)titles[j].pinned=entry->pinned;
    qsort(matches,match_count,sizeof(matches[0]),compare_matches);
    for(size_t i=0;i<match_count;++i)if(matches[i]==entry_index){*index=i;break;}
    return true;
}

bool saves_play_minutes(uint64_t title, uint32_t user, unsigned *minutes)
{
    if (!opened || loading_catalog || !pdm_open || !user) return false;
    static struct { uint64_t title; unsigned minutes; bool available, read; } last[12];
    for (size_t i = 0; i < 12; ++i) {
        if (accounts[i].id != user || !accounts[i].slot) continue;
        if (!last[i].read || last[i].title != title) {
            PlayStats stats = {0};
            last[i].available = play_stats(&stats,accounts[i].slot,title) == 0 && (stats.sessions || stats.minutes);
            last[i].minutes = stats.minutes;
            last[i].title = title;
            last[i].read = true;
        }
        *minutes = last[i].minutes;
        return last[i].available;
    }
    return false;
}

size_t saves_refresh_view_order(size_t selected)
{
    if (game_order < 2 || selected >= saves_game_count()) return selected;
    const size_t entry = matches[selected];
    qsort(matches,match_count,sizeof(matches[0]),compare_matches);
    for (size_t i = 0; i < match_count; ++i)
        if (matches[i] == entry) return i;
    return 0;
}

bool saves_select_game(size_t index)
{
    if (saves_loading() || (icon_job.active && icon_job.account_only) || index >= saves_game_count()) return false;
    selected_title = matches[index];
    GamePreference *entry = game_preference(titles[selected_title].id,true);
    if (entry) {
        ++entry->visits;
        entry->recent = ++visit_sequence;
        write_game_preferences();
    }
    profile_count = 0;
    atomic_store(&loader_done, false);
    home_menu_protect();
    loading_profile = pthread_create(&loader, NULL, load_profiles, NULL) == 0;
    return true;
}

bool saves_export_info(size_t game, SaveExport *info)
{
    if (game >= saves_game_count()) return false;
    SaveTitle *title = &titles[matches[game]];
    info->title_id = title->id;
    info->usb = title->device == ACP_DEVICE_TYPE_USB;
    snprintf(info->game, sizeof(info->game), "%s", title_name(title));
    const char *suffix = info->usb ? " · USB" : " · Consola";
    size_t length = strlen(info->game), extra = strlen(suffix);
    if (length > extra && strcmp(info->game + length - extra, suffix) == 0)
        info->game[length - extra] = 0;
    return true;
}

bool saves_export_profile(size_t index, uint32_t *id, const char **name)
{
    if (index >= saves_profile_count()) return false;
    *id = profile_ids[index];
    *name = profiles[index].name;
    return true;
}


size_t saves_title_count(void) { return loading_catalog ? 0 : title_count; }

bool saves_export_title(size_t index, SaveExport *info)
{
    if (index >= saves_title_count()) return false;
    const SaveTitle *title = &titles[index];
    info->title_id = title->id;
    info->usb = title->device == ACP_DEVICE_TYPE_USB;
    info->game[0] = 0;
    return true;
}

bool saves_export_account_title(size_t index, uint32_t id, SaveExport *info)
{
    if (index >= saves_title_count()) return false;
    if (id && account_scan_cached) {
        uint16_t mask = 0;
        for (size_t user = 0; user < 12; ++user)
            if (accounts[user].id == id) mask |= 1u << user;
        if (!(account_matches[index] & mask)) return false;
    }
    return saves_export_title(index,info);
}

bool saves_export_selection(size_t index, SaveExport *info)
{
    if (index >= saves_game_count()) return false;
    return saves_export_title(matches[index], info);
}

void saves_export_title_name(SaveExport *info)
{
    ACPMetaXml *meta = aligned_alloc(64, (sizeof(ACPMetaXml) + 63) & ~(size_t)63);
    if (meta) {
        read_title_name(info->title_id, info->usb ? ACP_DEVICE_TYPE_USB : ACP_DEVICE_TYPE_MLC, meta, info->game);
        free(meta);
    } else snprintf(info->game, sizeof(info->game), "%016llX", (unsigned long long)info->title_id);
}

void saves_account_label(uint32_t id, char *name, size_t size)
{
    if (!id) {
        snprintf(name, size, "Guardado compartido");
        return;
    }
    for (size_t i = 0; i < 12; ++i) {
        if (accounts[i].slot && accounts[i].id == id && accounts[i].name[0]) {
            snprintf(name, size, "%s", accounts[i].name);
            return;
        }
    }
    snprintf(name, size, "Usuario %08X", (unsigned)id);
}

size_t saves_accounts(uint32_t ids[12], char names[12][64])
{
    if (!opened || saves_loading()) return 0;
    size_t count = 0;
    for (size_t i = 0; i < 12; ++i) {
        if (!accounts[i].id) continue;
        ids[count] = accounts[i].id;
        snprintf(names[count], 64, "%s", accounts[i].name);
        if (!names[count][0]) snprintf(names[count], 64, "Perfil %08x", (unsigned)ids[count]);
        ++count;
    }
    return count;
}

/* Resolve against the detected local accounts, never an arbitrary saved-directory ID. */
uint32_t saves_favorite_account(void)
{
    if(!opened || saves_loading() || !favorite_account)return 0;
    for(size_t i=0;i<12;++i)
        if(accounts[i].slot && accounts[i].id==favorite_account)return favorite_account;
    return 0;
}

bool saves_toggle_favorite_account(uint32_t id)
{
    if(!opened || saves_loading() || !id || !*favorite_account_path)return false;
    bool valid=false;
    for(size_t i=0;i<12;++i)if(accounts[i].slot && accounts[i].id==id)valid=true;
    if(!valid)return false;
    uint32_t value=favorite_account==id?0:id;
    char temporary[280];snprintf(temporary,sizeof(temporary),"%s.part",favorite_account_path);
    FILE *file=fopen(temporary,"wb");
    if(!file)return false;
    bool ok=fprintf(file,"%08X\n",(unsigned)value)==9;
    if(!cache_commit(file,temporary,favorite_account_path,ok))return false;
    favorite_account=value;return true;
}

bool saves_favorite_profile(size_t *index)
{
    return favorite_account_index(saves_favorite_account(),profile_ids,saves_profile_count(),index);
}

static bool image_cache_entry(const char *name, unsigned kind)
{
    const int g=cc_cache_kind(name);
    return (g==0 && (kind==SAVE_CACHE_GAMES||kind==SAVE_CACHE_IMAGES)) ||
           (g==1 && (kind==SAVE_CACHE_MIIS||kind==SAVE_CACHE_IMAGES));
}

void saves_cache_inventory(CacheInventory *inventory)
{
    memset(inventory,0,sizeof(*inventory));
    if (!*cache_path) return;
    pthread_mutex_lock(&disk_cache_lock);
    DIR *dir = opendir(cache_path);
    if (dir) {
        inventory->ready = true;
        for (;;) {
            errno = 0;
            struct dirent *entry = readdir(dir);
            if (!entry) { if (errno) inventory->ready = false; break; }
            const char *name = entry->d_name;
            if (*name == '.') continue;
            char path[320];
            struct stat info;
            if (!cache_file(path,name) || stat(path,&info)) { inventory->ready = false; continue; }
            if (!S_ISREG(info.st_mode)) continue;
            int group=cc_cache_kind(name);
            if(group<0)continue;
            inventory->counts[group]++;
            inventory->bytes[group] += info.st_size;
        }
        closedir(dir);
    }
    pthread_mutex_unlock(&disk_cache_lock);
}

bool saves_cache_slice(CcCacheSweep *s,int group)
{
    if((group>=0 && (icon_job.active || saves_loading())) || pthread_mutex_trylock(&disk_cache_lock)!=0)return false;
    cc_cache_sweep_step(s,cache_path,group,cc_cache_kind,8);
    if(s->done && group>=0 && (s->ok || s->removed)){
        if(group==2)saved_query_checked=true;
        if(group==0 || group==3)invalidate_game_covers();
        if(group==1 || group==3)
            for(size_t i=0;i<12;++i)accounts[i].image_checked=accounts[i].has_image=false;
    }
    pthread_mutex_unlock(&disk_cache_lock);
    return true;
}

bool saves_cache_clear(unsigned kind)
{
    if (!*cache_path || icon_job.active || saves_loading()) return false;
    pthread_mutex_lock(&disk_cache_lock);
    bool ok = true;
    if (kind == SAVE_CACHE_INDEX) {
        char path[320];
        cache_file(path,"search-v1.bin");
        if (remove(path) != 0 && errno != ENOENT) ok = false;
        for (unsigned slot = 0; slot < QUERY_SLOTS; ++slot)
            if (query_path(path,slot) && remove(path) != 0 && errno != ENOENT) ok = false;
        cache_file(path,"catalog-v1.bin");
        if (remove(path) != 0 && errno != ENOENT) ok = false;
        cache_file(path,"catalog-v2.bin");
        if (remove(path) != 0 && errno != ENOENT) ok = false;
        saved_query_checked = true;
    } else {
        DIR *dir = opendir(cache_path);
        if (!dir) ok = false;
        else {
            struct dirent *entry;
            while ((entry = readdir(dir))) {
                if (!image_cache_entry(entry->d_name,kind)) continue;
                char path[320];
                if (cache_file(path,entry->d_name) && remove(path) != 0) ok = false;
            }
            closedir(dir);
        }
        if (kind != SAVE_CACHE_MIIS) invalidate_game_covers();
        if (kind != SAVE_CACHE_GAMES)
            for (size_t i = 0; i < 12; ++i) accounts[i].image_checked = accounts[i].has_image = false;
    }
    pthread_mutex_unlock(&disk_cache_lock);
    return ok;
}
