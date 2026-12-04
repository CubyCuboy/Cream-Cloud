#include "media.h"
#include "send_queue.h"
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

enum { MEDIA_LIMIT = 512 };
static char inbox[300], screenshots[300];
static MediaItem entries[MEDIA_LIMIT], scanned[MEDIA_LIMIT];
static size_t entry_count, scan_count, selected, requested;
static bool marks[MEDIA_LIMIT];
static size_t marked;
static unsigned revision;
static uint32_t preview[MEDIA_WIDTH * MEDIA_HEIGHT], decoded[MEDIA_WIDTH * MEDIA_HEIGHT];
static unsigned width, height, decoded_width, decoded_height;
enum { THUMB_W = 168, THUMB_H = 106 };
typedef struct { char path[600]; unsigned w, h; uint32_t pixels[THUMB_W * THUMB_H]; } Thumbnail;
static Thumbnail thumbnail[3], pending_thumbnails[3];
static char neighbor_paths[3][600];
static pthread_t worker;
static atomic_bool done;
static bool active, scanning, captures, scan_again;
static atomic_bool refresh_inbox;
static bool images_only, scan_images_only;
static char scan_path[300], preview_path[600];

void media_init(const char *mount)
{
    if (!mount || !*mount) return;
    snprintf(inbox, sizeof(inbox), "%s/creamcloud-multimedia", mount);
    snprintf(screenshots, sizeof(screenshots), "%s/wiiu/screenshots", mount);
}

const char *media_mime(const char *name)
{
    const char *extension = strrchr(name, '.');
    if (!extension) return "application/octet-stream";
    const struct { const char *extension, *mime; } formats[] = {
        {".png", "image/png"}, {".jpg", "image/jpeg"}, {".jpeg", "image/jpeg"}, {".bmp", "image/bmp"},
        {".gif", "image/gif"}, {".webp", "image/webp"}, {".mp4", "video/mp4"}, {".mp3", "audio/mpeg"},
        {".txt", "text/plain"}, {".pdf", "application/pdf"}, {".zip", "application/zip"}
    };
    for (size_t i = 0; i < sizeof(formats) / sizeof(formats[0]); ++i)
        if (!strcasecmp(extension, formats[i].extension)) return formats[i].mime;
    return "application/octet-stream";
}

static void receipt_path(char out[700],const char *path)
{
    snprintf(out,700,"%s/.receipts/%s",inbox,strrchr(path,'/')+1);
}

static pthread_mutex_t history_lock = PTHREAD_MUTEX_INITIALIZER;

static void record_event(const char *event,const char *name,const char *origin,const char *channel,const char *destination)
{
    if (!inbox[0]) return;
    mkdir(inbox,0777);
    char path[440];
    snprintf(path,sizeof(path),"%s/.transferencias.tsv",inbox);
    pthread_mutex_lock(&history_lock);
    FILE *file=fopen(path,"a");
    if (file) {
        fprintf(file,"%lld",(long long)time(NULL));
        const char *fields[]={event,name,origin,channel,destination};
        for (unsigned i=0;i<5;++i) {
            fputc('\t',file);
            for (const char *p=fields[i];*p;++p) fputc((unsigned char)*p<32 ? ' ' : *p,file);
        }
        fputc('\n',file);
        fclose(file);
    }
    pthread_mutex_unlock(&history_lock);
}

void media_record_send(const char *path,const char *name,const char *channel,const char *destination,bool offered)
{
    char origin[180]="Wii U";
    if (!strncmp(path,inbox,strlen(inbox)) && path[strlen(inbox)]=='/') {
        char receipt[700],line[110];
        receipt_path(receipt,path);
        FILE *meta=fopen(receipt,"r");
        if (meta && fgets(line,sizeof(line),meta) && fgets(line,sizeof(line),meta)) {
            line[strcspn(line,"\r\n")]=0;
            if (*line) snprintf(origin,sizeof(origin),"Wii U (recibido de %s)",line);
        }
        if (meta) fclose(meta);
    }
    record_event(offered ? "Ofrecido" : "Enviado",name,origin,channel,destination);
}

bool media_store(const char *part, const char *name, const char *digest,const char *origin,const char *channel)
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
        record_event("Recibido",name,origin,channel,"Wii U");
        return true;
    }
    FILE *meta = fopen(receipt,"wb");
    if (!meta) return false;
    bool written = fprintf(meta,"%s\n%.*s\n",channel,(int)strcspn(origin,"\r\n"),origin) >= 0;
    if (fclose(meta) || !written || (!exists && rename(part,path))) { remove(receipt); return false; }
    record_event("Recibido",name,origin,channel,"Wii U");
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

static void scan(const char *directory, unsigned depth)
{
    DIR *dir = opendir(directory);
    if (!dir) return;
    struct dirent *entry;
    while ((entry = readdir(dir))) {
        if (entry->d_name[0] == '.') continue;
        MediaItem item = {0};
        int n = snprintf(item.path, sizeof(item.path), "%s/%s", directory, entry->d_name);
        if (n < 0 || (size_t)n >= sizeof(item.path)) continue;
        struct stat st;
        if (stat(item.path, &st) != 0) continue;
        if (depth && S_ISDIR(st.st_mode)) { scan(item.path, depth - 1); continue; }
        if (!S_ISREG(st.st_mode) || (strcmp(scan_path, inbox) && !has_preview(entry->d_name))) continue;
        const char *name = entry->d_name;
        if (!strcmp(directory, inbox)) {
            size_t digest_length = strspn(name, "0123456789abcdef");
            if ((digest_length == 64 || digest_length == 16) && name[digest_length] == '_')
                name += digest_length + 1;
        }
        snprintf(item.name, sizeof(item.name), "%.159s", name);
        if (scan_images_only && strncmp(media_mime(name),"image/",6)) continue;
        item.date = st.st_mtime;
        if (!strcmp(directory,inbox)) {
            char receipt[700];
            receipt_path(receipt,item.path);
            FILE *meta = fopen(receipt,"rb");
            if (meta) {
                if (fgets(item.channel,sizeof(item.channel),meta)) item.channel[strcspn(item.channel,"\r\n")] = 0;
                if (fgets(item.origin,sizeof(item.origin),meta)) item.origin[strcspn(item.origin,"\r\n")] = 0;
                fclose(meta);
            }
        }
        if (scan_count < MEDIA_LIMIT) scanned[scan_count++] = item;
        else {
            size_t oldest = 0;
            for (size_t i = 1; i < scan_count; ++i)
                if (by_date(&scanned[i], &scanned[oldest]) > 0) oldest = i;
            if (by_date(&item, &scanned[oldest]) < 0) scanned[oldest] = item;
        }
    }
    closedir(dir);
}

static void decode_image(const char *path, uint32_t *out, unsigned max_w, unsigned max_h,
                         unsigned *out_w, unsigned *out_h)
{
    *out_w = *out_h = 0;
    if (!has_preview(path)) return;
    int w, h, channels;
    unsigned char *pixels = stbi_load(path, &w, &h, &channels, 4);
    if (!pixels) return;
    unsigned rw = max_w, rh = (unsigned)h * max_w / (unsigned)w;
    if (rh > max_h) { rh = max_h; rw = (unsigned)w * max_h / (unsigned)h; }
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

static void load_preview(void)
{
    decode_image(preview_path, decoded, MEDIA_WIDTH, MEDIA_HEIGHT, &decoded_width, &decoded_height);
    for (size_t i = 0; i < 3; ++i) {
        Thumbnail *thumb = &pending_thumbnails[i];
        thumb->w = thumb->h = 0;
        strcpy(thumb->path, neighbor_paths[i]);
        if (!*thumb->path) continue;
        bool reused = false;
        for (size_t j = 0; j < 3; ++j) {
            if (strcmp(thumb->path, thumbnail[j].path)) continue;
            *thumb = thumbnail[j];
            reused = true;
            break;
        }
        if (!reused) decode_image(thumb->path, thumb->pixels, THUMB_W, THUMB_H, &thumb->w, &thumb->h);
    }
}

static void *run(void *unused)
{
    (void)unused;
    if (scanning) {
        scan_count = 0;
        scan(scan_path, strcmp(scan_path, inbox) ? 5 : 0);
        qsort(scanned, scan_count, sizeof(scanned[0]), by_date);
    } else load_preview();
    atomic_store(&done, true);
    return NULL;
}

static void next(void)
{
    if (active) return;
    scanning = scan_again;
    if (scanning) {
        scan_again = false;
        scan_images_only = images_only;
        if (!captures) atomic_store(&refresh_inbox, false);
        strcpy(scan_path, captures ? screenshots : inbox);
    } else if (selected < entry_count && requested != selected) {
        requested = selected;
        strcpy(preview_path, entries[selected].path);
        for (size_t i = 0; i < 3; ++i) {
            size_t index = media_first_visible() + i;
            if (index < entry_count) strcpy(neighbor_paths[i],entries[index].path);
            else neighbor_paths[i][0] = 0;
        }
    } else return;
    atomic_store(&done, false);
    active = pthread_create(&worker, NULL, run, NULL) == 0;
}

static void list_media(bool list_captures,bool only_images)
{
    images_only = only_images;
    captures = list_captures;
    ++revision;
    media_clear_marks();
    scan_again = true;
    entry_count = selected = width = height = 0;
    requested = MEDIA_LIMIT;
    next();
}

void media_list(bool list_captures) { list_media(list_captures,false); }
void media_list_received_images(void) { list_media(false,true); }

bool media_tick(void)
{
    bool changed = active && atomic_load(&done);
    if (changed) {
        pthread_join(worker, NULL);
        active = false;
        if (!scan_again) {
            if (scanning) {
                size_t keep = 0;
                for (size_t i = 0; selected < entry_count && i < scan_count; ++i)
                    if (!strcmp(entries[selected].path, scanned[i].path)) { keep = i; break; }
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
                requested = MEDIA_LIMIT;
                width = height = 0;
            } else if (selected == requested) {
                width = decoded_width;
                height = decoded_height;
                memcpy(preview, decoded, (size_t)width * height * sizeof(*preview));
                memcpy(thumbnail,pending_thumbnails,sizeof(thumbnail));
            }
        }
    }
    if (!captures && atomic_load(&refresh_inbox) && !active) { scan_again = true; changed = true; }
    next();
    return changed;
}

bool media_loading(void) { return active || scan_again; }
bool media_captures(void) { return captures; }
size_t media_count(void) { return entry_count; }
const MediaItem *media_item(size_t index) { return index < entry_count ? &entries[index] : NULL; }
void media_select(size_t index)
{
    if (index >= entry_count || index == selected) return;
    selected = index;
    ++revision;
    width = height = 0;
    next();
}
size_t media_first_visible(void) { return selected ? selected-1 : 0; }
size_t media_selected(void) { return selected; }
const uint32_t *media_preview(unsigned *w, unsigned *h)
{
    *w = width;
    *h = height;
    return width && height ? preview : NULL;
}
const uint32_t *media_thumbnail(size_t index, unsigned *w, unsigned *h)
{
    *w = *h = 0;
    if (index >= entry_count) return NULL;
    for (size_t i = 0; i < 3; ++i) if (!strcmp(entries[index].path,thumbnail[i].path)) {
        *w = thumbnail[i].w;
        *h = thumbnail[i].h;
        return *w && *h ? thumbnail[i].pixels : NULL;
    }
    return NULL;
}

void media_shutdown(void)
{
    if (active) pthread_join(worker, NULL);
    active = false;
}

bool media_toggle(size_t index)
{
    if (index >= entry_count) return false;
    ++revision;
    marks[index] = !marks[index];
    if (marks[index]) ++marked;
    else --marked;
    return marks[index];
}

bool media_marked(size_t index) { return index < entry_count && marks[index]; }
size_t media_mark_count(void) { return marked; }
unsigned media_revision(void) { return revision; }

void media_clear_marks(void)
{
    if (marked) ++revision;
    memset(marks, 0, sizeof(marks));
    marked = 0;
}

size_t media_delete_selection(void)
{
    size_t removed = 0;
    for (size_t i = 0; i < entry_count; ++i) {
        if (!(marked ? marks[i] : i == selected) || send_queue_uses_file(entries[i].path)) continue;
        if (remove(entries[i].path) == 0) {
            if (!captures) { char receipt[700]; receipt_path(receipt,entries[i].path); remove(receipt); }
            ++removed;
        }
    }
    list_media(captures,images_only);
    return removed;
}
