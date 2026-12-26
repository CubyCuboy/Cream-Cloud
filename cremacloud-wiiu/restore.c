#include "file_browser.h"
#include "restore.h"
#include "archive.h"
#include "saves.h"

#include <coreinit/filesystem.h>
#include <coreinit/filesystem_fsa.h>
#include <coreinit/time.h>
#include <nn/acp/title.h>
#include <errno.h>
#include <fcntl.h>
#include <stdlib.h>
#include <stdatomic.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <unistd.h>
#include <time.h>
#include <zlib.h>

enum { COPY_BUFFER = 16384, RESTORE_PATH = 680, LEGACY_MAGIC = 0x43435232, JOURNAL_MAGIC = 0x43435233 };
typedef struct {
    uint32_t magic, job;
    uint64_t title;
    bool usb;
    size_t count;
    char zip[520];
    struct { RestoreMap map; uint64_t modified, created; bool existed; } profiles[BACKUP_PROFILES];
} RestorePlan;

typedef struct {
    FSClient fs;
    FSCmdBlock cmd;
    FSAClientHandle flush_client;
    RestorePlan plan;
    ACPMetaXml meta __attribute__((aligned(64)));
    ACPSaveDirInfo dirs[ARCHIVE_PROFILES] __attribute__((aligned(64)));
    FSStat roots[BACKUP_PROFILES];
    unsigned char original[COPY_BUFFER] __attribute__((aligned(64)));
    bool staged_file[BACKUP_PROFILES];
    uint64_t work_done, work_total;
    char base[128];
    unsigned char input[COPY_BUFFER];
    unsigned char output[COPY_BUFFER] __attribute__((aligned(64)));
} Context;

static atomic_bool stop_restore;
static atomic_uint progress,local_copy_stage;

unsigned restore_progress(void) { return atomic_load(&progress); }

// 5–84% covers both writing and rereading the selected files. Reserve
// the rest for backing up live saves, publishing destinations and flushing.
static void advance_restore(Context *ctx, unsigned bytes)
{
    ctx->work_done += bytes;
    if (!ctx->work_total) return;
    unsigned value = 5 + (unsigned)(79 * ctx->work_done / ctx->work_total);
    if (value <= 84 && value != restore_progress()) atomic_store(&progress, value);
}

void restore_request_cancel(void) { atomic_store(&stop_restore, true); }
void restore_clear_cancel(void)
{
    atomic_store(&progress, 0);
    atomic_store(&local_copy_stage,0);
    atomic_store(&stop_restore, false);
}
static bool running(void) { return !atomic_load(&stop_restore); }

static void incident_text(RestoreIncident *incident, const char *text)
{
    snprintf(incident->message, sizeof(incident->message), "%s", text);
}

static void describe_incident(RestoreIncident *incident, const RestorePlan *plan)
{
    incident->title_id=plan->title;incident->usb=plan->usb;
    const char *file = strrchr(plan->zip,'/');
    snprintf(incident->details,sizeof(incident->details),"%.84s · %016llx · %u destino(s) · %s",
             file ? file+1 : plan->zip,(unsigned long long)plan->title,(unsigned)plan->count,
             plan->usb ? "USB" : "Consola");
}

static bool disk_path(char *path, size_t capacity, const char *mount, const char *name)
{
    if (!mount || !*mount) return false;
    int n = snprintf(path, capacity, "%s/%s", mount, name);
    return n > 0 && (size_t)n < capacity;
}

static void destination(const Context *ctx, uint32_t id, char *out, size_t capacity)
{
    if (id) snprintf(out, capacity, "%s/%08x", ctx->base, (unsigned)id);
    else snprintf(out, capacity, "%s/common", ctx->base);
}

static void temporary(const Context *ctx, size_t i, char kind, char *out, size_t capacity)
{
    char root[180];
    if (ctx->plan.magic == JOURNAL_MAGIC)
        destination(ctx,ctx->plan.profiles[i].map.target,root,sizeof(root));
    else snprintf(root,sizeof(root),"%s",ctx->base);
    snprintf(out, capacity, "%s/.cream-%08x-%c-%u", root,
             (unsigned)ctx->plan.job, kind, (unsigned)i);
}

/* Return 1 for a directory, 0 for missing, -1 for an unsafe or inaccessible path. */
static int directory(Context *ctx, const char *path)
{
    FSStat stat;
    int rc = FSGetStat(&ctx->fs, &ctx->cmd, path, &stat, FS_ERROR_FLAG_ALL);
    if (rc == FS_STATUS_NOT_FOUND) return 0;
    return rc == FS_STATUS_OK && (stat.flags & FS_STAT_DIRECTORY) && !(stat.flags & FS_STAT_LINK) ? 1 : -1;
}

static bool make_directory(Context *ctx, const char *path)
{
    return FSAMakeDir(ctx->flush_client, path, 0x666) == FS_ERROR_OK ||
           directory(ctx, path) == 1;
}

static bool rename_directory(Context *ctx, const char *from, const char *to)
{
    return directory(ctx, to) == 0 &&
           FSRename(&ctx->fs, &ctx->cmd, from, to, FS_ERROR_FLAG_ALL) == FS_STATUS_OK &&
           directory(ctx, from) == 0 && directory(ctx, to) == 1;
}

static bool remove_tree(Context *ctx, const char *path, unsigned depth)
{
    if (depth > 32) return false;
    FSStat stat;
    int rc = FSGetStat(&ctx->fs, &ctx->cmd, path, &stat, FS_ERROR_FLAG_ALL);
    if (rc == FS_STATUS_NOT_FOUND) return true;
    if (rc != FS_STATUS_OK || (stat.flags & FS_STAT_LINK)) return false;
    if (stat.flags & FS_STAT_DIRECTORY) {
        FSDirectoryHandle dir;
        if (FSOpenDir(&ctx->fs, &ctx->cmd, path, &dir, FS_ERROR_FLAG_ALL) != FS_STATUS_OK) return false;
        FSDirectoryEntry entry;
        bool ok = true;
        while ((rc = FSReadDir(&ctx->fs, &ctx->cmd, dir, &entry, FS_ERROR_FLAG_ALL)) == FS_STATUS_OK) {
            entry.name[sizeof(entry.name)-1] = 0;
            if (!strcmp(entry.name, ".") || !strcmp(entry.name, "..")) continue;
            char child[RESTORE_PATH];
            int n = snprintf(child, sizeof(child), "%s/%s", path, entry.name);
            if (n < 0 || (size_t)n >= sizeof(child) || strpbrk(entry.name, "/\\:") ||
                !remove_tree(ctx, child, depth+1)) { ok = false; break; }
        }
        FSCloseDir(&ctx->fs, &ctx->cmd, dir, FS_ERROR_FLAG_ALL);
        if (!ok || rc != FS_STATUS_END) return false;
    }
    return FSRemove(&ctx->fs, &ctx->cmd, path, FS_ERROR_FLAG_ALL) == FS_STATUS_OK;
}

static bool persist(const char *path, const void *data, size_t size)
{
    char part[460];
    int n = snprintf(part, sizeof(part), "%s.part", path);
    if (n < 0 || (size_t)n >= sizeof(part)) return false;
    FILE *f = fopen(part, "wb");
    if (!f) return false;
    bool ok = fwrite(data, 1, size, f) == size && fflush(f) == 0;
    if (ok && fsync(fileno(f)) != 0 && errno != ENOSYS && errno != ENOTSUP) ok = false;
    if (fclose(f) != 0) ok = false;
    if (ok) ok = rename(part, path) == 0;
    if (!ok) remove(part);
    return ok;
}

static bool committed_job(const char *path, uint32_t job)
{
    FILE *file = fopen(path,"rb");
    if (!file) return false;
    uint32_t value = 0;
    bool ok = fread(&value,sizeof(value),1,file) == 1 && value == job;
    fclose(file);
    return ok;
}

typedef struct {
    RestorePlan plan;
    uint32_t checksum;
} Journal;

static bool save_plan(const char *path, const RestorePlan *plan)
{
    Journal journal = {0};
    memcpy(&journal.plan,plan,sizeof(*plan));
    journal.checksum = crc32(0,(const Bytef *)&journal.plan,sizeof(journal.plan));
    return persist(path,&journal,sizeof(journal));
}

static bool read_plan(const char *path, RestorePlan *plan)
{
    FILE *f = fopen(path, "rb");
    if (!f) return false;
    Journal journal;
    bool ok = fread(&journal, sizeof(journal), 1, f) == 1 && fgetc(f) == EOF;
    fclose(f);
    if (!ok || journal.checksum != crc32(0,(const Bytef *)&journal.plan,sizeof(journal.plan))) return false;
    memcpy(plan,&journal.plan,sizeof(*plan));
    return (plan->magic == JOURNAL_MAGIC || plan->magic == LEGACY_MAGIC) && plan->count &&
           plan->count <= BACKUP_PROFILES && (uint32_t)(plan->title >> 32) == 0x00050000 &&
           memchr(plan->zip, 0, sizeof(plan->zip));
}

static void set_volume(Context *ctx, bool usb)
{
    ctx->plan.usb = usb;
    const RestorePlan *plan = &ctx->plan;
    snprintf(ctx->base, sizeof(ctx->base), "/vol/storage_%s01/usr/save/%08x/%08x/user",
             plan->usb ? "usb" : "mlc", (unsigned)(plan->title >> 32), (unsigned)plan->title);
}

static Context *open_context(const RestorePlan *plan)
{
    Context *ctx = aligned_alloc(64, (sizeof(Context) + 63) & ~(size_t)63);
    if (!ctx) return NULL;
    ctx->plan = *plan;
    ctx->work_done = ctx->work_total = 0;
    memset(ctx->staged_file, 0, sizeof(ctx->staged_file));
    FSInit();
    if (FSAddClient(&ctx->fs, FS_ERROR_FLAG_ALL) < 0) { free(ctx); return NULL; }
    FSInitCmdBlock(&ctx->cmd);
    FSAInit();
    ctx->flush_client = FSAAddClient(NULL);
    if (ctx->flush_client < 0) {
        FSDelClient(&ctx->fs, FS_ERROR_FLAG_ALL);
        free(ctx);
        return NULL;
    }
    archive_request_save_access(&ctx->fs,ctx->flush_client);
    set_volume(ctx, plan->usb);
    return ctx;
}

static bool flush_volume(const Context *ctx)
{
    return FSAFlushVolume(ctx->flush_client, ctx->plan.usb ? "/vol/storage_usb01" :
                          "/vol/storage_mlc01") == FS_ERROR_OK;
}

static void close_context(Context *ctx)
{
    FSADelClient(ctx->flush_client);
    FSDelClient(&ctx->fs, FS_ERROR_FLAG_ALL);
    free(ctx);
}

static bool is_botw(uint64_t title)
{
    return title==0x00050000101c9300ULL || title==0x00050000101c9400ULL ||
           title==0x00050000101c9500ULL;
}

// BOTW Wii U uses big-endian save headers. Tracker files have another format.
static bool botw_header(FILE *zip, uint16_t method, uint32_t packed, uint32_t size)
{
    unsigned char header[12], block[512];
    // 12-byte header, 8-byte records and a 4-byte end marker.
    if (size<24 || (size-16)%8) return false;
    if (!method) {
        if (fread(header,1,sizeof(header),zip)!=sizeof(header)) return false;
    } else {
        z_stream stream={0};
        if (inflateInit2(&stream,-MAX_WBITS)!=Z_OK) return false;
        stream.next_out=header;
        stream.avail_out=sizeof(header);
        while (packed && stream.avail_out) {
            size_t n=packed<sizeof(block) ? packed : sizeof(block);
            if (fread(block,1,n,zip)!=n) break;
            packed-=n;
            stream.next_in=block;
            stream.avail_in=n;
            if (inflate(&stream,Z_NO_FLUSH)!=Z_OK) break;
        }
        bool full=!stream.avail_out;
        inflateEnd(&stream);
        if (!full) return false;
    }
    unsigned version=header[2]*256u+header[3];
    return !header[0] && !header[1] && version>=0x24e2 && version<=0x471b &&
           !memcmp(header+4,"\xff\xff\xff\xff\0\0\0\1",8);
}

typedef struct { unsigned data, caption, image; bool options; } BotwSlots;

static bool botw_entry(BotwSlots *slots, const char *name, FILE *zip,
                       uint16_t method, uint32_t packed, uint32_t size)
{
    if (!strcmp(name,"option.sav")) {
        if (slots->options) return false;
        slots->options=true;
        return botw_header(zip,method,packed,size);
    }
    const char *base=strrchr(name,'/');
    base=base ? base+1 : name;
    bool image=!strcmp(base,"caption.jpg");
    unsigned *mask=image ? &slots->image : !strcmp(base,"game_data.sav") ? &slots->data :
                   !strcmp(base,"caption.sav") ? &slots->caption : NULL;
    if (!mask) return true;
    if (name[0]<'0' || name[0]>'9' || base!=name+2 || name[1]!='/') return false;
    unsigned bit=1u<<(name[0]-'0');
    if (*mask & bit) return false;
    *mask|=bit;
    return image ? size>0 : botw_header(zip,method,packed,size);
}

static bool botw_complete(const BotwSlots *slots)
{
    return slots->data && slots->data==slots->caption && slots->data==slots->image;
}

static bool botw_destination(Context *ctx, const char *root)
{
    char path[196];
    for (unsigned i=0;i<10;++i) {
        snprintf(path,sizeof(path),"%s/%u/game_data.sav",root,i);
        FSStat stat;
        if (FSGetStat(&ctx->fs,&ctx->cmd,path,&stat,FS_ERROR_FLAG_ALL)==FS_STATUS_OK &&
            !(stat.flags & (FS_STAT_LINK|FS_STAT_DIRECTORY)) && stat.size>12) return true;
    }
    return false;
}

// Read only the first real entry of each registered save. Never count
// empty profile roots, staging folders or other titles on the same disk.
static bool profile_has_data(Context *ctx, uint32_t id)
{
    char path[180];
    destination(ctx,id,path,sizeof(path));
    if (id && is_botw(ctx->plan.title)) return botw_destination(ctx,path);
    FSDirectoryHandle dir;
    if (FSOpenDir(&ctx->fs,&ctx->cmd,path,&dir,FS_ERROR_FLAG_ALL) != FS_STATUS_OK) return false;
    FSDirectoryEntry entry;
    bool found = false;
    while (FSReadDir(&ctx->fs,&ctx->cmd,dir,&entry,FS_ERROR_FLAG_ALL) == FS_STATUS_OK) {
        entry.name[sizeof(entry.name)-1] = 0;
        if (!strcmp(entry.name,".") || !strcmp(entry.name,"..") || (entry.info.flags & FS_STAT_LINK)) continue;
        if (!strncasecmp(entry.name,".cream-",7)) continue;
        found = true;
        break;
    }
    FSCloseDir(&ctx->fs,&ctx->cmd,dir,FS_ERROR_FLAG_ALL);
    return found;
}

// Do not register a user by fabricating saveinfo.xml. Only the game should
// initialize its USB profile. Check the exact quoted persistent ID.
static bool registered_usb_profile(Context *ctx, uint32_t id)
{
    if (!id || !ctx->plan.usb) return true;
    char path[180], token[12];
    snprintf(path,sizeof(path),"/vol/storage_usb01/usr/save/%08x/%08x/meta/saveinfo.xml",
             (unsigned)(ctx->plan.title >> 32),(unsigned)ctx->plan.title);
    snprintf(token,sizeof(token),"\"%08x\"",(unsigned)id);
    FSFileHandle file;
    if (FSOpenFile(&ctx->fs,&ctx->cmd,path,"r",&file,FS_ERROR_FLAG_ALL) != FS_STATUS_OK) return false;
    // Match the persistentId attribute of an account tag, not an arbitrary
    // quoted value elsewhere in the document. Keep partial tags across reads.
    char tag[512];
    size_t used = 0;
    bool found = false, valid = true, end = false;
    for (unsigned block=0; block<32 && valid; ++block) {
        int n = FSReadFile(&ctx->fs,&ctx->cmd,ctx->output,1,COPY_BUFFER,file,0,FS_ERROR_FLAG_ALL);
        if (n<=0) { end=n==0 || n==-2; break; }
        for (int i=0;i<n && valid;++i) {
            char ch=(char)ctx->output[i];
            if (ch=='<') {
                if (used) { valid=false; break; }
            } else if (!used) continue;
            if (!ch || used>=sizeof(tag)-1) { valid=false; break; }
            tag[used++]=ch;
            if (ch!='>') continue;
            tag[used]=0;
            used=0;
            if (tag[1]=='!') { valid=false; break; }
            if (strncmp(tag,"<account",8) || !strchr(" \r\n\t",tag[8])) continue;
            char *attr=strstr(tag,"persistentId");
            if (!attr || !strchr(" \r\n\t",attr[-1])) continue;
            attr+=12;
            attr+=strspn(attr," \r\n\t");
            if (*attr!='=') continue;
            ++attr;
            attr+=strspn(attr," \r\n\t");
            if (!strncasecmp(attr,token,10)) {
                if (found) valid=false;
                found=true;
            }
        }
    }
    FSCloseFile(&ctx->fs,&ctx->cmd,file,FS_ERROR_FLAG_ALL);
    return found && valid && end && !used;
}

bool restore_probe(uint64_t title, uint32_t target, RestoreStorage volumes[2])
{
    if ((uint32_t)(title>>32)!=0x00050000 || !volumes) return false;
    RestorePlan plan = {.title=title};
    Context *ctx = open_context(&plan);
    if (!ctx) return false;
    for (unsigned usb = 0; usb < 2; ++usb) {
        set_volume(ctx,usb);
        RestoreStorage *v = &volumes[usb];
        *v = (RestoreStorage){.target_dir=-1};
        char path[180];
        snprintf(path,sizeof(path),"/vol/storage_%s01/usr/title/%08x/%08x/code",
                 usb ? "usb" : "mlc",(unsigned)(title >> 32),(unsigned)title);
        v->installed = directory(ctx,path) == 1;
        v->base = directory(ctx,ctx->base) == 1;
        if (!v->base) continue;
        v->space_known = FSGetFreeSpaceSize(&ctx->fs,&ctx->cmd,ctx->base,&v->free_bytes,FS_ERROR_FLAG_ALL)==FS_STATUS_OK;
        destination(ctx,target,path,sizeof(path));
        v->target_dir = directory(ctx,path);
        uint32_t count=0;
        ACPDeviceType device=usb ? ACP_DEVICE_TYPE_USB : ACP_DEVICE_TYPE_MLC;
        if (ACPGetTitleSaveDirEx(title,device,0,ctx->dirs,ARCHIVE_PROFILES,&count)!=ACP_RESULT_SUCCESS ||
            count>ARCHIVE_PROFILES) continue;
        for (uint32_t i=0; i<count; ++i) {
            uint32_t id = ctx->dirs[i].persistentId;
            bool duplicate = false;
            for (uint32_t j=0; j<i; ++j) duplicate |= ctx->dirs[j].persistentId == id;
            if (duplicate || (id && !profile_has_data(ctx,id))) continue;
            if (!id) {
                destination(ctx,0,path,sizeof(path));
                if (directory(ctx,path)!=1) continue;
                v->common=true;
            } else ++v->profiles;
            if (id==target && v->target_dir==1) v->target_data=registered_usb_profile(ctx,id);
        }
    }
    close_context(ctx);
    return true;
}

static bool flush_and_verify(Context *ctx, const char *path, uint32_t size, uint32_t crc)
{
    FSFileHandle handle;
    if (FSOpenFile(&ctx->fs, &ctx->cmd, path, "r", &handle, FS_ERROR_FLAG_ALL) != FS_STATUS_OK) return false;
    uint32_t read = 0, check = crc32(0, Z_NULL, 0);
    int n;
    while ((n = FSReadFile(&ctx->fs, &ctx->cmd, ctx->output, 1, COPY_BUFFER, handle, 0, FS_ERROR_FLAG_ALL)) > 0) {
        check = crc32(check, ctx->output, n);
        read += (uint32_t)n;
        if (read > size) break;
        advance_restore(ctx, (unsigned)n);
    }
    FSCloseFile(&ctx->fs, &ctx->cmd, handle, FS_ERROR_FLAG_ALL);
    return (n == 0 || n == FS_STATUS_END) && read == size && check == crc;
}

// A non-null comparison result selects read-only mode. Decode and verify the
// ZIP the same way as extraction, but compare bytes instead of trusting CRCs.
static bool transfer_file(Context *ctx, FILE *zip, const char *path, uint16_t method,
                          uint32_t packed, uint32_t size, uint32_t wanted, bool *same)
{
    FSStat info;
    if (!same && FSGetStat(&ctx->fs,&ctx->cmd,path,&info,FS_ERROR_FLAG_ALL) != FS_STATUS_NOT_FOUND) return false;
    FSFileHandle handle;
    if (FSOpenFile(&ctx->fs,&ctx->cmd,path,same ? "r" : "w",&handle,FS_ERROR_FLAG_ALL) != FS_STATUS_OK) return false;
    z_stream stream = {0};
    bool initialized = method && inflateInit2(&stream, -MAX_WBITS) == Z_OK;
    bool ok = !method || initialized;
    uint32_t copied = 0, crc = crc32(0, Z_NULL, 0);
    int z = Z_OK;
    while (ok && running() && (packed || (method && z != Z_STREAM_END))) {
        size_t n = packed < COPY_BUFFER ? packed : COPY_BUFFER;
        if (method && stream.avail_in) n = 0;
        if (n && fread(ctx->input, 1, n, zip) != n) { ok = false; break; }
        packed -= (uint32_t)n;
        if (method) {
            if (n) { stream.next_in = ctx->input; stream.avail_in = n; }
            stream.next_out = ctx->output;
            stream.avail_out = COPY_BUFFER;
            z = inflate(&stream, Z_NO_FLUSH);
            if (z != Z_OK && z != Z_STREAM_END) { ok = false; break; }
            n = COPY_BUFFER - stream.avail_out;
        } else memcpy(ctx->output, ctx->input, n);
        if (n > size - copied) { ok=false; break; }
        if (n && same) {
            int read=FSReadFile(&ctx->fs,&ctx->cmd,ctx->original,1,n,handle,0,FS_ERROR_FLAG_ALL);
            if (read!=(int)n) { ok=false; break; }
            if (memcmp(ctx->original,ctx->output,n)) *same=false;
        } else if (n) {
            if (FSWriteFile(&ctx->fs,&ctx->cmd,ctx->output,1,n,handle,0,FS_ERROR_FLAG_ALL)!=(int)n) {
                ok=false;
                break;
            }
            advance_restore(ctx,(unsigned)n);
        }
        copied += (uint32_t)n;
        crc = crc32(crc, ctx->output, n);
        if (method && z == Z_STREAM_END) {
            ok = !packed && !stream.avail_in;
            break;
        }
    }
    if (initialized) inflateEnd(&stream);
    ok = ok && running() && copied == size && crc == wanted;
    if (ok && same) {
        int end=FSReadFile(&ctx->fs,&ctx->cmd,ctx->original,1,1,handle,0,FS_ERROR_FLAG_ALL);
        ok=end==0 || end==FS_STATUS_END;
    } else if (ok) ok=FSFlushFile(&ctx->fs,&ctx->cmd,handle,FS_ERROR_FLAG_ALL)==FS_STATUS_OK;
    if (FSCloseFile(&ctx->fs,&ctx->cmd,handle,FS_ERROR_FLAG_ALL)!=FS_STATUS_OK) ok=false;
    if (!ok || same) return ok;
    if (FSAChangeMode(ctx->flush_client,path,0x666)!=FS_ERROR_OK ||
        FSGetStat(&ctx->fs,&ctx->cmd,path,&info,FS_ERROR_FLAG_ALL)!=FS_STATUS_OK ||
        (info.flags & (FS_STAT_LINK | FS_STAT_DIRECTORY)) || info.size!=size ||
        (info.mode & 0x666)!=0x666) return false;
    return flush_and_verify(ctx,path,size,wanted);
}

typedef struct {
    const RestorePlan *plan;
    uint64_t bytes, work;
    BotwSlots slots[BACKUP_PROFILES];
    bool invalid_botw;
} RestoreEstimate;

static bool measure_restore_entry(void *context, uint64_t title, uint32_t profile, const char *relative,
                                  bool is_directory, FILE *zip, uint16_t method, uint32_t packed,
                                  uint32_t size, uint32_t crc)
{
    (void)crc;
    RestoreEstimate *estimate = context;
    if (!running()) return false;
    if (title == estimate->plan->title) {
        for (size_t i = 0; i < estimate->plan->count; ++i)
            if (estimate->plan->profiles[i].map.source == profile) {
                if (profile && !is_directory && is_botw(title)) {
                    long pos=ftell(zip);
                    if (pos<0 || !botw_entry(&estimate->slots[i],relative,zip,method,packed,size) ||
                        fseek(zip,pos,SEEK_SET)!=0) {
                        estimate->invalid_botw=true;
                        return false;
                    }
                }
                estimate->bytes += (is_directory ? 0 : (uint64_t)size) + 4096;
                if (!is_directory) estimate->work += 2ULL * size + 1;
            }
    }
    return true;
}

static bool stage_entry(void *context, uint64_t title, uint32_t profile, const char *relative,
                        bool is_directory, FILE *zip, uint16_t method, uint32_t packed,
                        uint32_t size, uint32_t crc)
{
    Context *ctx = context;
    if (!running()) return false;
    if (title != ctx->plan.title) return true;
    if (!*relative) return is_directory;
    if (!strncasecmp(relative,".cream-",7)) return false;
    long original = is_directory ? 0 : ftell(zip);
    if (original < 0) return false;
    for (size_t i = 0; i < ctx->plan.count; ++i) {
        if (ctx->plan.profiles[i].map.source != profile) continue;
        char stage[RESTORE_PATH], path[RESTORE_PATH];
        temporary(ctx, i, 'n', stage, sizeof(stage));
        int n = snprintf(path, sizeof(path), "%s/%s", stage, relative);
        if (n < 0 || (size_t)n >= sizeof(path)) return false;
        unsigned depth = 0;
        for (char *c = path + strlen(stage) + 1; (c = strchr(c, '/')); ++c) {
            *c = 0;
            if (++depth > 31 || !make_directory(ctx, path)) return false;
            *c = '/';
        }
        if (is_directory ? !make_directory(ctx, path) :
            fseek(zip, original, SEEK_SET) || !transfer_file(ctx, zip, path, method, packed, size, crc, NULL)) return false;
        if (!is_directory) {
            ctx->staged_file[i] = true;
            advance_restore(ctx, 1);
        }
    }
    return true;
}

// Keep the quota root in place. Only move children within the same quota.
// Close the directory before renaming so a changed iterator cannot skip files.
static int move_children(Context *ctx, const char *from, const char *to,
                         const char *skip1, const char *skip2)
{
    for (;;) {
        FSDirectoryHandle dir;
        int rc = FSOpenDir(&ctx->fs,&ctx->cmd,from,&dir,FS_ERROR_FLAG_ALL);
        if (rc != FS_STATUS_OK) return rc;
        FSDirectoryEntry entry;
        char source[RESTORE_PATH], dest[RESTORE_PATH];
        while ((rc=FSReadDir(&ctx->fs,&ctx->cmd,dir,&entry,FS_ERROR_FLAG_ALL)) == FS_STATUS_OK) {
            entry.name[sizeof(entry.name)-1] = 0;
            if (!strcmp(entry.name,".") || !strcmp(entry.name,"..")) continue;
            if ((entry.info.flags & FS_STAT_LINK) || strpbrk(entry.name,"/\\:")) {
                rc = FS_STATUS_ACCESS_ERROR;
                break;
            }
            int a = snprintf(source,sizeof(source),"%s/%s",from,entry.name);
            int b = snprintf(dest,sizeof(dest),"%s/%s",to,entry.name);
            if (a < 0 || b < 0 || (size_t)a >= sizeof(source) || (size_t)b >= sizeof(dest)) {
                rc = FS_STATUS_ACCESS_ERROR;
                break;
            }
            if ((skip1 && !strcmp(source,skip1)) || (skip2 && !strcmp(source,skip2))) continue;
            break;
        }
        FSCloseDir(&ctx->fs,&ctx->cmd,dir,FS_ERROR_FLAG_ALL);
        if (rc == FS_STATUS_END) return FS_STATUS_OK;
        if (rc != FS_STATUS_OK) return rc;
        FSStat info;
        rc = FSGetStat(&ctx->fs,&ctx->cmd,dest,&info,FS_ERROR_FLAG_ALL);
        if (rc != FS_STATUS_NOT_FOUND) return rc == FS_STATUS_OK ? FS_STATUS_EXISTS : rc;
        rc = FSRename(&ctx->fs,&ctx->cmd,source,dest,FS_ERROR_FLAG_ALL);
        if (rc != FS_STATUS_OK) return rc;
    }
}

static bool finish_profiles(Context *ctx, bool committed)
{
    for (size_t i=0; i<ctx->plan.count; ++i) {
        char root[180], next[180], before[180], saved[180];
        destination(ctx,ctx->plan.profiles[i].map.target,root,sizeof(root));
        int live = directory(ctx,root);
        if (!live && !committed && !ctx->plan.profiles[i].existed) continue;
        if (live != 1) return false;
        temporary(ctx,i,'n',next,sizeof(next));
        temporary(ctx,i,'b',before,sizeof(before));
        temporary(ctx,i,'s',saved,sizeof(saved));
        int b = directory(ctx,before), s = directory(ctx,saved), n = directory(ctx,next);
        if (b < 0 || s < 0 || n < 0 || (b && s)) return false;
        if (committed) {
            if (b || !remove_tree(ctx,saved,0) || !remove_tree(ctx,next,0)) return false;
            continue;
        }
        // 's' exists only after every original entry was moved aside.
        // Reverting it to 'b' makes interrupted rollback repeatable.
        if (s) {
            if (!n || move_children(ctx,root,next,next,saved) != FS_STATUS_OK ||
                !rename_directory(ctx,saved,before)) return false;
            b = 1;
        }
        if (b && (move_children(ctx,before,root,NULL,NULL) != FS_STATUS_OK ||
                  FSRemove(&ctx->fs,&ctx->cmd,before,FS_ERROR_FLAG_ALL) != FS_STATUS_OK)) return false;
        if (!remove_tree(ctx,next,0)) return false;
        // Never recursively delete a live profile, even after a restart.
        if (!ctx->plan.profiles[i].existed) {
            if (FSRemove(&ctx->fs,&ctx->cmd,root,FS_ERROR_FLAG_ALL) != FS_STATUS_OK) return false;
        } else {
            FSStat info;
            if (FSGetStat(&ctx->fs,&ctx->cmd,root,&info,FS_ERROR_FLAG_ALL) != FS_STATUS_OK) return false;
            ctx->plan.profiles[i].modified = info.modified;
            ctx->plan.profiles[i].created = info.created;
        }
    }
    return true;
}

static bool return_to_previous(Context *ctx, bool committed)
{
    if (directory(ctx, ctx->base) != 1) return false;
    if (ctx->plan.magic == JOURNAL_MAGIC) return finish_profiles(ctx,committed);
    for (size_t i = 0; i < ctx->plan.count; ++i) {
        char target[180], before[180], staged[180];
        destination(ctx, ctx->plan.profiles[i].map.target, target, sizeof(target));
        temporary(ctx, i, 'b', before, sizeof(before));
        temporary(ctx, i, 'n', staged, sizeof(staged));
        int live = directory(ctx, target), old = directory(ctx, before), next = directory(ctx, staged);
        if (live < 0 || old < 0 || next < 0) return false;
        if (committed) {
            if (!live) return false;
        } else if (old) {
            if (live && (next || !rename_directory(ctx, target, staged))) return false;
            if (!rename_directory(ctx, before, target)) return false;
        } else if (ctx->plan.profiles[i].existed) {
            if (!live) return false;
        } else if (live && (next || !rename_directory(ctx, target, staged))) return false;
        if (directory(ctx, target) != (committed || ctx->plan.profiles[i].existed ? 1 : 0)) return false;
    }
    for (size_t i = 0; i < ctx->plan.count; ++i) {
        char path[180];
        temporary(ctx, i, 'n', path, sizeof(path));
        if (!remove_tree(ctx, path, 0)) return false;
        if (committed) {
            temporary(ctx, i, 'b', path, sizeof(path));
            if (!remove_tree(ctx, path, 0)) return false;
        }
    }
    return true;
}

static bool finalize(const char *mount, Context *ctx, const char *journal, const char *committed,
                     bool applied, RestoreIncident *incident)
{
    if (!return_to_previous(ctx, applied) || !flush_volume(ctx)) {
        incident->pending = true;
        incident_text(incident, "Recuperación pendiente. Comprueba la SD y el almacenamiento del juego.");
        return false;
    }
    if (!applied) {
        char retry[420];
        disk_path(retry, sizeof(retry), mount, "creamcloud-restauracion.reintento");
        if ((remove(retry) != 0 && errno != ENOENT) || !save_plan(retry, &ctx->plan)) {
            incident->pending = true;
            incident_text(incident, "El estado anterior se restauró. Falta guardar el registro de la incidencia.");
            return false;
        }
        incident->can_retry = true;
    }
    if (remove(journal) != 0) {
        incident->pending = true;
        incident_text(incident, "Falta cerrar el registro de restauración.");
        return false;
    }
    remove(committed);
    incident->pending = false;
    return true;
}

static bool inspect_restore(const char *mount, RestoreIncident *incident, RestorePlan *plan)
{
    char journal[420], retry[420];
    if (!disk_path(journal, sizeof(journal), mount, "creamcloud-restauracion.pendiente")) return false;
    *incident = (RestoreIncident){0};
    disk_path(retry, sizeof(retry), mount, "creamcloud-restauracion.reintento");
    struct stat st;
    if (stat(journal, &st) != 0) {
        if (errno != ENOENT) {
            incident->pending = true;
            incident_text(incident,"No se pudo comprobar la recuperación en la SD.");
            return false;
        }
        RestorePlan previous;
        incident->can_retry = read_plan(retry, &previous);
        if (incident->can_retry) {
            describe_incident(incident,&previous);
            incident_text(incident,"Operación revertida. Puedes revisar el destino y volver a intentarlo.");
        }
        return false;
    }
    if (!read_plan(journal, plan)) {
        incident->pending = true;
        incident_text(incident, "No se pudo leer el registro de recuperación de la SD.");
        return false;
    }
    describe_incident(incident,plan);
    incident->pending = true;
    incident_text(incident,"Restauración pendiente. Revisa el destino antes de recuperar.");
    return true;
}

// On startup inspect the SD journal only. No FS client, USB or title writes.
void restore_inspect(const char *mount, RestoreIncident *incident)
{
    RestorePlan plan;
    inspect_restore(mount,incident,&plan);
}

static bool recovery_matches(const RestorePlan *plan,const RestoreRecoveryReview *review,bool pending){
    if(!review)return true; /* global recovery retains existing behavior */
    if(plan->title!=review->title||plan->usb!=review->usb||review->pending!=pending||
       plan->count!=review->count||crc32(0,(const Bytef *)plan,sizeof(*plan))!=review->checksum)return false;
    for(size_t i=0;i<plan->count;i++)if(plan->profiles[i].map.source!=review->maps[i].source||
       plan->profiles[i].map.target!=review->maps[i].target)return false;
    return true;
}
bool restore_recovery_review(const char *mount,uint64_t title,bool usb,RestoreRecoveryReview *review){
    if(!review||!title)return false;
    *review=(RestoreRecoveryReview){0};RestoreIncident incident={0};RestorePlan plan;
    bool pending=inspect_restore(mount,&incident,&plan);
    if(!pending){
        if(incident.pending||!incident.can_retry)return false;
        char retry[420];if(!disk_path(retry,sizeof(retry),mount,"creamcloud-restauracion.reintento")||!read_plan(retry,&plan))return false;
    }
    if(plan.title!=title||plan.usb!=usb)return false;
    review->title=plan.title;review->usb=plan.usb;review->pending=pending;
    review->checksum=crc32(0,(const Bytef *)&plan,sizeof(plan));review->count=plan.count;
    for(size_t i=0;i<plan.count;i++)review->maps[i]=plan.profiles[i].map;
    return true;
}
static bool restore_recover_checked(const char *mount, RestoreIncident *incident,const RestoreRecoveryReview *review)
{
    RestorePlan plan;
    char journal[420], committed[420];
    if (!inspect_restore(mount,incident,&plan) ||
        !disk_path(journal,sizeof(journal),mount,"creamcloud-restauracion.pendiente") ||
        !disk_path(committed,sizeof(committed),mount,"creamcloud-restauracion.confirmada")) return false;
    if(!recovery_matches(&plan,review,true)){incident_text(incident,"Cambió el registro de recuperación. Revísalo otra vez.");return false;}
    Context *ctx = open_context(&plan);
    if (!ctx) { incident->pending = true; incident_text(incident, "No se pudo abrir el almacenamiento para recuperar."); return false; }
    bool applied = committed_job(committed, plan.job);
    bool ok = finalize(mount, ctx, journal, committed, applied, incident);
    close_context(ctx);
    if (ok) incident_text(incident, applied ? "Restauración confirmada; limpieza completada." : "Se recuperó el estado anterior.");
    return ok;
}

bool restore_recover(const char *mount,RestoreIncident *incident){return restore_recover_checked(mount,incident,NULL);}

// Index one live tree at a time. Match exact, case-sensitive relative names,
// including empty directories, and allow ZIPs which omit parent directories.
typedef struct {
    char *name;
    uint32_t size;
    bool directory, matched, explicit_entry;
} LiveEntry;

typedef struct {
    Context *ctx;
    RestoreMap map;
    char root[180];
    LiveEntry *entries;
    size_t count, capacity, files;
    bool same;
} LiveTree;

static int by_name(const void *a, const void *b)
{
    return strcmp(((const LiveEntry *)a)->name,((const LiveEntry *)b)->name);
}

// Enumerate breadth first so that the number of open handles does not
// depend on the nesting depth. Never follow links or stale transaction data.
static bool inventory(LiveTree *tree, const char *relative, const char *next, const char *saved)
{
    Context *ctx=tree->ctx;
    char path[RESTORE_PATH];
    int n=snprintf(path,sizeof(path),"%s%s%s",tree->root,*relative ? "/" : "",relative);
    if (n<0 || (size_t)n>=sizeof(path)) return false;
    FSDirectoryHandle dir;
    if (FSOpenDir(&ctx->fs,&ctx->cmd,path,&dir,FS_ERROR_FLAG_ALL)!=FS_STATUS_OK) return false;
    FSDirectoryEntry entry;
    int rc=FS_STATUS_OK;
    while (running() && (rc=FSReadDir(&ctx->fs,&ctx->cmd,dir,&entry,FS_ERROR_FLAG_ALL))==FS_STATUS_OK) {
        if (!memchr(entry.name,0,sizeof(entry.name)) || !entry.name[0] ||
            strpbrk(entry.name,"/\\:") || (entry.info.flags & (FS_STAT_LINK|FS_STAT_ENCRYPTED_FILE))) break;
        if (!strcmp(entry.name,".") || !strcmp(entry.name,"..")) continue;
        n=snprintf(path,sizeof(path),"%s%s%s",relative,*relative ? "/" : "",entry.name);
        if (n<0 || (size_t)n+strlen(tree->root)+1>=sizeof(path)) break;
        bool folder=(entry.info.flags & FS_STAT_DIRECTORY)!=0;
        if (!*relative && !strncasecmp(path,".cream-",7)) {
            if (folder && next && saved && (!strcmp(path,next) || !strcmp(path,saved))) continue;
            break;
        }
        if (tree->count>=8192) break;
        if (tree->count==tree->capacity) {
            size_t capacity=tree->capacity ? tree->capacity*2 : 64;
            LiveEntry *grown=realloc(tree->entries,capacity*sizeof(*grown));
            if (!grown) break;
            tree->entries=grown;
            tree->capacity=capacity;
        }
        char *name=strdup(path);
        if (!name) break;
        tree->entries[tree->count++]=(LiveEntry){name,entry.info.size,folder,false,false};
    }
    return FSCloseDir(&ctx->fs,&ctx->cmd,dir,FS_ERROR_FLAG_ALL)==FS_STATUS_OK && rc==FS_STATUS_END;
}

static bool compare_entry(void *context, uint64_t title, uint32_t profile, const char *relative,
                          bool folder, FILE *zip, uint16_t method, uint32_t packed, uint32_t size, uint32_t crc)
{
    LiveTree *tree=context;
    if (!running()) return false;
    if (title!=tree->ctx->plan.title || profile!=tree->map.source) return true;
    if (!*relative) return folder;
    if (!strncasecmp(relative,".cream-",7)) return false;
    if (!folder) ++tree->files;
    char path[RESTORE_PATH];
    int n=snprintf(path,sizeof(path),"%s/%s",tree->root,relative);
    if (n<0 || (size_t)n>=sizeof(path)) return false;
    LiveEntry key={.name=path+strlen(tree->root)+1};
    char *end=key.name;
    unsigned depth=0;
    do {
        end=strchr(end,'/');
        if (end) *end=0;
        LiveEntry *item=tree->count ? bsearch(&key,tree->entries,tree->count,sizeof(*item),by_name) : NULL;
        if (end) {
            *end++='/';
            if (++depth>31) return false;
        }
        if (!item || item->directory!=(folder || end!=NULL)) {
            tree->same=false;
            return true;
        }
        item->matched=true;
        if (!end) {
            if (item->explicit_entry) return false;
            item->explicit_entry=true;
            if (folder) return true;
            if (item->size!=size) { tree->same=false; return true; }
            return transfer_file(tree->ctx,zip,path,method,packed,size,crc,&tree->same);
        }
    } while (end);
    return false;
}

// False means verification failed, never "different". The only entries
// excluded during publication are the two directories owned by this job.
static bool compare_profile(Context *ctx, const char *zip, size_t index, uint32_t source,
                            bool publishing, bool *same)
{
    LiveTree tree={.ctx=ctx,.map={source,ctx->plan.profiles[index].map.target},.same=true};
    destination(ctx,tree.map.target,tree.root,sizeof(tree.root));
    char next[180], saved[180];
    size_t prefix=strlen(tree.root)+1;
    if (publishing) {
        temporary(ctx,index,'n',next,sizeof(next));
        temporary(ctx,index,'s',saved,sizeof(saved));
    }
    bool ok=inventory(&tree,"",publishing ? next+prefix : NULL,publishing ? saved+prefix : NULL);
    for (size_t i=0;ok && i<tree.count;++i)
        if (tree.entries[i].directory) ok=inventory(&tree,tree.entries[i].name,NULL,NULL);
    if (ok && tree.count>1) {
        qsort(tree.entries,tree.count,sizeof(*tree.entries),by_name);
        for (size_t i=1;i<tree.count;++i)
            if (!by_name(tree.entries+i-1,tree.entries+i)) { ok=false; break; }
    }
    if (ok) ok=backup_read(zip,NULL,compare_entry,&tree);
    for (size_t i=0;i<tree.count;++i) {
        if (!tree.entries[i].matched) tree.same=false;
        free(tree.entries[i].name);
    }
    free(tree.entries);
    // An empty shared root may already match. Never erase data from an
    // empty incoming profile, even if the archive has directory markers.
    *same=tree.same;
    return ok && running() && (tree.files || (!source && tree.same));
}

static bool keep_previous_backup(const char *mount, Context *ctx, const BackupInfo *archive,RestoreIncident *incident)
{
    ArchiveProfile profiles[BACKUP_PROFILES] = {0};
    size_t count = 0;
    for (size_t i = 0; i < ctx->plan.count; ++i) {
        if (!ctx->plan.profiles[i].existed) continue;
        uint32_t id = ctx->plan.profiles[i].map.target;
        profiles[count].id = id;
        if (id) saves_account_label(id, profiles[count].name, sizeof(profiles[count].name));
        else strcpy(profiles[count].name, "Datos compartidos");
        ++count;
    }
    if (!count) return true;
    char temp[420], final[420], name[150];
    snprintf(name,sizeof(name),"Antes de restaurar-%016llx-%s-%llx.zip",
             (unsigned long long)archive->title_id,ctx->plan.usb ? "USB":"MLC",(unsigned long long)OSGetTime());
    if (!disk_path(temp,sizeof(temp),mount,".creamcloud-antes-restaurar.part") ||
        !disk_path(final,sizeof(final),mount,name)) return false;
    FILE *file = fopen(temp, "wb");
    if (!file) return false;
    SaveExport save = {.title_id = archive->title_id, .usb = ctx->plan.usb};
    snprintf(save.game,sizeof(save.game),"%s",archive->title);
    char archive_detail[180];
    const char *error = NULL;
    bool ok = archive_save(file,&save,profiles,count,running,true,&error,archive_detail,sizeof(archive_detail)) && fflush(file) == 0;
    if (ok && fsync(fileno(file)) != 0 && errno != ENOSYS && errno != ENOTSUP) ok = false;
    if (fclose(file) != 0) ok = false;
    for (size_t i=0;ok && i<ctx->plan.count;++i) {
        bool same=false;
        ok=compare_profile(ctx,temp,i,ctx->plan.profiles[i].map.target,false,&same) && same;
    }
    /* Fail closed on a collision; preserve every previously published safety copy. */
    struct stat previous;
    if (ok) ok=stat(final,&previous)!=0 && errno==ENOENT && rename(temp,final)==0;
    if (!ok) remove(temp);
    else snprintf(incident->backup,sizeof(incident->backup),"%s",name);
    return ok;
}

static bool local_account(uint32_t id)
{
    if (!id) return true;
    uint32_t ids[12];
    char names[12][64];
    size_t count=saves_accounts(ids,names);
    for (size_t i=0;i<count;++i) if (ids[i]==id) return true;
    return false;
}

// Query the same title and volume used by the console's save inventory.
static bool published_profiles(Context *ctx)
{
    SaveExport game = {.title_id=ctx->plan.title, .usb=ctx->plan.usb};
    uint32_t count = 0;
    ACPDeviceType device = game.usb ? ACP_DEVICE_TYPE_USB : ACP_DEVICE_TYPE_MLC;
    if (ACPGetTitleSaveDirEx(game.title_id,device,0,ctx->dirs,ARCHIVE_PROFILES,&count) != ACP_RESULT_SUCCESS ||
        count > ARCHIVE_PROFILES) return false;
    for (size_t i = 0; i < ctx->plan.count; ++i) {
        uint32_t id = ctx->plan.profiles[i].map.target;
        bool found = false;
        for (uint32_t j = 0; j < count; ++j)
            if (ctx->dirs[j].persistentId == id) { found = true; break; }
        char path[180];
        destination(ctx,id,path,sizeof(path));
        if (!found || !local_account(id) || directory(ctx,path)!=1 ||
            (id && (!profile_has_data(ctx,id) || !registered_usb_profile(ctx,id)))) return false;
    }
    return true;
}

bool restore_target_ready(uint64_t title, bool usb, uint32_t target)
{
    if ((uint32_t)(title>>32)!=0x00050000 || !local_account(target) || (!target && is_botw(title))) return false;
    RestorePlan plan={.title=title,.usb=usb,.count=1};
    plan.profiles[0].map.target=target;
    Context *ctx=open_context(&plan);
    if (!ctx) return false;
    bool ready=directory(ctx,ctx->base)==1 && published_profiles(ctx);
    close_context(ctx);
    return ready;
}

// The game owns these quota roots. Verify their metadata survives publication
// without guessing ownership or editing the console's save registry.
static bool unchanged_root(Context *ctx,size_t i)
{
    char root[180];
    destination(ctx,ctx->plan.profiles[i].map.target,root,sizeof(root));
    const FSStat *before=&ctx->roots[i];
    FSStat after;
    return FSGetStat(&ctx->fs,&ctx->cmd,root,&after,FS_ERROR_FLAG_ALL)==FS_STATUS_OK &&
           after.entryId==before->entryId && after.owner==before->owner && after.group==before->group &&
           after.mode==before->mode && after.flags==before->flags &&
           (!(before->flags & FS_STAT_QUOTA) || before->quotaSize==after.quotaSize);
}

bool restore_compare(const char *zip,uint64_t title,bool usb,const RestoreMap *maps,size_t count,unsigned *same)
{
    if(!zip || !maps || !same || !count || count>BACKUP_PROFILES || (uint32_t)(title>>32)!=0x00050000)return false;
    *same=0;
    BackupInfo archive;
    if(!backup_read_game(zip,title,&archive))return false;
    RestorePlan plan={.title=title,.usb=usb,.count=count};
    for(size_t i=0;i<count;++i) {
        bool present=false;
        for(size_t j=0;j<archive.count;++j)present|=archive.profiles[j].id==maps[i].source;
        if(!present || (!maps[i].source!=!maps[i].target))return false;
        for(size_t j=0;j<i;++j)if(maps[i].target==maps[j].target)return false;
        plan.profiles[i].map=maps[i];
    }
    Context *ctx=open_context(&plan);
    if(!ctx)return false;
    bool ok=directory(ctx,ctx->base)==1 && published_profiles(ctx);
    for(size_t i=0;ok && i<count;++i) {
        bool equal=false;
        ok=running() && compare_profile(ctx,zip,i,maps[i].source,false,&equal);
        if(ok && equal)++*same;
    }
    close_context(ctx);
    return ok && running();
}

/* Bounded, read-only preview. The restoration transaction revalidates
 * profiles, bytes, quota and free space when the user confirms. */
typedef struct {
    const RestoreMap *maps;
    size_t count;
    uint64_t title;
    RestorePreview *preview;
} PreviewSource;

static bool preview_source_entry(void *opaque,uint64_t title,uint32_t id,const char *relative,
    bool folder,FILE *file,uint16_t method,uint32_t packed,uint32_t size,uint32_t crc)
{
    (void)relative;(void)file;(void)method;(void)packed;(void)crc;
    PreviewSource *src=(PreviewSource *)opaque;
    if(!running())return false;
    if(title!=src->title)return true;
    for(size_t i=0;i<src->count;++i)if(src->maps[i].source==id){
        if(!folder) {
            src->preview[i].source_known=true;
            if(UINT64_MAX-src->preview[i].source_bytes<size)return false;
            src->preview[i].source_bytes+=size;
        }
    }
    return true;
}

static bool preview_target_tree(Context *ctx,const char *path,unsigned depth,unsigned *remaining,
                                uint64_t *bytes,FSTime *latest)
{
    if(depth>=24 || !running() || !*remaining)return false;
    FSDirectoryHandle dir;
    if(FSOpenDir(&ctx->fs,&ctx->cmd,path,&dir,FS_ERROR_FLAG_ALL)!=FS_STATUS_OK)return false;
    FSDirectoryEntry e;int rc;bool ok=true;
    while(ok && (rc=FSReadDir(&ctx->fs,&ctx->cmd,dir,&e,FS_ERROR_FLAG_ALL))==FS_STATUS_OK){
        e.name[sizeof(e.name)-1]=0;
        if(!strcmp(e.name,".") || !strcmp(e.name,"..") || !strncasecmp(e.name,".cream-",7))continue;
        if(!running() || !*remaining || strpbrk(e.name,"/\\:") || (e.info.flags&FS_STAT_LINK)){ok=false;break;}
        --*remaining;
        if(e.info.flags&FS_STAT_DIRECTORY){
            char child[RESTORE_PATH];
            int n=snprintf(child,sizeof(child),"%s/%s",path,e.name);
            ok=n>0 && n<(int)sizeof(child) && preview_target_tree(ctx,child,depth+1,remaining,bytes,latest);
        }else{
            if(UINT64_MAX-*bytes<e.info.size){ok=false;break;}
            *bytes+=e.info.size;if(e.info.modified>*latest)*latest=e.info.modified;
        }
    }
    FSCloseDir(&ctx->fs,&ctx->cmd,dir,FS_ERROR_FLAG_ALL);
    return ok && rc==FS_STATUS_END;
}

bool restore_describe(const char *zip,uint64_t title,bool usb,const RestoreMap *maps,size_t count,
                      RestorePreview preview[BACKUP_PROFILES],char source_date[11])
{
    if(!zip || !maps || !preview || !source_date || !count || count>BACKUP_PROFILES ||
       (uint32_t)(title>>32)!=0x00050000)return false;
    memset(preview,0,sizeof(*preview)*BACKUP_PROFILES);source_date[0]=0;
    struct stat st;
    if(stat(zip,&st)!=0 || !S_ISREG(st.st_mode))return false;
    struct tm when;
    if(st.st_mtime>0 && localtime_r(&st.st_mtime,&when) && when.tm_year>80)
        strftime(source_date,11,"%Y-%m-%d",&when);
    PreviewSource source={.maps=maps,.count=count,.title=title,.preview=preview};
    if(!backup_read(zip,NULL,preview_source_entry,&source))return false;
    RestorePlan plan={.title=title,.usb=usb,.count=count};
    for(size_t i=0;i<count;++i){
        if(!preview[i].source_known || (!maps[i].source!=!maps[i].target) || !local_account(maps[i].target))return false;
        plan.profiles[i].map=maps[i];
    }
    Context *ctx=open_context(&plan);
    if(!ctx)return false;
    bool valid=directory(ctx,ctx->base)==1 && published_profiles(ctx);
    unsigned remaining=8192;
    for(size_t i=0;valid && i<count;++i){
        char root[180];FSTime latest=0;
        destination(ctx,maps[i].target,root,sizeof(root));
        preview[i].destination_known=preview_target_tree(ctx,root,0,&remaining,&preview[i].destination_bytes,&latest);
        if(preview[i].destination_known && latest){
            OSCalendarTime t={0};FSTimeToCalendarTime(latest,&t);
            if(t.tm_year>1980 && t.tm_year<=9999 && t.tm_mon>=0 && t.tm_mon<12 && t.tm_mday>=1 && t.tm_mday<=31)
                snprintf(preview[i].destination_date,11,"%04d-%02d-%02d",t.tm_year,t.tm_mon+1,t.tm_mday);
        }
    }
    close_context(ctx);
    return valid && running();
}

bool restore_apply(const char *mount, const char *zip, uint64_t title, bool usb,
                   const RestoreMap *profiles, size_t count, RestoreIncident *incident)
{
    if(!incident)return false;
    incident->backup[0]=0;incident->title_id=title;incident->usb=usb;
    if (!zip || !profiles || !count || count > BACKUP_PROFILES || (uint32_t)(title >> 32) != 0x00050000) {
        incident_text(incident,"Selecciona un juego Wii U y al menos un destino válido.");
        return false;
    }
    char journal[420], committed[420], retry[420];
    if (!disk_path(journal, sizeof(journal), mount, "creamcloud-restauracion.pendiente")) return false;
    disk_path(committed, sizeof(committed), mount, "creamcloud-restauracion.confirmada");
    disk_path(retry, sizeof(retry), mount, "creamcloud-restauracion.reintento");
    struct stat st;
    if (stat(journal, &st) == 0) {
        incident->pending = true;
        incident_text(incident, "Hay una recuperación pendiente en la SD.");
        return false;
    }
    if (errno!=ENOENT) {
        incident_text(incident,"No se pudo revisar el registro de la SD. Sin cambios.");
        return false;
    }
    BackupInfo archive;
    if (!backup_read_game(zip,title,&archive)) {
        incident_text(incident, "El ZIP no contiene el juego seleccionado.");
        return false;
    }
    /* Verify received bytes before opening the live volume or writing a safety copy.
       Incomplete/damaged archives must never initiate save publication. */
    if (!backup_verify_game(zip,title,running)) {
        incident_text(incident,running() ? "El respaldo tiene datos dañados o incompletos. Sin cambios." :
                                          "Verificación cancelada. Sin cambios.");
        return false;
    }
    RestorePlan plan = {.magic = JOURNAL_MAGIC, .job = (uint32_t)OSGetSystemTime(),
                        .title = title, .usb = usb, .count = count};
    if (strlen(zip) >= sizeof(plan.zip)) return false;
    strcpy(plan.zip, zip);
    describe_incident(incident,&plan);
    for (size_t i = 0; i < count; ++i) {
        bool present = false;
        for (size_t j = 0; j < archive.count; ++j) present |= archive.profiles[j].id == profiles[i].source;
        if (!present || (!profiles[i].source != !profiles[i].target)) return false;
        for (size_t j = 0; j < i; ++j)
            if (profiles[i].target == profiles[j].target) {
                incident_text(incident, "Dos perfiles no pueden compartir el mismo destino.");
                return false;
            }
        plan.profiles[i].map = profiles[i];
    }
    Context *ctx = open_context(&plan);
    if (!ctx) return false;
    if (directory(ctx,ctx->base) != 1) {
        incident_text(incident,"Inicia el juego y guarda primero en ese dispositivo.");
        close_context(ctx);
        return false;
    }
    ACPDeviceType device = usb ? ACP_DEVICE_TYPE_USB : ACP_DEVICE_TYPE_MLC;
    if (ACPGetTitleSaveMetaXml(title, &ctx->meta, device) != ACP_RESULT_SUCCESS &&
        ACPGetTitleMetaXml(title, &ctx->meta) != ACP_RESULT_SUCCESS) {
        incident_text(incident, "No se pudo leer la cuota del juego.");
        close_context(ctx);
        return false;
    }
    for (size_t i = 0; i < count; ++i) {
        if (!(profiles[i].target ? ctx->meta.account_save_size : ctx->meta.common_save_size)) {
            incident_text(incident, "El juego no admite este tipo de guardado.");
            close_context(ctx);
            return false;
        }
    }
    RestoreEstimate estimate = { .plan = &ctx->plan };
    if (!backup_read(zip, NULL, measure_restore_entry, &estimate)) {
        incident_text(incident,estimate.invalid_botw ?
            "BOTW: formato o ruta incompatible con Wii U. Sin cambios." :
            "No se pudo calcular el tamaño de la restauración.");
        close_context(ctx);
        return false;
    }
    if (is_botw(title)) {
        for (size_t i=0;i<count;++i) {
            if (!profiles[i].target || !botw_complete(&estimate.slots[i])) {
                incident_text(incident,"BOTW: elige un perfil con partida completa, sin datos comunes. Sin cambios.");
                close_context(ctx);
                return false;
            }
        }
    }
    if (!published_profiles(ctx)) {
        incident_text(incident,"Falta el guardado registrado de una cuenta en el destino. Sin cambios.");
        close_context(ctx);
        return false;
    }
    // Keep the journal format unchanged. Omit identical destinations from
    // every later step, including staging, backup, rollback and retries.
    RestoreMap changed[BACKUP_PROFILES];
    size_t active=0;
    atomic_store(&progress,1);
    for (size_t i=0;i<count;++i) {
        bool same=false;
        if (!compare_profile(ctx,zip,i,profiles[i].source,false,&same)) {
            incident_text(incident,running() ? "No se pudo comparar el respaldo y el destino. Sin cambios." :
                                              "Restauración cancelada. Sin cambios.");
            close_context(ctx);
            return false;
        }
        if (!same) {
            ctx->plan.profiles[active]=ctx->plan.profiles[i];
            changed[active++]=profiles[i];
        }
        atomic_store(&progress,1+(unsigned)(2*(i+1)/count));
    }
    size_t skipped=count-active;
    if (!active) {
        close_context(ctx);
        if (incident->can_retry && (remove(retry)==0 || errno==ENOENT)) incident->can_retry=false;
        incident_text(incident,"El contenido ya coincide. No se reescribió la partida.");
        atomic_store(&progress,100);
        return true;
    }
    profiles=changed;
    ctx->plan.count=count=active;
    if (skipped) {
        describe_incident(incident,&ctx->plan);
        estimate=(RestoreEstimate){.plan=&ctx->plan};
        if (!backup_read(zip,NULL,measure_restore_entry,&estimate)) {
            incident_text(incident,"No se pudo comprobar la selección. Sin cambios.");
            close_context(ctx);
            return false;
        }
    }
    uint64_t free_bytes;
    if (FSGetFreeSpaceSize(&ctx->fs, &ctx->cmd, ctx->base, &free_bytes, FS_ERROR_FLAG_ALL) != FS_STATUS_OK) {
        incident_text(incident,"No se pudo comprobar el espacio del destino. Sin cambios.");
        close_context(ctx);
        return false;
    }
    if (estimate.bytes > free_bytes) {
        char needed[24], available[24], message[125];
        file_browser_size(needed, sizeof(needed), estimate.bytes);
        file_browser_size(available, sizeof(available), free_bytes);
        snprintf(message, sizeof(message), "Destino sin espacio: se requieren %s y hay %s libres.", needed, available);
        incident_text(incident, message);
        close_context(ctx);
        return false;
    }
    if (sd_free_space(mount, &free_bytes) && free_bytes < 65536) {
        incident_text(incident, "La SD no tiene espacio para el respaldo de seguridad.");
        close_context(ctx);
        return false;
    }
    bool ok=running() && (remove(committed)==0 || errno==ENOENT) && flush_volume(ctx);
    for (size_t i = 0; ok && i < count; ++i) {
        char path[180];
        destination(ctx, profiles[i].target, path, sizeof(path));
        int previous = directory(ctx, path);
        ok = previous == 1;
        ctx->plan.profiles[i].existed = previous == 1;
        if (previous == 1) {
            FSStat info;
            ok = ok && FSGetStat(&ctx->fs,&ctx->cmd,path,&info,FS_ERROR_FLAG_ALL) == FS_STATUS_OK;
            if (ok) {
                ctx->roots[i]=info;
                ctx->plan.profiles[i].modified = info.modified;
                ctx->plan.profiles[i].created = info.created;
                for (const char *kind="nbs"; ok && *kind; ++kind) {
                    temporary(ctx,i,*kind,path,sizeof(path));
                    ok = directory(ctx,path) == 0;
                }
            }
        }
    }
    if (ok) {
        atomic_store(&progress,4);
        if (!keep_previous_backup(mount,ctx,&archive,incident)) {
            incident_text(incident,"No se pudo guardar la copia previa en la SD.");
            close_context(ctx);
            return false;
        }
    }
    if (!ok || !save_plan(journal, &ctx->plan)) {
        incident_text(incident, "No se pudo preparar el destino o guardar el registro en la SD.");
        close_context(ctx);
        return false;
    }
    incident->pending = true;
    incident->can_retry = false;
    const char *step = "Preparar perfil";
    int code = 0;
    uint32_t failed_id = 0;
    char detail[160];
    for (size_t i = 0; ok && i < count; ++i) {
        char path[180];
        failed_id = profiles[i].target;
        temporary(ctx,i,'n',path,sizeof(path));
        step = "Crear carpeta temporal";
        code = FSAMakeDir(ctx->flush_client,path,0x666);
        ok = code == FS_ERROR_OK;
    }
    ctx->work_done = 0;
    ctx->work_total = estimate.work;
    if (ok) atomic_store(&progress, 5);
    ok = ok && backup_read(zip, NULL, stage_entry, ctx);
    const char *failure = "No se pudo extraer o verificar la partida. Revisa el espacio del perfil.";
    for (size_t i = 0; ok && i < count; ++i) {
        if (profiles[i].target && !ctx->staged_file[i]) {
            ok = false;
            failure = "El perfil seleccionado no contiene archivos de guardado. No se aplicó la partida.";
        }
    }
    for (size_t i = 0; ok && i < count; ++i) {
        if (!running()) { ok = false; break; }
        atomic_store(&progress, 85 + (unsigned)(14 * i / count));
        char root[180], before[180], next[180], saved[180];
        failed_id = profiles[i].target;
        destination(ctx,failed_id,root,sizeof(root));
        temporary(ctx,i,'b',before,sizeof(before));
        temporary(ctx,i,'n',next,sizeof(next));
        temporary(ctx,i,'s',saved,sizeof(saved));
        step = "Preparar respaldo";
        code = FSAMakeDir(ctx->flush_client,before,0x666);
        if (!code) {
            step = "Apartar partida anterior";
            code = move_children(ctx,root,before,next,before);
        }
        if (!code) {
            step = "Cerrar respaldo";
            code = FSRename(&ctx->fs,&ctx->cmd,before,saved,FS_ERROR_FLAG_ALL);
        }
        if (!code) {
            step = "Instalar archivos";
            code = move_children(ctx,next,root,NULL,NULL);
        }
        ok = code == 0;
    }
    if (code) {
        snprintf(detail,sizeof(detail),"%s · %s %08x · FS %d",step,usb ? "USB" : "Consola",(unsigned)failed_id,code);
        failure = detail;
    }
    if (!running()) {
        ok = false;
        failure = "Restauración cancelada. Se recuperó el estado anterior.";
    }
    if (ok) atomic_store(&progress, 99);
    if (ok && !flush_volume(ctx)) {
        ok = false;
        failure = "No se pudo sincronizar el almacenamiento.";
    }
    if (ok && !published_profiles(ctx)) {
        ok = false;
        failure = "Wii U no detectó el perfil. Se revirtió la operación.";
    }
    for (size_t i=0;ok && i<count;++i) {
        bool same=false;
        if (!unchanged_root(ctx,i) || !compare_profile(ctx,zip,i,profiles[i].source,true,&same) || !same) {
            ok=false;
            failure="Datos o metadatos distintos en el destino. Se revirtió la operación.";
        }
    }
    if (ok && !persist(committed, &plan.job, sizeof(plan.job))) {
        ok = false;
        failure = "Falló la confirmación en la SD. Se restauró el estado anterior.";
    }
    if (!ok) atomic_store(&progress, 101); // rolling back
    bool finished = finalize(mount, ctx, journal, committed, ok, incident);
    if (ok && finished) atomic_store(&progress, 100);
    close_context(ctx);
    if (finished) {
        if (ok) remove(retry);
        if (ok && skipped) snprintf(incident->message,sizeof(incident->message),
            "Se restauraron %u destinos. %u ya coincidían.",(unsigned)active,(unsigned)skipped);
        else incident_text(incident,ok ? "100% · Restauración completada." : failure);
    }
    return ok && finished;
}

static bool restore_retry_checked(const char *mount, RestoreIncident *incident,const RestoreRecoveryReview *review)
{
    char retry[420];
    RestorePlan plan;
    if (incident->pending || !disk_path(retry,sizeof(retry),mount,"creamcloud-restauracion.reintento") ||
        !read_plan(retry,&plan)) return false;
    if(!recovery_matches(&plan,review,false)){incident_text(incident,"Cambió el registro de recuperación. Revísalo otra vez.");return false;}
    describe_incident(incident,&plan);
    Context *ctx = open_context(&plan);
    if (!ctx) return false;
    bool unchanged = directory(ctx,ctx->base) == 1;
    RestoreMap maps[BACKUP_PROFILES];
    for (size_t i = 0; unchanged && i < plan.count; ++i) {
        maps[i] = plan.profiles[i].map;
        if (!local_account(maps[i].target)) { unchanged=false; break; }
        char target[180];
        destination(ctx,maps[i].target,target,sizeof(target));
        int present = directory(ctx,target);
        unchanged = present == plan.profiles[i].existed;
        if (unchanged && present) {
            FSStat info;
            unchanged = FSGetStat(&ctx->fs,&ctx->cmd,target,&info,FS_ERROR_FLAG_ALL) == FS_STATUS_OK &&
                        info.modified == plan.profiles[i].modified && info.created == plan.profiles[i].created;
        }
    }
    close_context(ctx);
    if (!unchanged) {
        incident_text(incident,"Cambió un destino. Abre el respaldo y confirma otra vez los perfiles.");
        return false;
    }
    return restore_apply(mount, plan.zip, plan.title, plan.usb, maps, plan.count, incident);
}

bool restore_retry(const char *mount,RestoreIncident *incident){return restore_retry_checked(mount,incident,NULL);}
bool restore_recovery_apply(const char *mount,const RestoreRecoveryReview *review,RestoreIncident *incident){
    if(!review||!review->title||!review->count||review->count>BACKUP_PROFILES||!incident)return false;
    return review->pending?restore_recover_checked(mount,incident,review):restore_retry_checked(mount,incident,review);
}

bool restore_discard(const char *mount, RestoreIncident *incident)
{
    if (incident->pending) return false;
    char retry[420];
    if (!disk_path(retry,sizeof(retry),mount,"creamcloud-restauracion.reintento")) return false;
    if (remove(retry) != 0 && errno != ENOENT) return false;
    incident->can_retry = false;
    *incident->details = 0;
    incident_text(incident, "Incidencia cerrada. No quedan cambios pendientes.");
    return true;
}

bool restore_log(const char *mount, const RestoreIncident *incident)
{
    char file[420], text[400];
    int n = snprintf(text,sizeof(text),"%s\n%s\n",incident->details,incident->message);
    if (n < 0 || (size_t)n >= sizeof(text) ||
        !disk_path(file,sizeof(file),mount,"creamcloud-incidencia.txt")) return false;
    FILE *log = fopen(file,"w");
    if (!log) return false;
    bool ok = fwrite(text,1,(size_t)n,log) == (size_t)n;
    return fclose(log) == 0 && ok;
}

/* Probe one exact registered local account on the selected physical volume.
 * No fallback to the other volume and no ACP directory registration. */
bool restore_local_account(const SaveExport *game,LocalCopyAccount *account){
    if(!game||!account)return false;
    account->ready=false;account->bytes=account->root_entry=account->root_modified=account->root_created=account->last_modified=0;
    if(!account->id||(uint32_t)(game->title_id>>32)!=0x00050000||!running())return false;
    RestorePlan plan={.title=game->title_id,.usb=game->usb,.count=1};
    plan.profiles[0].map.target=account->id;
    Context *ctx=open_context(&plan);if(!ctx)return false;
    char root[180];destination(ctx,account->id,root,sizeof(root));
    FSStat st;FSTime latest=0;unsigned remaining=8192;uint64_t bytes=0;
    const ACPDeviceType device=game->usb?ACP_DEVICE_TYPE_USB:ACP_DEVICE_TYPE_MLC;
    bool ok=directory(ctx,ctx->base)==1&&published_profiles(ctx)&&
        (ACPGetTitleSaveMetaXml(game->title_id,&ctx->meta,device)==ACP_RESULT_SUCCESS||
         ACPGetTitleMetaXml(game->title_id,&ctx->meta)==ACP_RESULT_SUCCESS)&&ctx->meta.account_save_size&&
        FSGetStat(&ctx->fs,&ctx->cmd,root,&st,FS_ERROR_FLAG_ALL)==FS_STATUS_OK&&
        preview_target_tree(ctx,root,0,&remaining,&bytes,&latest)&&bytes>0&&running();
    if(ok){
        account->bytes=bytes;account->root_entry=st.entryId;account->root_created=st.created;
        account->root_modified=st.modified;account->last_modified=latest;account->ready=true;
    }
    close_context(ctx);return ok;
}

unsigned restore_local_copy_stage(void){return atomic_load(&local_copy_stage);}
static bool local_copy_current(const LocalCopyPlan *plan){
    LocalCopyAccount source=plan->source,target=plan->target;
    return restore_local_account(&plan->game,&source)&&restore_local_account(&plan->game,&target)&&
        local_copy_same_account(&plan->source,&source)&&local_copy_same_account(&plan->target,&target);
}
bool restore_local_copy(const char *mount,const LocalCopyPlan *plan,RestoreIncident *incident){
    if(!incident)return false;
    *incident=(RestoreIncident){0};atomic_store(&local_copy_stage,1);
    if(!mount||!*mount||!local_copy_valid_plan(plan)){
        incident_text(incident,"Elige dos cuentas distintas con partida registrada.");return false;
    }
    incident->title_id=plan->game.title_id;incident->usb=plan->game.usb;
    /* Never supersede another restoration or its retry. */
    RestoreIncident prior={0};restore_inspect(mount,&prior);
    char pending[420],retry[420];struct stat previous;
    if(prior.pending||prior.can_retry||
       !disk_path(pending,sizeof(pending),mount,"creamcloud-restauracion.pendiente")||
       !disk_path(retry,sizeof(retry),mount,"creamcloud-restauracion.reintento")||
       stat(pending,&previous)==0||errno!=ENOENT||stat(retry,&previous)==0||errno!=ENOENT){
        *incident=prior;incident->pending=true;
        incident_text(incident,"Completa la recuperación pendiente antes de copiar.");return false;}
    if(!local_copy_current(plan)){
        incident_text(incident,"Las partidas o cuentas cambiaron. Vuelve a elegir los destinos.");return false;
    }
    /* Unique, exclusive SD staging file. This file contains ONLY the source
       account; the journal owns it if rollback/retry is needed. */
    char path[420],name[150];
    snprintf(name,sizeof(name),".creamcloud-copia-local-%016llx-%08x-%08x-%llx.zip",
        (unsigned long long)plan->game.title_id,(unsigned)plan->source.id,(unsigned)plan->target.id,(unsigned long long)OSGetTime());
    if(!disk_path(path,sizeof(path),mount,name)){
        incident_text(incident,"No se pudo preparar el archivo temporal de la SD.");return false;}
    int fd=open(path,O_CREAT|O_EXCL|O_WRONLY,0600);
    if(fd<0){incident_text(incident,"No se pudo crear el archivo temporal de la SD.");return false;}
    FILE *file=fdopen(fd,"wb");
    if(!file){close(fd);remove(path);incident_text(incident,"No se pudo abrir el archivo temporal de la SD.");return false;}
    ArchiveProfile profile={.id=plan->source.id};
    snprintf(profile.name,sizeof(profile.name),"%s",plan->source.name);
    const char *error=NULL;char detail[180];
    bool ok=archive_save(file,&plan->game,&profile,1,running,true,&error,detail,sizeof(detail))&&fflush(file)==0;
    if(ok&&fsync(fileno(file))!=0&&errno!=ENOSYS&&errno!=ENOTSUP)ok=false;
    if(fclose(file)!=0)ok=false;
    /* backup_read has a hard 128 MiB verifier cap. Explain that refusal
       instead of implying corruption or attempting an unverifiable restore. */
    struct stat packed;
    if(ok&&stat(path,&packed)==0&&packed.st_size>128L*1024*1024){
        remove(path);incident_text(incident,"El respaldo temporal supera el límite de verificación de 128 MiB. Sin cambios.");return false;
    }
    BackupInfo archive={0};RestoreMap original={plan->source.id,plan->source.id};unsigned same=0;
    /* Verify exact identity, all payload CRCs and byte-for-byte source tree,
       using the frozen physical volume instead of the archive fallback path. */
    if(ok)ok=backup_read(path,&archive,NULL,NULL)&&archive.title_id==plan->game.title_id&&
        !archive.multiple_games&&archive.game_count==1&&archive.count==1&&archive.profiles[0].id==plan->source.id&&
        backup_verify_game(path,plan->game.title_id,running)&&
        restore_compare(path,plan->game.title_id,plan->game.usb,&original,1,&same)&&same==1;
    if(!ok||!running()||!local_copy_current(plan)){
        remove(path);incident_text(incident,running()?"No se pudo verificar el origen o la partida cambió. Sin cambios.":"Copia cancelada. Sin cambios.");
        return false;
    }
    atomic_store(&local_copy_stage,2);
    const RestoreMap map={plan->source.id,plan->target.id};
    /* Exactly one destination. restore_apply first compares, saves and
       verifies its existing backup, then journals, stages, verifies and
       rolls back on errors. It never receives source/common/other IDs. */
    ok=restore_apply(mount,path,plan->game.title_id,plan->game.usb,&map,1,incident);
    if(!incident->pending&&!incident->can_retry)remove(path);
    return ok;
}
