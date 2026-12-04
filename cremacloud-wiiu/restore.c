#include "restore.h"
#include "archive.h"
#include "saves.h"

#include <coreinit/filesystem.h>
#include <coreinit/filesystem_fsa.h>
#include <coreinit/time.h>
#include <errno.h>
#include <stdlib.h>
#include <stdatomic.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include <zlib.h>

enum { COPY_BUFFER = 16384, RESTORE_PATH = 680, JOURNAL_MAGIC = 0x43435232 };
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
    char base[128];
    unsigned char input[COPY_BUFFER];
    unsigned char output[COPY_BUFFER] __attribute__((aligned(64)));
} Context;

static atomic_bool stop_restore;

void restore_request_cancel(void) { atomic_store(&stop_restore, true); }
void restore_clear_cancel(void) { atomic_store(&stop_restore, false); }
static bool running(void) { return !atomic_load(&stop_restore); }

static void incident_text(RestoreIncident *incident, const char *text)
{
    snprintf(incident->message, sizeof(incident->message), "%s", text);
}

static void describe_incident(RestoreIncident *incident, const RestorePlan *plan)
{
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
    snprintf(out, capacity, "%s/.cream-%08x-%c-%u", ctx->base,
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
    return FSMakeDir(&ctx->fs, &ctx->cmd, path, FS_ERROR_FLAG_ALL) == FS_STATUS_OK ||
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
    return plan->magic == JOURNAL_MAGIC && plan->count &&
           plan->count <= BACKUP_PROFILES && (uint32_t)(plan->title >> 32) == 0x00050000 &&
           memchr(plan->zip, 0, sizeof(plan->zip));
}

static Context *open_context(const RestorePlan *plan)
{
    Context *ctx = aligned_alloc(64, (sizeof(Context) + 63) & ~(size_t)63);
    if (!ctx) return NULL;
    ctx->plan = *plan;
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
    snprintf(ctx->base, sizeof(ctx->base), "/vol/storage_%s01/usr/save/%08x/%08x/user",
             plan->usb ? "usb" : "mlc", (unsigned)(plan->title >> 32), (unsigned)plan->title);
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

int restore_probe(uint64_t title, bool usb, uint32_t target, bool *has_base)
{
    RestorePlan plan = {.title=title,.usb=usb};
    Context *ctx = open_context(&plan);
    *has_base = false;
    if (!ctx) return -1;
    int base = directory(ctx,ctx->base);
    *has_base = base == 1;
    int result = -1;
    if (*has_base) {
        char path[180];
        destination(ctx,target,path,sizeof(path));
        result = directory(ctx,path);
    }
    close_context(ctx);
    return result;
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
    }
    FSCloseFile(&ctx->fs, &ctx->cmd, handle, FS_ERROR_FLAG_ALL);
    return (n == 0 || n == FS_STATUS_END) && read == size && check == crc;
}

static bool extract_file(Context *ctx, FILE *zip, const char *path,
                         uint16_t method, uint32_t packed, uint32_t size, uint32_t wanted)
{
    FSStat info;
    if (FSGetStat(&ctx->fs, &ctx->cmd, path, &info, FS_ERROR_FLAG_ALL) != FS_STATUS_NOT_FOUND) return false;
    FSFileHandle handle;
    if (FSOpenFile(&ctx->fs, &ctx->cmd, path, "w", &handle, FS_ERROR_FLAG_ALL) != FS_STATUS_OK) return false;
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
        if (n > size - copied ||
            (n && FSWriteFile(&ctx->fs, &ctx->cmd, ctx->output, 1, n, handle, 0, FS_ERROR_FLAG_ALL) != (int)n)) {
            ok = false;
            break;
        }
        copied += (uint32_t)n;
        crc = crc32(crc, ctx->output, n);
        if (method && z == Z_STREAM_END) {
            ok = !packed && !stream.avail_in;
            break;
        }
    }
    if (initialized) inflateEnd(&stream);
    if (ok) ok = running() && copied == size && crc == wanted &&
                 FSFlushFile(&ctx->fs, &ctx->cmd, handle, FS_ERROR_FLAG_ALL) == FS_STATUS_OK;
    if (FSCloseFile(&ctx->fs, &ctx->cmd, handle, FS_ERROR_FLAG_ALL) != FS_STATUS_OK) ok = false;
    return ok && flush_and_verify(ctx, path, size, wanted);
}

static bool stage_entry(void *context, uint64_t title, uint32_t profile, const char *relative,
                        bool is_directory, FILE *zip, uint16_t method, uint32_t packed,
                        uint32_t size, uint32_t crc)
{
    Context *ctx = context;
    if (!running()) return false;
    if (title != ctx->plan.title) return true;
    if (!*relative) return is_directory;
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
            fseek(zip, original, SEEK_SET) || !extract_file(ctx, zip, path, method, packed, size, crc)) return false;
    }
    return true;
}

static bool return_to_previous(Context *ctx, bool committed)
{
    if (directory(ctx, ctx->base) != 1) return false;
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

bool restore_recover(const char *mount, RestoreIncident *incident)
{
    char journal[420], committed[420], retry[420];
    if (!disk_path(journal, sizeof(journal), mount, "creamcloud-restauracion.pendiente")) return false;
    disk_path(committed, sizeof(committed), mount, "creamcloud-restauracion.confirmada");
    disk_path(retry, sizeof(retry), mount, "creamcloud-restauracion.reintento");
    struct stat st;
    if (stat(journal, &st) != 0) {
        RestorePlan previous;
        incident->can_retry = read_plan(retry, &previous);
        if (incident->can_retry) {
            describe_incident(incident,&previous);
            incident_text(incident,"Operación revertida. Puedes revisar el destino y volver a intentarlo.");
        }
        return false;
    }
    RestorePlan plan;
    if (!read_plan(journal, &plan)) {
        incident->pending = true;
        incident_text(incident, "No se pudo leer el registro de recuperación de la SD.");
        return false;
    }
    describe_incident(incident,&plan);
    Context *ctx = open_context(&plan);
    if (!ctx) { incident->pending = true; incident_text(incident, "No se pudo abrir el almacenamiento para recuperar."); return false; }
    bool applied = committed_job(committed, plan.job);
    bool ok = finalize(mount, ctx, journal, committed, applied, incident);
    close_context(ctx);
    if (ok) incident_text(incident, applied ? "Restauración confirmada; limpieza completada." : "Se recuperó el estado anterior.");
    return ok;
}

static bool keep_previous_backup(const char *mount, const Context *ctx, const BackupInfo *archive)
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
    snprintf(name,sizeof(name),"Antes de restaurar-%016llx-%llx.zip",
             (unsigned long long)archive->title_id,(unsigned long long)OSGetTime());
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
    if (ok) ok = backup_read(temp,NULL,NULL,NULL) && rename(temp,final) == 0;
    if (!ok) remove(temp);
    return ok;
}

bool restore_apply(const char *mount, const char *zip, uint64_t title, bool usb,
                   const RestoreMap *profiles, size_t count, RestoreIncident *incident)
{
    if (!zip || !count || count > BACKUP_PROFILES || (uint32_t)(title >> 32) != 0x00050000) {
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
    if (stat(committed, &st) == 0 && remove(committed) != 0) return false;
    BackupInfo archive;
    if (!backup_read_game(zip,title,&archive)) {
        incident_text(incident, "El ZIP no contiene el juego seleccionado.");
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
        incident_text(incident,"No existe el guardado del juego en la memoria elegida. Revisa Consola o USB.");
        close_context(ctx);
        return false;
    }
    bool ok = flush_volume(ctx);
    for (size_t i = 0; ok && i < count; ++i) {
        char path[180];
        temporary(ctx, i, 'n', path, sizeof(path));
        ok = directory(ctx, path) == 0;
        temporary(ctx, i, 'b', path, sizeof(path));
        ok = ok && directory(ctx, path) == 0;
        destination(ctx, profiles[i].target, path, sizeof(path));
        int previous = directory(ctx, path);
        ok = ok && previous >= 0;
        ctx->plan.profiles[i].existed = previous == 1;
        if (previous == 1) {
            FSStat info;
            ok = ok && FSGetStat(&ctx->fs,&ctx->cmd,path,&info,FS_ERROR_FLAG_ALL) == FS_STATUS_OK;
            if (ok) {
                ctx->plan.profiles[i].modified = info.modified;
                ctx->plan.profiles[i].created = info.created;
            }
        }
    }
    if (!ok || !save_plan(journal, &ctx->plan)) {
        incident_text(incident, "No se pudo preparar el destino o guardar el registro en la SD.");
        close_context(ctx);
        return false;
    }
    incident->pending = true;
    incident->can_retry = false;
    for (size_t i = 0; ok && i < count; ++i) {
        char path[180];
        temporary(ctx, i, 'n', path, sizeof(path));
        ok = FSMakeDir(&ctx->fs, &ctx->cmd, path, FS_ERROR_FLAG_ALL) == FS_STATUS_OK;
    }
    ok = ok && backup_read(zip, NULL, stage_entry, ctx);
    const char *failure = "Falló la extracción o verificación del ZIP. Se restauró el estado anterior.";
    if (ok && !keep_previous_backup(mount, ctx, &archive)) {
        ok = false;
        failure = "No se pudo guardar la copia previa en la SD. Se conservaron las partidas.";
    }
    if (ok) for (size_t i = 0; i < count; ++i) {
        if (!running()) { ok = false; break; }
        char target[180], before[180], staged[180];
        destination(ctx, profiles[i].target, target, sizeof(target));
        temporary(ctx, i, 'b', before, sizeof(before));
        temporary(ctx, i, 'n', staged, sizeof(staged));
        if ((ctx->plan.profiles[i].existed && !rename_directory(ctx, target, before)) ||
            !rename_directory(ctx, staged, target)) {
            ok = false;
            failure = "Falló la escritura de un destino. Se restauró el estado anterior.";
            break;
        }
    }
    if (!running()) {
        ok = false;
        failure = "Restauración cancelada. Se recuperó el estado anterior.";
    }
    if (ok && (!flush_volume(ctx) || !persist(committed, &plan.job, sizeof(plan.job)))) {
        ok = false;
        failure = "Falló la confirmación en la SD. Se restauró el estado anterior.";
    }
    bool finished = finalize(mount, ctx, journal, committed, ok, incident);
    close_context(ctx);
    if (finished) {
        if (ok) remove(retry);
        incident_text(incident, ok ? "Restauración completada en todos los perfiles." : failure);
    }
    return ok && finished;
}

bool restore_retry(const char *mount, RestoreIncident *incident)
{
    char retry[420];
    RestorePlan plan;
    if (incident->pending || !disk_path(retry,sizeof(retry),mount,"creamcloud-restauracion.reintento") ||
        !read_plan(retry,&plan)) return false;
    Context *ctx = open_context(&plan);
    if (!ctx) return false;
    bool unchanged = directory(ctx,ctx->base) == 1;
    RestoreMap maps[BACKUP_PROFILES];
    for (size_t i = 0; unchanged && i < plan.count; ++i) {
        maps[i] = plan.profiles[i].map;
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

bool restore_discard(const char *mount, RestoreIncident *incident)
{
    if (incident->pending && !restore_recover(mount, incident)) return false;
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
