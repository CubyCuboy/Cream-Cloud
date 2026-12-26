#include "home_menu.h"
#include "cream_paths.h"
#include "media.h"
#include "movement_archive.h"
#include "cache_sweep.h"
#include "drive.h"
#include "send_queue.h"
#include <coreinit/time.h>
#include <coreinit/thread.h>
#include <dirent.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <strings.h>
#include <sys/stat.h>

#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_JPEG
#define STBI_ONLY_PNG
#define STBI_ONLY_BMP
#define STBI_MAX_DIMENSIONS 4096
#define STBI_NO_SIMD
#define STBI_NO_THREAD_LOCALS
#include "third_party/stb_image.h"
#include "music_art.h"
#include "album_raster.h"
#include "video_thumbnail.h"
/* Invalidate old album-only caches (including previous duration-only misses)
 * once for the shared embedded/sidecar reader; retain image/video caches. */
#define TD_MAGIC_FOR(path) (!strncmp(media_mime(path),"audio/",6)?"CCALBM04":"CCTHMB02")
#include "thumb_disk.h"
#include "media_resume.h"
#include "runtime_health.h"
#include "media_inventory.h"

enum { MEDIA_LIMIT = 512 };
static char inbox[300], screenshots[300], thumb_disk[600], resume_dir[600];
static int resume_offer;
enum { RESUME_QUEUE=16 };
typedef struct { MediaItem item;int position,duration;unsigned generation;bool write; } BookmarkJob;
static BookmarkJob bookmark_queue[RESUME_QUEUE],bookmark_job;
static unsigned bookmark_count,bookmark_generation;
static int bookmark_result;
static bool bookmark_running,bookmark_busy;
static atomic_bool bookmark_done;
static pthread_t bookmark_worker;
enum { RECEIVED_EVENTS=8 };
static MediaItem received_events[RECEIVED_EVENTS];
static unsigned received_event_count;
static pthread_mutex_t received_event_lock=PTHREAD_MUTEX_INITIALIZER;

static MediaItem gallery_entries[MEDIA_LIMIT], scanned[MEDIA_LIMIT];
static MediaItem *entries=gallery_entries,*folder_entries;
static size_t entry_count, scan_count, selected, requested;
static size_t viewport_first=SIZE_MAX, loaded_first=SIZE_MAX;
void media_hint_grid(size_t first){viewport_first=first;}
static size_t media_grid_request(void){
 return viewport_first<entry_count?viewport_first:media_first_visible();
}
static bool marks[MEDIA_LIMIT];
static size_t marked;
static unsigned revision;
static uint32_t preview_buffers[2][MEDIA_WIDTH * MEDIA_HEIGHT];
static uint32_t *preview=preview_buffers[0], *decoded=preview_buffers[1];
static unsigned width, height, decoded_width, decoded_height;
enum { CAPTURE_DRC_W=854,CAPTURE_DRC_H=480 };
static uint32_t second_preview_buffers[2][CAPTURE_DRC_W*CAPTURE_DRC_H];
static uint32_t *preview_drc=second_preview_buffers[0],*decoded_drc=second_preview_buffers[1];
static unsigned width_drc,height_drc,decoded_width_drc,decoded_height_drc;
static char preview_path_drc[600];
enum { THUMB_W = TD_MAX_W, THUMB_H = TD_MAX_H, THUMB_SLOTS = MEDIA_GRID_PAGE + 2 };
typedef struct {
    char path[600];
    uint64_t bytes;
    int64_t date;
    unsigned w,h,attempts,duration,source_w,source_h;
    uint32_t pixels[THUMB_W*THUMB_H];
} Thumbnail;
static Thumbnail thumbnail[THUMB_SLOTS], pending_thumbnails[THUMB_SLOTS], job_cache[THUMB_SLOTS];
enum { THUMB_CACHE=24 };
static Thumbnail thumb_cache[THUMB_CACHE];
static unsigned cache_stamp[THUMB_CACHE],cache_age;
/* Worker publishes each complete slot. The UI can show its result before
 * the remaining expensive videos finish, and never reads a partial slot. */
static atomic_uint thumb_ready;
static MediaItem neighbor_entries[THUMB_SLOTS];
static pthread_t worker;
static atomic_bool done,stop_preview;
static bool active, scanning, scan_again;
static MediaSource source,scan_source;
static MediaCounterScan scan_inventory;
static MediaCounterTotals inventory;
static bool inventory_ready;
static atomic_bool refresh_inbox;
static bool single_received, preview_deferred, media_visible, preview_wants_detail, job_detail;
static unsigned worker_failures;
static uint64_t worker_retry_at;
static bool worker_failed;
static void reset_media_worker_retry(void)
{
    worker_failures=0;
    worker_retry_at=0;
    worker_failed=false;
}
static bool media_launch_ready(uint64_t now)
{
    return !worker_failed && now>=worker_retry_at;
}
static void media_launch_result(bool ok,uint64_t now)
{
    if(ok){reset_media_worker_retry();return;}
    if(++worker_failures>=3)worker_failed=true;
    else worker_retry_at=now+400u*worker_failures;
}

static unsigned current_filter, scan_filter;
static bool open_received;
static MediaItem received_item;
static char preview_path[600];

void media_init(const char *mount)
{
    if (!mount || !*mount) return;
    snprintf(inbox, sizeof(inbox), "%s" CREAM_MEDIA_DIR, mount);
    char journal[440];snprintf(journal,sizeof(journal),"%s/.transferencias.tsv",inbox);movement_begin(journal);
    snprintf(screenshots, sizeof(screenshots), "%s/wiiu/screenshots", mount);
    int count=snprintf(thumb_disk,sizeof(thumb_disk),"%s" CREAM_CONFIG_DIR "/cache/media",mount);
    if(count<=0 || (size_t)count>=sizeof(thumb_disk))thumb_disk[0]=0;
    count=snprintf(resume_dir,sizeof(resume_dir),"%s" CREAM_CONFIG_DIR "/cache/resume",mount);
    if(count<=0 || (size_t)count>=sizeof(resume_dir))resume_dir[0]=0;
}

const char *media_mime(const char *name)
{
    const char *extension = strrchr(name, '.');
    if (!extension) return "application/octet-stream";
    const struct { const char *extension, *mime; } formats[] = {
        {".png", "image/png"}, {".jpg", "image/jpeg"}, {".jpeg", "image/jpeg"}, {".bmp", "image/bmp"},
        {".gif", "image/gif"}, {".webp", "image/webp"}, {".mp4", "video/mp4"}, {".m4v", "video/mp4"}, {".mov","video/quicktime"},
        {".mkv","video/x-matroska"}, {".webm","video/webm"}, {".avi","video/x-msvideo"},
        {".mp3","audio/mpeg"}, {".wav","audio/wav"}, {".m4a","audio/mp4"}, {".aac","audio/aac"},
        {".flac","audio/flac"}, {".ogg","audio/ogg"}, {".opus","audio/ogg"},
        {".txt", "text/plain"}, {".pdf", "application/pdf"}, {".zip", "application/zip"}
    };
    for (size_t i = 0; i < sizeof(formats) / sizeof(formats[0]); ++i)
        if (!strcasecmp(extension, formats[i].extension)) return formats[i].mime;
    return "application/octet-stream";
}

bool media_playable(const char *name)
{
    const char *mime=media_mime(name);
    return !strncmp(mime,"video/",6) || !strncmp(mime,"audio/",6);
}

static void receipt_path(char out[700],const char *path)
{
    snprintf(out,700,"%s/.receipts/%s",inbox,strrchr(path,'/')+1);
}

static pthread_mutex_t history_lock = PTHREAD_MUTEX_INITIALIZER;

static MediaSendEvent sent_events[MEDIA_SEND_HISTORY];
static size_t sent_count;
static unsigned sent_revision;
/* Number of fresh, confirmed events at the front of sent_events. Loading
   persisted history must never replay old toasts, and offers are not success. */
static unsigned fresh_sent_notices;
static bool sent_loaded;

static void remember_send(int64_t date, const char *name, const char *channel, const char *destination,uint64_t bytes,uint64_t elapsed_ms,const char *device_type,const char *host)
{
    if (sent_count == MEDIA_SEND_HISTORY) --sent_count;
    memmove(sent_events + 1, sent_events, sent_count * sizeof(*sent_events));
    MediaSendEvent *event = &sent_events[0];
    event->from_previous_session=false;event->record_id=sent_revision+1;snprintf(event->host,sizeof(event->host),"%s",host?host:"");
    event->date = date;event->bytes=bytes;event->elapsed_ms=elapsed_ms;
    snprintf(event->device_type,sizeof(event->device_type),"%s",device_type?device_type:"");
    snprintf(event->name, sizeof(event->name), "%s", name);
    snprintf(event->channel, sizeof(event->channel), "%s", channel);
    snprintf(event->destination, sizeof(event->destination), "%s", destination);
    ++sent_count;
    ++sent_revision;
}

static void load_sent(const char *path)
{
    if (sent_loaded || !inbox[0]) return;
    sent_loaded = true;
    FILE *file = fopen(path, "r");
    if (!file) return;
    char line[768];
    while (fgets(line, sizeof(line), file)) {
        if (!strchr(line, '\n')) {
            int byte;
            while ((byte = fgetc(file)) != EOF && byte != '\n') {}
            continue;
        }
        line[strcspn(line, "\r\n")] = 0;
        char *fields[10] = {line};
        for (size_t i = 1; i < 10; ++i) {
            char *tab = strchr(fields[i - 1], '\t');
            if (!tab) break;
            *tab = 0;
            fields[i] = tab + 1;
        }
        if (fields[5] && !strcmp(fields[1], "Enviado")) {
            remember_send(strtoll(fields[0], NULL, 10), fields[2], fields[4], fields[5],
                fields[6]?strtoull(fields[6],NULL,10):0,fields[7]?strtoull(fields[7],NULL,10):0,fields[8],fields[9]);
            sent_events[0].from_previous_session=true;
        }
    }
    fclose(file);
}

bool media_sent_snapshot(MediaSendEvent events[MEDIA_SEND_HISTORY], size_t *count, unsigned *revision)
{
    if (pthread_mutex_trylock(&history_lock) != 0) return false;
    char path[440];
    snprintf(path, sizeof(path), "%s/.transferencias.tsv", inbox);
    load_sent(path);
    bool changed = *revision != sent_revision;
    if (changed) {
        *revision = sent_revision;
        *count = sent_count;
        memcpy(events, sent_events, sent_count * sizeof(*events));
    }
    pthread_mutex_unlock(&history_lock);
    return changed;
}

bool media_take_sent_notice(MediaSendEvent *out)
{
    if(!out || pthread_mutex_trylock(&history_lock)!=0)return false;
    bool got=fresh_sent_notices!=0;
    if(got)*out=sent_events[--fresh_sent_notices];
    pthread_mutex_unlock(&history_lock);
    return got;
}
static void record_event(const char *event,const char *name,const char *origin,const char *channel,const char *destination,uint64_t bytes,uint64_t elapsed_ms,const char *device_type,const char *host,const char *error)
{
    if (!inbox[0]) return;
    mkdir(inbox,0777);
    char path[440];
    snprintf(path,sizeof(path),"%s/.transferencias.tsv",inbox);
    pthread_mutex_lock(&history_lock);
    int64_t date = time(NULL);
    if (!strcmp(event, "Enviado")) {
        load_sent(path);
        remember_send(date, name, channel, destination,bytes,elapsed_ms,device_type,host);
        if(fresh_sent_notices<sent_count)++fresh_sent_notices;
    }
    FILE *file=fopen(path,"a");
    if (file) {
        fprintf(file,"%lld",(long long)date);
        const char *fields[]={event,name,origin,channel,destination};
        for (unsigned i=0;i<5;++i) {
            fputc('\t',file);
            for (const char *p=fields[i];*p;++p) fputc((unsigned char)*p<32 ? ' ' : *p,file);
        }
        if(bytes||elapsed_ms||(device_type&&*device_type)||(host&&*host)||error){
            fprintf(file,"\t%llu\t%llu\t",(unsigned long long)bytes,(unsigned long long)elapsed_ms);
            if(device_type)for(const char *p=device_type;*p;++p)fputc((unsigned char)*p<32?' ':*p,file);
            if(host&&*host&&strspn(host,"0123456789.")==strlen(host))fprintf(file,"\t%.15s",host);
            else if(error)fputc('\t',file);
            if(error){
                fputc('\t',file);
                /* The UI receives an already bounded diagnostic. Strip
                   control characters and IPv4-like tokens from archived
                   error text so hidden IP addresses cannot reappear. */
                size_t left=150;
                for(const char *p=error;*p&&left;){
                    if((*p>='0'&&*p<='9')){
                        const char *end=p+strspn(p,"0123456789.");unsigned dots=0;
                        for(const char *q=p;q<end;++q)dots+=*q=='.';
                        if(dots>=3){const char *hidden="[IP]";
                            for(const char *q=hidden;*q&&left;++q,--left)fputc(*q,file);
                            p=end;continue;}
                    }
                    fputc((unsigned char)*p<32?' ':*p,file);++p;--left;
                }
            }
        }
        fputc('\n',file);
        fclose(file);
    }
    pthread_mutex_unlock(&history_lock);
}

void media_record_transfer_error(unsigned direction,const char *name,const char *channel,
    const char *origin,const char *destination,const char *device_type,const char *error)
{
    const char *kind=direction==1?"ErrorRecibido":direction==2?"ErrorEnviado":"ErrorGeneral";
    record_event(kind,name?name:"",origin?origin:"",channel?channel:"",destination?destination:"",
        0,0,device_type,NULL,error?error:"");
}

bool media_clear_movement_archive(void){
    pthread_mutex_lock(&history_lock);bool ok=movement_clear_previous();pthread_mutex_unlock(&history_lock);return ok;
}
void media_record_received_backup(const char *name,const char *origin,const char *channel,uint64_t bytes,uint64_t elapsed){
    record_event("Recibido",name,origin,channel,"Wii U",bytes,elapsed,NULL,NULL,NULL);
}

void media_record_send_measured(const char *path,const char *name,const char *channel,const char *destination,bool offered,uint64_t bytes,uint64_t elapsed_ms,const char *device_type,const char *host)
{
    char origin[180]="Wii U";
    if (path && !strncmp(path,inbox,strlen(inbox)) && path[strlen(inbox)]=='/') {
        char receipt[700],line[110];
        receipt_path(receipt,path);
        FILE *meta=fopen(receipt,"r");
        if (meta && fgets(line,sizeof(line),meta) && fgets(line,sizeof(line),meta)) {
            line[strcspn(line,"\r\n")]=0;
            if (*line) snprintf(origin,sizeof(origin),"Wii U (recibido de %s)",line);
        }
        if (meta) fclose(meta);
    }
    record_event(offered ? "Ofrecido" : "Enviado",name,origin,channel,destination,bytes,elapsed_ms,device_type,host,NULL);
}

void media_record_send(const char *path,const char *name,const char *channel,const char *destination,bool offered)
{media_record_send_measured(path,name,channel,destination,offered,0,0,NULL,NULL);}

static void media_receive_event(const char *path,const char *name,const char *origin,const char *channel)
{
    if(strncmp(media_mime(name),"image/",6) && !media_playable(name) && strcmp(media_mime(name),"application/zip"))return;
    struct stat st;MediaItem item={0};
    if(stat(path,&st) || !S_ISREG(st.st_mode))return;
    snprintf(item.path,sizeof(item.path),"%s",path);
    snprintf(item.name,sizeof(item.name),"%s",name);
    snprintf(item.origin,sizeof(item.origin),"%s",origin);
    snprintf(item.channel,sizeof(item.channel),"%s",channel);
    item.bytes=st.st_size>0?(uint64_t)st.st_size:0;item.date=st.st_mtime;
    pthread_mutex_lock(&received_event_lock);
    if(received_event_count==RECEIVED_EVENTS){
        memmove(received_events,received_events+1,(RECEIVED_EVENTS-1)*sizeof(*received_events));
        --received_event_count;
    }
    received_events[received_event_count++]=item;
    pthread_mutex_unlock(&received_event_lock);
}
void media_publish_received_backup(const char *path,const char *name,const char *origin,const char *channel)
{
    if(path && name && origin && channel && !strcmp(media_mime(name),"application/zip"))
        media_receive_event(path,name,origin,channel);
}
bool media_take_received(const char *channel,MediaItem *item)
{
    if(!item || pthread_mutex_trylock(&received_event_lock))return false;
    bool found=false;
    for(unsigned i=0;i<received_event_count;++i){
        if(channel && strcmp(channel,received_events[i].channel))continue;
        *item=received_events[i];
        memmove(received_events+i,received_events+i+1,(--received_event_count-i)*sizeof(*received_events));
        found=true;break;
    }
    pthread_mutex_unlock(&received_event_lock);
    return found;
}
bool media_store(const char *part, const char *name, const char *digest,const char *origin,const char *channel,uint64_t elapsed_ms)
{
    if (!inbox[0] || !name[0] || name[0] == '.' || strpbrk(name, "/\\:*?\"<>|")) return false;
    mkdir(inbox, 0777);
    char path[600];
    snprintf(path, sizeof(path), "%s/%.64s_%s", inbox, digest, name);
    struct stat st;
    bool exists = stat(path,&st)==0;
    if (exists && !S_ISREG(st.st_mode)) return false;
    if (!*origin) origin = !strcmp(channel,"Google Drive") ? "Google Drive (dispositivo desconocido)" : "Dispositivo LAN desconocido";
    char directory[340], receipt[700];
    snprintf(directory,sizeof(directory),"%s/.receipts",inbox);
    mkdir(directory,0777);
    receipt_path(receipt,path);
    if (exists && stat(receipt,&st)==0) {
        drive_note_session_receipt(strrchr(path,'/')+1,(int64_t)time(NULL));
    record_event("Recibido",name,origin,channel,"Wii U",stat(path,&st)==0&&st.st_size>=0?(uint64_t)st.st_size:0,elapsed_ms,NULL,NULL,NULL);
        media_receive_event(path,name,origin,channel);
        return true;
    }
    FILE *meta = fopen(receipt,"wb");
    if (!meta) return false;
    bool written = fprintf(meta,"%s\n%.*s\nelapsed_ms=%llu\n",channel,(int)strcspn(origin,"\r\n"),origin,(unsigned long long)elapsed_ms) >= 0;
    drive_invalidate_received();
    if (fclose(meta) || !written || (!exists && rename(part,path))) { remove(receipt); return false; }
    drive_note_session_receipt(strrchr(path,'/')+1,(int64_t)time(NULL));
    record_event("Recibido",name,origin,channel,"Wii U",stat(path,&st)==0&&st.st_size>=0?(uint64_t)st.st_size:0,elapsed_ms,NULL,NULL,NULL);
    media_receive_event(path,name,origin,channel);
    drive_invalidate_received();
    atomic_store(&refresh_inbox, true);
    return true;
}

static bool has_preview(const char *name)
{
    const char *mime = media_mime(name);
    return !strcmp(mime, "image/png") || !strcmp(mime, "image/jpeg") || !strcmp(mime, "image/bmp");
}

static int by_date(const void *left, const void *right)
{
    const MediaItem *a = left, *b = right;
    return a->date == b->date ? strcmp(b->path, a->path) : a->date > b->date ? -1 : 1;
}

/* A bounded worst-first heap avoids a full 512-entry scan for every new file.
 * The worker sorts the retained results once before publishing a snapshot. */
static void retain_recent(const MediaItem *candidate)
{
    size_t i;
    if(scan_count<MEDIA_LIMIT) {
        i=scan_count++;
        scanned[i]=*candidate;
        while(i) {
            const size_t parent=(i-1)/2;
            if(by_date(&scanned[i],&scanned[parent])<=0)break;
            MediaItem tmp=scanned[parent];scanned[parent]=scanned[i];scanned[i]=tmp;
            i=parent;
        }
        return;
    }
    if(by_date(candidate,&scanned[0])>=0)return;
    scanned[0]=*candidate;i=0;
    for(;;) {
        const size_t left=i*2+1,right=left+1;
        if(left>=scan_count)break;
        size_t worse=left;
        if(right<scan_count && by_date(&scanned[right],&scanned[left])>0)worse=right;
        if(by_date(&scanned[worse],&scanned[i])<=0)break;
        MediaItem tmp=scanned[i];scanned[i]=scanned[worse];scanned[worse]=tmp;
        i=worse;
    }
}

static MediaScreen capture_suffix(const char *path,size_t *prefix)
{
    const char *base=strrchr(path,'/');
    base=base?base+1:path;
    const char *ext=strrchr(base,'.');
    if(!ext)return MEDIA_SCREEN_NONE;
    const char *suffix=ext;
    while(suffix>base && ((suffix[-1]>='A' && suffix[-1]<='Z') ||
                          (suffix[-1]>='a' && suffix[-1]<='z')))--suffix;
    if(suffix<=base+1)return MEDIA_SCREEN_NONE;
    const bool separated=suffix[-1]=='_' || suffix[-1]=='-' || suffix[-1]==' ';
    if(!separated && (suffix[-1]<'0' || suffix[-1]>'9'))return MEDIA_SCREEN_NONE;
    *prefix=(size_t)(suffix-path)-(separated?1u:0u);
    if(ext-suffix==2 && !strncasecmp(suffix,"TV",2))return MEDIA_SCREEN_TV;
    if(ext-suffix==3 && !strncasecmp(suffix,"DRC",3))return MEDIA_SCREEN_DRC;
    return MEDIA_SCREEN_NONE;
}

static bool same_capture(const MediaItem *tv,const MediaItem *drc)
{
    if(!tv->capture || !drc->capture || tv->screen!=MEDIA_SCREEN_TV || drc->screen!=MEDIA_SCREEN_DRC ||
       tv->date<=0 || drc->date<=0)return false;
    const uint64_t a=(uint64_t)tv->date,b=(uint64_t)drc->date;
    /* FAT modification timestamps have a two-second resolution. */
    if((a>b?a-b:b-a)>2)return false;
    size_t stem_a=0,stem_b=0;
    return capture_suffix(tv->path,&stem_a)==MEDIA_SCREEN_TV &&
        capture_suffix(drc->path,&stem_b)==MEDIA_SCREEN_DRC &&
        stem_a==stem_b && !strncmp(tv->path,drc->path,stem_a);
}

static size_t group_captures(MediaItem *items,size_t count)
{
    bool taken[MEDIA_LIMIT]={0};
    for(size_t i=0;i<count;++i) {
        MediaItem *tv=&items[i];
        if(tv->screen!=MEDIA_SCREEN_TV)continue;
        size_t match=count,matches=0;
        for(size_t j=0;j<count;++j)
            if(!taken[j] && same_capture(tv,&items[j])){match=j;++matches;}
        if(matches!=1)continue;
        /* Never guess if both encodings of the same TV screen are present. */
        bool ambiguous=false;
        for(size_t j=0;j<count;++j)
            if(j!=i && same_capture(&items[j],&items[match])){ambiguous=true;break;}
        if(ambiguous)continue;
        snprintf(tv->drc_path,sizeof(tv->drc_path),"%s",items[match].path);
        snprintf(tv->drc_name,sizeof(tv->drc_name),"%s",items[match].name);
        tv->drc_date=items[match].date;
        tv->drc_bytes=items[match].bytes;
        taken[match]=true;
    }
    size_t write=0;
    for(size_t i=0;i<count;++i)if(!taken[i]) {
        if(i!=write)items[write]=items[i];
        ++write;
    }
    return write;
}

static void scan(const char *directory,unsigned depth,bool received)
{
    if(!*directory || atomic_load(&stop_preview))return;
    DIR *dir = opendir(directory);
    if (!dir) return;
    struct dirent *entry;
    while (!atomic_load(&stop_preview) && (entry = readdir(dir))) {
        if (entry->d_name[0] == '.') continue;
        MediaItem item = {0};
        int n = snprintf(item.path, sizeof(item.path), "%s/%s", directory, entry->d_name);
        if (n < 0 || (size_t)n >= sizeof(item.path)) continue;
        struct stat st;
        if (stat(item.path, &st) != 0) continue;
        if (depth && S_ISDIR(st.st_mode)) { scan(item.path,depth-1,received); continue; }
        if (!S_ISREG(st.st_mode)) continue;
        const char *name = entry->d_name;
        if (received) {
            size_t digest_length = strspn(name, "0123456789abcdef");
            if ((digest_length == 64 || digest_length == 16) && name[digest_length] == '_')
                name += digest_length + 1;
        }
        snprintf(item.name, sizeof(item.name), "%.159s", name);
        const char *mime=media_mime(name);
        const unsigned type=!strncmp(mime,"image/",6)?MEDIA_PHOTOS:
            !strncmp(mime,"video/",6)?MEDIA_VIDEOS:!strncmp(mime,"audio/",6)?MEDIA_AUDIO:MEDIA_ANY;
        if(type==MEDIA_ANY)continue;
        item.date=st.st_mtime;
        item.capture=!received;
        size_t prefix=0;
        if(item.capture && has_preview(name))item.screen=capture_suffix(item.path,&prefix);
        media_counter_add(&scan_inventory,received,type,&item,prefix);
        /* Keep the original per-query recent-file capacity; totals are gathered
           independently, so a large photo collection cannot evict older clips. */
        if((scan_source==MEDIA_SOURCE_RECEIVED && !received) ||
           (scan_source==MEDIA_SOURCE_CAPTURES && received) ||
           (scan_filter!=MEDIA_ANY && scan_filter!=type))continue;
        item.bytes = st.st_size > 0 ? (uint64_t)st.st_size : 0;
        if (received) {
            char receipt[700];
            receipt_path(receipt,item.path);
            FILE *meta = fopen(receipt,"rb");
            if (meta) {
                if (fgets(item.channel,sizeof(item.channel),meta)) item.channel[strcspn(item.channel,"\r\n")] = 0;
                if (fgets(item.origin,sizeof(item.origin),meta)) item.origin[strcspn(item.origin,"\r\n")] = 0;
                fclose(meta);
            }
        }
        retain_recent(&item);
    }
    closedir(dir);
}

static void decode_image(const char *path, uint32_t *out, unsigned max_w, unsigned max_h,
                         unsigned *out_w, unsigned *out_h)
{
    *out_w = *out_h = 0;
    if (!has_preview(path)) return;
    /* The bundled decoder expands the file before rescaling. Bound the
     * peak transient allocation for untrusted received images. */
    enum { INPUT_PIXELS=12000000, INPUT_BYTES=32*1024*1024 };
    struct stat st;
    if (stat(path,&st) || !S_ISREG(st.st_mode) || st.st_size<=0 || st.st_size>INPUT_BYTES) return;
    FILE *file=fopen(path,"rb");
    if (!file) return;
    int w,h,channels;
    if (!stbi_info_from_file(file,&w,&h,&channels) || w<1 || h<1 ||
        (uint64_t)w*(uint64_t)h>INPUT_PIXELS || fseek(file,0,SEEK_SET)) {
        fclose(file);
        return;
    }
    unsigned char *pixels=stbi_load_from_file(file,&w,&h,&channels,4);
    fclose(file);
    if (!pixels) return;
    if (w<1 || h<1 || (uint64_t)w*(uint64_t)h>INPUT_PIXELS) {stbi_image_free(pixels);return;}
    unsigned rw=(unsigned)w,rh=(unsigned)h;
    if(rw>max_w){rh=rh*max_w/rw;rw=max_w;}
    if(rh>max_h){rw=rw*max_h/rh;rh=max_h;}
    *out_w = rw ? rw : 1;
    *out_h = rh ? rh : 1;
    for (unsigned y = 0; y < *out_h; ++y)
        for (unsigned x = 0; x < *out_w; ++x) {
            const unsigned char *rgba = pixels + ((size_t)(y * (unsigned)h / *out_h) * w +
                                                    x * (unsigned)w / *out_w) * 4;
            unsigned alpha = rgba[3];
            unsigned red = (rgba[0] * alpha + 237 * (255 - alpha)) / 255;
            unsigned green = (rgba[1] * alpha + 226 * (255 - alpha)) / 255;
            unsigned blue = (rgba[2] * alpha + 212 * (255 - alpha)) / 255;
            out[y * *out_w + x] = red << 24 | green << 16 | blue << 8 | 255;
        }
    stbi_image_free(pixels);
}

static bool thumbnail_album_picture(MusicPicture art,void *context)
{
    Thumbnail *thumb=context;
    int w=0,h=0,ch=0;
    if(!stbi_info_from_memory(art.bytes,(int)art.size,&w,&h,&ch)||!music_image_dimensions(w,h))return false;
    unsigned char *rgba=stbi_load_from_memory(art.bytes,(int)art.size,&w,&h,&ch,4);
    if(!rgba)return false;
    if(music_image_dimensions(w,h)){
        album_raster(rgba,w,h,THUMB_W,THUMB_H,thumb->pixels,&thumb->w,&thumb->h);
        for(size_t i=0;i<(size_t)thumb->w*thumb->h;++i)
            thumb->pixels[i]=album_on(thumb->pixels[i],0xEDE2D4FFu);
    }
    stbi_image_free(rgba);
    return thumb->w&&thumb->h;
}
static void thumbnail_music_art(Thumbnail *thumb)
{
    (void)music_picture_visit(thumb->path,thumbnail_album_picture,thumb);
}

static bool thumbnail_matches(const Thumbnail *thumb,const MediaItem *entry)
{
    return thumb->bytes==entry->bytes && thumb->date==entry->date && !strcmp(thumb->path,entry->path);
}

/* Small reusable cache retains several gallery pages while browsing.
 * Failed reads are never added to this cache. All accesses are UI-owned. */
static void cache_thumbnail(const Thumbnail *thumb)
{
    if((!thumb->w || !thumb->h) && !thumb->duration)return;
    if(!thumb->path[0])return;
    size_t slot=0;
    for(size_t i=0;i<THUMB_CACHE;++i) {
        if(thumb_cache[i].bytes==thumb->bytes && thumb_cache[i].date==thumb->date &&
           !strcmp(thumb_cache[i].path,thumb->path)){slot=i;break;}
        if(cache_stamp[i]<cache_stamp[slot])slot=i;
    }
    thumb_cache[slot]=*thumb;
    cache_stamp[slot]=++cache_age;
}

static const Thumbnail *cached_thumbnail(const MediaItem *entry)
{
    for(size_t i=0;i<THUMB_CACHE;++i) {
        if((thumb_cache[i].w || thumb_cache[i].duration) && thumbnail_matches(&thumb_cache[i],entry)) {
            cache_stamp[i]=++cache_age;return &thumb_cache[i];
        }
    }
    return NULL;
}

static bool source_unchanged(const Thumbnail *thumb)
{
    struct stat info;
    return !stat(thumb->path,&info) && S_ISREG(info.st_mode) && info.st_size>=0 &&
        (uint64_t)info.st_size==thumb->bytes && (int64_t)info.st_mtime==thumb->date;
}
static bool thumb_dir_ready(void)
{
    struct stat info;
    return *thumb_disk && (mkdir(thumb_disk,0777)==0 ||
        (errno==EEXIST && stat(thumb_disk,&info)==0 && S_ISDIR(info.st_mode)));
}
/* Called on the main thread through Settings, where a gallery worker may
 * still be cancelling. Never race it or block the UI on its decode. */
bool media_cache_inventory(size_t *count,uint64_t *bytes)
{
    *count=0;*bytes=0;
    if(!*thumb_disk || active)return false;
    DIR *dir=opendir(thumb_disk);
    if(!dir)return errno==ENOENT;
    bool ok=true;
    for(;;) {
        errno=0;
        struct dirent *entry=readdir(dir);
        if(!entry){if(errno)ok=false;break;}
        if(!td_known_name(entry->d_name))continue;
        char path[768];struct stat info;
        const int n=snprintf(path,sizeof(path),"%s/%s",thumb_disk,entry->d_name);
        if(n<=0 || (size_t)n>=sizeof(path) || stat(path,&info)){ok=false;continue;}
        if(S_ISREG(info.st_mode) && info.st_size>=0){
            ++*count;*bytes+=(uint64_t)info.st_size;
        }
    }
    closedir(dir);
    return ok;
}
static int thumb_group(const char *name){return td_known_name(name)?4:-1;}
bool media_cache_slice(CcCacheSweep *s,int group)
{
    if(active)return false;
    cc_cache_sweep_step(s,thumb_disk,group,thumb_group,8);
    if(group==4 && s->done && s->removed){
        memset(thumb_cache,0,sizeof(thumb_cache));memset(thumbnail,0,sizeof(thumbnail));
        memset(cache_stamp,0,sizeof(cache_stamp));cache_age=0;requested=SIZE_MAX;++revision;
    }
    return true;
}
bool media_cache_clear(void)
{
    if(!*thumb_disk || active)return false;
    DIR *dir=opendir(thumb_disk);
    if(!dir && errno!=ENOENT)return false;
    bool ok=true;
    if(dir) {
        for(;;) {
            errno=0;
            struct dirent *entry=readdir(dir);
            if(!entry){if(errno)ok=false;break;}
            if(!td_known_name(entry->d_name))continue;
            char path[768];struct stat info;
            const int n=snprintf(path,sizeof(path),"%s/%s",thumb_disk,entry->d_name);
            if(n<=0 || (size_t)n>=sizeof(path) || stat(path,&info) ||
               !S_ISREG(info.st_mode) || remove(path)){ok=false;}
        }
        closedir(dir);
    }
    memset(thumb_cache,0,sizeof(thumb_cache));
    memset(thumbnail,0,sizeof(thumbnail));
    memset(cache_stamp,0,sizeof(cache_stamp));
    cache_age=0;requested=SIZE_MAX;++revision;
    return ok;
}

static void load_preview(void)
{
    decoded_width=decoded_height=decoded_width_drc=decoded_height_drc=0;
    const bool disk_ready=thumb_dir_ready();
    if(job_detail)decode_image(preview_path,decoded,MEDIA_WIDTH,MEDIA_HEIGHT,&decoded_width,&decoded_height);
    if(job_detail && preview_path_drc[0] && !atomic_load(&stop_preview))
        decode_image(preview_path_drc,decoded_drc,CAPTURE_DRC_W,CAPTURE_DRC_H,
                     &decoded_width_drc,&decoded_height_drc);
    size_t priority=0;
    for(size_t i=0;i<THUMB_SLOTS;++i)
        if(!strcmp(neighbor_entries[i].path,preview_path)){priority=i;break;}
    for (size_t n = 0; n < THUMB_SLOTS; ++n) {
        const size_t i=(priority+n)%THUMB_SLOTS;
        Thumbnail *thumb = &pending_thumbnails[i];
        const MediaItem *entry=&neighbor_entries[i];
        thumb->w = thumb->h = thumb->attempts = thumb->duration = thumb->source_w = thumb->source_h = 0;
        strcpy(thumb->path,entry->path);
        thumb->bytes=entry->bytes;thumb->date=entry->date;
        if (!*thumb->path || atomic_load(&stop_preview)) continue;
        if(n && cc_runtime_pressure())OSSleepTicks(OSMillisecondsToTicks(55));
        if(atomic_load(&stop_preview))break;
        bool reused = false;
        for (size_t j = 0; j < THUMB_SLOTS; ++j) {
            if(!thumbnail_matches(&job_cache[j],entry))continue;
            thumb->attempts=job_cache[j].attempts;
            if((job_cache[j].w && job_cache[j].h) || (job_cache[j].duration && !strncmp(media_mime(entry->name),"audio/",6))){
                *thumb=job_cache[j];
                reused=true;
            } else if(thumb->attempts>=2)reused=true;
            break;
        }
        bool disk_hit=false;
        if(!reused && disk_ready && source_unchanged(thumb)) {
            disk_hit=td_decode_info(thumb_disk,thumb->path,thumb->bytes,thumb->date,
                thumb->pixels,&thumb->w,&thumb->h,&thumb->duration,&thumb->source_w,&thumb->source_h);
            reused=disk_hit;
        }
        if (!reused && decoded_width && decoded_height && !strcmp(thumb->path,preview_path)) {
            unsigned w=THUMB_W,h=decoded_height*THUMB_W/decoded_width;
            if (h>THUMB_H) {h=THUMB_H;w=decoded_width*THUMB_H/decoded_height;}
            thumb->w=w?w:1;thumb->h=h?h:1;
            for (unsigned y=0;y<thumb->h;++y)
                for (unsigned x=0;x<thumb->w;++x)
                    thumb->pixels[y*thumb->w+x]=decoded[
                        (y*decoded_height/thumb->h)*decoded_width+x*decoded_width/thumb->w];
        } else if (!reused) {
            ++thumb->attempts;
            const char *mime=media_mime(entry->name);
            if(!strncmp(mime,"video/",6))
                video_thumbnail_info(thumb->path,thumb->pixels,THUMB_W,THUMB_H,&thumb->w,&thumb->h,&stop_preview,
                    &thumb->duration,&thumb->source_w,&thumb->source_h);
            else if(!strncmp(mime,"audio/",6)) {
                unsigned unused_w=0,unused_h=0;
                video_thumbnail_info(thumb->path,thumb->pixels,THUMB_W,THUMB_H,&unused_w,&unused_h,&stop_preview,
                    &thumb->duration,&thumb->source_w,&thumb->source_h);
                thumbnail_music_art(thumb);
            }
            else if(!job_detail || strcmp(thumb->path,preview_path))
                decode_image(thumb->path,thumb->pixels,THUMB_W,THUMB_H,&thumb->w,&thumb->h);
        }
        if(!atomic_load(&stop_preview)) {
            // Publish the usable image immediately; avoid waiting for SD write.
            atomic_fetch_or(&thumb_ready,1u<<i);
            if(!reused && !disk_hit && disk_ready && ((thumb->w && thumb->h) || (thumb->duration && !strncmp(media_mime(entry->name),"audio/",6))) && source_unchanged(thumb))
                td_encode_info(thumb_disk,thumb->path,thumb->bytes,thumb->date,thumb->pixels,thumb->w,thumb->h,
                    thumb->duration,thumb->source_w,thumb->source_h);
        }
    }
}

static void scan_sources(MediaSource wanted)
{
    if(wanted!=MEDIA_SOURCE_CAPTURES)scan(inbox,0,true);
    if(wanted!=MEDIA_SOURCE_RECEIVED)scan(screenshots,5,false);
}

static void *run(void *unused)
{
    (void)unused;
    OSSetThreadAffinity(OSGetCurrentThread(),OS_THREAD_ATTRIB_AFFINITY_CPU0|OS_THREAD_ATTRIB_AFFINITY_CPU2);
    if (scanning) {
        scan_count = 0;
        media_counter_reset(&scan_inventory);
        scan_sources(MEDIA_SOURCE_ALL);
        media_counter_finish(&scan_inventory);
        scan_count=group_captures(scanned,scan_count);
        qsort(scanned, scan_count, sizeof(scanned[0]), by_date);
    } else load_preview();
    atomic_store(&done, true);
    return NULL;
}

static bool next(void)
{
    const uint64_t ms=OSTicksToMilliseconds(OSGetSystemTime());
    if (active || preview_deferred || !media_visible || !media_launch_ready(ms)) return false;
    scanning = scan_again;
    if (scanning) {
        scan_again = false;
        scan_filter=current_filter;
        scan_source=source;
        atomic_store(&refresh_inbox,false);
    } else if (selected < entry_count && (requested != selected || (!preview_wants_detail && loaded_first!=media_grid_request()))) {
        requested = selected;
        job_detail=preview_wants_detail;
        strcpy(preview_path, entries[selected].path);
        strcpy(preview_path_drc,entries[selected].drc_path);
        const size_t first = preview_wants_detail?media_first_visible():media_grid_request();
        loaded_first=first;
        for (size_t i = 0; i < THUMB_SLOTS; ++i) {
            size_t index = i < MEDIA_GRID_PAGE ? first + i :
                i == MEDIA_GRID_PAGE ? (first ? first - 1 : entry_count) : first + MEDIA_GRID_PAGE;
            if (index < entry_count) neighbor_entries[i]=entries[index];
            else neighbor_entries[i]=(MediaItem){0};
        }
    } else return false;
    memcpy(job_cache,thumbnail,sizeof(job_cache));
    if(!scanning)for(size_t i=0;i<THUMB_SLOTS;++i){
        // Snapshot one matching cache entry per desired path before starting
        // the worker, avoiding concurrent writes while it reads.
        const Thumbnail *cached=cached_thumbnail(&neighbor_entries[i]);
        if(cached)job_cache[i]=*cached;
        else {
            memset(&job_cache[i],0,sizeof(job_cache[i]));
            for(size_t j=0;j<THUMB_SLOTS;++j)if(thumbnail_matches(&thumbnail[j],&neighbor_entries[i])){
                job_cache[i]=thumbnail[j];break;
            }
        }
    }
    atomic_store(&thumb_ready,0);
    atomic_store(&stop_preview,false);
    atomic_store(&done, false);
    pthread_attr_t attr;
    if (!pthread_attr_init(&attr)) {
        if (!pthread_attr_setstacksize(&attr,512*1024))
            active=pthread_create(&worker,&attr,run,NULL)==0;
        pthread_attr_destroy(&attr);
    }
    media_launch_result(active,ms);
    if(active)home_menu_protect();
    else if(scanning)scan_again=true;
    else requested=SIZE_MAX;
    return true;
}

static void list_media(MediaSource selected_source,unsigned filter)
{
    media_close_folder();
    viewport_first=SIZE_MAX;
    atomic_store(&stop_preview,true);
    reset_media_worker_retry();
    open_received=single_received=false;
    current_filter=filter<MEDIA_FILTER_COUNT?filter:MEDIA_ANY;
    source=selected_source;
    ++revision;
    media_clear_marks();
    scan_again = true;
    entry_count = selected = width = height = width_drc = height_drc = 0;
    requested = SIZE_MAX;
}

void media_list(bool list_captures) {list_media(list_captures?MEDIA_SOURCE_CAPTURES:MEDIA_SOURCE_ALL,MEDIA_ANY);}
void media_list_filtered(MediaSource selected_source,unsigned filter){list_media(selected_source,filter);}
unsigned media_filter(void){return current_filter;}
MediaSource media_source(void){return source;}
void media_list_received_images(void) {list_media(MEDIA_SOURCE_RECEIVED,MEDIA_ANY);}

bool media_open_received(const MediaItem *item)
{
    struct stat info;
    if (!item || !item->path[0] || stat(item->path,&info)!=0 || !S_ISREG(info.st_mode) ||
        (strncmp(media_mime(item->name),"image/",6) && !media_playable(item->name))) return false;
    atomic_store(&stop_preview,true);
    reset_media_worker_retry();
    /* Copy before retiring the old folder list, even if the input aliases it. */
    received_item = *item;
    media_close_folder();
    received_item.bytes=info.st_size>0?(uint64_t)info.st_size:0;
    received_item.date=info.st_mtime;
    entry_count = selected = width = height = width_drc = height_drc = 0;
    open_received = single_received = true;
    return true;
}

bool media_folder_view(void){return folder_entries!=NULL;}
void media_close_folder(void)
{
    if(!folder_entries)return;
    /* Workers read the job's independent path/neighbor snapshots, never this
       array; discard their publication before releasing the browser list. */
    atomic_store(&stop_preview,true);
    free(folder_entries);
    folder_entries=NULL;entries=gallery_entries;
    entry_count=selected=width=height=width_drc=height_drc=0;
    requested=SIZE_MAX;scan_again=open_received=single_received=false;
    media_clear_marks();++revision;
}
bool media_open_folder(MediaItem *items,size_t count,size_t index)
{
    if(!items||!count||index>=count)return false;
    media_close_folder();
    atomic_store(&stop_preview,true);
    reset_media_worker_retry();
    media_clear_marks();
    folder_entries=entries=items;
    entry_count=count;selected=index;
    width=height=width_drc=height_drc=0;
    requested=loaded_first=viewport_first=SIZE_MAX;
    open_received=scan_again=false;single_received=true;
    source=MEDIA_SOURCE_RECEIVED;current_filter=MEDIA_ANY;
    ++revision;
    return true;
}

void media_set_visible(bool visible)
{
    if(media_visible==visible)return;
    media_visible=visible;
    if(visible)reset_media_worker_retry();
    else if(active) {
        if(scanning)scan_again=true;
        else requested=SIZE_MAX;
        atomic_store(&stop_preview,true);
    }
}

void media_set_detail(bool detail)
{
    if(preview_wants_detail==detail)return;
    preview_wants_detail=detail;viewport_first=SIZE_MAX;
    width=height=0;
    requested=SIZE_MAX;
    reset_media_worker_retry();
    if(active && !scanning)atomic_store(&stop_preview,true);
}

void media_defer_preview(bool deferred)
{
    if(preview_deferred==deferred)return;
    preview_deferred=deferred;
    if(deferred && active) {
        if(scanning)scan_again=true;
        else requested=SIZE_MAX;
        atomic_store(&stop_preview,true);
    }
}

bool media_tick(void)
{
    bool changed=false;
    if(active && !scanning) {
        const unsigned ready=atomic_exchange(&thumb_ready,0);
        if(!atomic_load(&stop_preview))for(size_t i=0;i<THUMB_SLOTS;++i) {
            if(ready&(1u<<i)){thumbnail[i]=pending_thumbnails[i];cache_thumbnail(&thumbnail[i]);changed=true;}
        }
        if(changed)++revision;
    }
    if (active && atomic_load(&done)) {
        changed=true;
        pthread_join(worker, NULL);
        active = false;
        if(!scanning && !atomic_load(&stop_preview)) {
            const unsigned ready=atomic_exchange(&thumb_ready,0);
            for(size_t i=0;i<THUMB_SLOTS;++i)
                if(ready&(1u<<i)){thumbnail[i]=pending_thumbnails[i];cache_thumbnail(&thumbnail[i]);}
        }
        if (!scan_again && !open_received) {
            if (scanning && !atomic_load(&stop_preview)) {
                inventory=scan_inventory.counts;inventory_ready=true;
                size_t keep = 0;
                for (size_t i = 0; selected < entry_count && i < scan_count; ++i)
                    if (!strcmp(entries[selected].path, scanned[i].path) ||
                        !strcmp(entries[selected].path, scanned[i].drc_path) ||
                        (entries[selected].drc_path[0] && !strcmp(entries[selected].drc_path,scanned[i].path))) { keep = i; break; }
                bool next_marks[MEDIA_LIMIT] = {0};
                size_t preserved = 0;
                for (size_t i = 0; marked && i < scan_count; ++i)
                    for (size_t j = 0; j < entry_count; ++j)
                        if (marks[j] && !strcmp(entries[j].path, scanned[i].path)) {
                            next_marks[i] = true;
                            ++preserved;
                            break;
                        }
                memcpy(marks, next_marks, sizeof(marks));
                marked = preserved;
                memcpy(entries, scanned, scan_count * sizeof(*scanned));
                entry_count = scan_count;
                selected = keep;
                ++revision;
                requested = SIZE_MAX;
                width = height = width_drc = height_drc = 0;
            } else if (!scanning && selected == requested && !atomic_load(&stop_preview)) {
                width = decoded_width;
                height = decoded_height;
                width_drc=decoded_width_drc;height_drc=decoded_height_drc;
                uint32_t *old=preview;preview=decoded;decoded=old;
                old=preview_drc;preview_drc=decoded_drc;decoded_drc=old;
                /* Retry each failed item once, not indefinitely; successful
                 * slots stay cached when the next worker starts. */
                for(size_t i=0;i<THUMB_SLOTS;++i) {
                    if(neighbor_entries[i].path[0] && !thumbnail[i].w &&
                       !(thumbnail[i].duration && !strncmp(media_mime(neighbor_entries[i].name),"audio/",6)) &&
                       thumbnail_matches(&thumbnail[i],&neighbor_entries[i]) && thumbnail[i].attempts==1) {
                        requested=SIZE_MAX;break;
                    }
                }
                /* Published dimensions belong to this selection. */
                ++revision;
            }
        }
    }
    if (!active && open_received) {
        open_received = false;
        scan_again=false;
        source=MEDIA_SOURCE_RECEIVED;
        current_filter=MEDIA_ANY;
        media_clear_marks();
        entries[0] = received_item;
        entry_count = 1;
        selected = width = height = width_drc = height_drc = 0;
        requested = SIZE_MAX;
        ++revision;
        changed = true;
    }
    if (media_visible && !preview_deferred && !single_received &&
        atomic_load(&refresh_inbox) && !active && !scan_again && !worker_failed) {
        scan_again = true;
        reset_media_worker_retry();
        changed = true;
    }
    return next() || changed;
}

void media_invalidate_inbox(void) { atomic_store(&refresh_inbox,true); }

bool media_loading(void) {
    return media_visible && !preview_deferred &&
        (active || (!worker_failed && (scan_again || (selected<entry_count && requested!=selected))));
}
bool media_work_active(void){return active;}
bool media_read_failed(void){return worker_failed;}
bool media_captures(void) { return source==MEDIA_SOURCE_CAPTURES; }
size_t media_count(void) { return entry_count; }
bool media_menu_count(MediaSource wanted,unsigned filter,size_t *count)
{
    if(!count || !inventory_ready)return false;
    if(wanted==source && filter==current_filter && !single_received && !scan_again && !(active&&scanning)){
        *count=entry_count;return true;
    }
    if(!media_counter_get(&inventory,wanted,filter,count))return false;
    if(*count>MEDIA_LIMIT)*count=MEDIA_LIMIT;
    return true;
}
const MediaItem *media_item(size_t index) { return index < entry_count ? &entries[index] : NULL; }
bool media_screen_file(size_t index,bool drc,MediaItem *file)
{
    const MediaItem *base=media_item(index);
    if(!base || !file)return false;
    *file=*base;
    if(drc && base->drc_path[0]) {
        snprintf(file->path,sizeof(file->path),"%s",base->drc_path);
        snprintf(file->name,sizeof(file->name),"%s",base->drc_name);
        file->bytes=base->drc_bytes;file->date=base->drc_date;
        file->screen=MEDIA_SCREEN_DRC;
    }
    file->drc_path[0]=0;file->drc_name[0]=0;
    return true;
}
void media_select(size_t index)
{
    if (index >= entry_count || index == selected) return;
    reset_media_worker_retry();
    const bool same_page=!preview_wants_detail && index/MEDIA_GRID_PAGE==selected/MEDIA_GRID_PAGE;
    if(same_page && requested==selected)requested=index;
    else if(active && !scanning) {
        atomic_store(&stop_preview,true);
        requested=SIZE_MAX;
    }
    selected = index;
    ++revision;
    width = height = width_drc = height_drc = 0;
}
size_t media_first_visible(void) { return selected / MEDIA_GRID_PAGE * MEDIA_GRID_PAGE; }
size_t media_selected(void) { return selected; }
const uint32_t *media_preview(unsigned *w, unsigned *h)
{
    *w = width;
    *h = height;
    return width && height ? preview : NULL;
}
const uint32_t *media_drc_preview(unsigned *w,unsigned *h)
{
    *w=width_drc;*h=height_drc;
    return width_drc && height_drc?preview_drc:NULL;
}
bool media_thumbnail_pending(size_t index)
{
    if(index>=entry_count || worker_failed || preview_deferred)return false;
    const MediaItem *entry=&entries[index];
    for(size_t i=0;i<THUMB_SLOTS;++i)if(thumbnail_matches(&thumbnail[i],entry)){
        return !thumbnail[i].w && thumbnail[i].attempts<2 &&
            !(thumbnail[i].duration && !strncmp(media_mime(entry->name),"audio/",6)) && media_loading();
    }
    const Thumbnail *cached=cached_thumbnail(entry);
    if(cached && (cached->w || cached->attempts>=2 ||
        (cached->duration && !strncmp(media_mime(entry->name),"audio/",6))))return false;
    return media_loading();
}

const uint32_t *media_thumbnail(size_t index, unsigned *w, unsigned *h)
{
    *w = *h = 0;
    if (index >= entry_count) return NULL;
    for(size_t i=0;i<THUMB_SLOTS;++i)if(thumbnail[i].w && thumbnail_matches(&thumbnail[i],&entries[index])) {
        *w=thumbnail[i].w;*h=thumbnail[i].h;return thumbnail[i].pixels;
    }
    const Thumbnail *cached=cached_thumbnail(&entries[index]);
    if(cached && cached->w && cached->h){*w=cached->w;*h=cached->h;return cached->pixels;}
    return NULL;
}

void media_metadata(size_t index,unsigned *duration,unsigned *w,unsigned *h)
{
    *duration=*w=*h=0;
    if(index>=entry_count)return;
    const Thumbnail *meta=NULL;
    for(size_t i=0;i<THUMB_SLOTS;++i)
        if(thumbnail_matches(&thumbnail[i],&entries[index])){meta=&thumbnail[i];break;}
    if(!meta)meta=cached_thumbnail(&entries[index]);
    if(meta){*duration=meta->duration;*w=meta->source_w;*h=meta->source_h;}
}

static void *bookmark_run(void *unused)
{
    (void)unused;
    OSSetThreadAffinity(OSGetCurrentThread(),OS_THREAD_ATTRIB_AFFINITY_CPU0|OS_THREAD_ATTRIB_AFFINITY_CPU2);
    if(bookmark_job.write) {
        struct stat st;
        if(resume_dir[0] && (!mkdir(resume_dir,0777) ||
           (errno==EEXIST && !stat(resume_dir,&st) && S_ISDIR(st.st_mode)))) {
            if(resume_read(resume_dir,&bookmark_job.item)!=resume_value(bookmark_job.position,bookmark_job.duration))
                resume_write(resume_dir,&bookmark_job.item,bookmark_job.position,bookmark_job.duration);
        }
    } else bookmark_result=resume_read(resume_dir,&bookmark_job.item);
    atomic_store(&bookmark_done,true);
    return NULL;
}
static void bookmark_schedule(BookmarkJob job)
{
    /* Coalesce outdated unanswered lookups, preserving write-before-read order. */
    if(!job.write)for(unsigned i=0;i<bookmark_count;){
        if(!bookmark_queue[i].write){
            memmove(bookmark_queue+i,bookmark_queue+i+1,(--bookmark_count-i)*sizeof(*bookmark_queue));
        }else ++i;
    }
    if(bookmark_count<RESUME_QUEUE)bookmark_queue[bookmark_count++]=job;
    else if(!job.write)bookmark_busy=false;
}
bool media_resume_tick(void)
{
    bool changed=false;
    if(bookmark_running && atomic_load(&bookmark_done)) {
        pthread_join(bookmark_worker,NULL);bookmark_running=false;
        if(!bookmark_job.write && bookmark_job.generation==bookmark_generation) {
            bookmark_busy=false;resume_offer=bookmark_result;changed=true;
        }
    }
    if(!bookmark_running && bookmark_count) {
        bookmark_job=bookmark_queue[0];bookmark_result=0;
        atomic_store(&bookmark_done,false);
        pthread_attr_t attr;
        if(!pthread_attr_init(&attr)) {
            if(!pthread_attr_setstacksize(&attr,128*1024))
                bookmark_running=pthread_create(&bookmark_worker,&attr,bookmark_run,NULL)==0;
            pthread_attr_destroy(&attr);
        }
        memmove(bookmark_queue,bookmark_queue+1,(--bookmark_count)*sizeof(*bookmark_queue));
        if(!bookmark_running && !bookmark_job.write && bookmark_job.generation==bookmark_generation) {
            bookmark_busy=false;changed=true;
        }
    }
    return changed;
}
void media_resume_lookup(const MediaItem *item)
{
    if(!item || !item->path[0] || !resume_dir[0])return;
    bookmark_busy=true;resume_offer=0;
    bookmark_schedule((BookmarkJob){.item=*item,.generation=++bookmark_generation});
}
bool media_resume_pending(void){return resume_offer>0;}
bool media_resume_busy(void){return bookmark_busy;}
int media_resume_position(void){return resume_offer;}
void media_resume_offer(int position)
{
    resume_offer=position>0?position:0;
    bookmark_busy=false;++bookmark_generation;
}
void media_resume_store(const MediaItem *item,int position,int duration)
{
    if(!item || !resume_dir[0] || duration<=0)return;
    bookmark_schedule((BookmarkJob){.item=*item,.position=position,.duration=duration,.write=true});
}

void media_shutdown(void)
{
    /* Pending bookmarks are tiny, finish them only after stopping UI. */
    while(bookmark_running || bookmark_count) {
        if(bookmark_running){pthread_join(bookmark_worker,NULL);bookmark_running=false;}
        media_resume_tick();
    }
    atomic_store(&stop_preview,true);
    if (active) pthread_join(worker, NULL);
    active = false;
    media_close_folder();
}

bool media_toggle(size_t index)
{
    if (folder_entries || index >= entry_count) return false;
    ++revision;
    marks[index] = !marks[index];
    if (marks[index]) ++marked;
    else --marked;
    return marks[index];
}

bool media_marked(size_t index) { return !folder_entries && index < entry_count && marks[index]; }
size_t media_mark_count(void) { return marked; }
unsigned media_revision(void) { return revision; }

void media_clear_marks(void)
{
    if (marked) ++revision;
    memset(marks, 0, sizeof(marks));
    marked = 0;
}

size_t media_delete_selection(bool visible_drc)
{
    /* Browser-origin files are deleted only by its existing removable policy. */
    if(folder_entries)return 0;
    size_t removed = 0;
    for (size_t i = 0; i < entry_count; ++i) {
        if(!(marked ? marks[i] : i==selected))continue;
        const char *path=!marked && visible_drc && entries[i].drc_path[0]?entries[i].drc_path:entries[i].path;
        if(send_queue_uses_file(path))continue;
        if (!entries[i].capture) drive_invalidate_received();
        if (remove(path) == 0) {
            if (!entries[i].capture) { char receipt[700]; receipt_path(receipt,entries[i].path); remove(receipt); }
            ++removed;
        }
    }
    list_media(source,current_filter);
    return removed;
}
