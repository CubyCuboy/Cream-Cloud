#include "archive.h"
#include <pthread.h>

#include <coreinit/filesystem.h>
#include <coreinit/debug.h>
#include <nn/acp/save.h>
#include <mocha/mocha.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <zlib.h>

enum { CHUNK = 32 * 1024, MAX_PATH = 1024, MAX_DEPTH = 32 };
typedef struct {
    char *name;
    uint32_t start, crc, size;
    bool directory;
} Entry;

typedef struct {
    FILE *zip;
    FSClient fs;
    FSCmdBlock cmd;
    Entry *entries;
    size_t count, capacity;
    uint8_t buffer[CHUNK] __attribute__((aligned(64)));
    bool (*running)(void);
    const char *error;
    bool permission_attempted;
    MochaUtilsStatus permission_status;
    char detail[180];
    unsigned long limit;
} Writer;

static Writer writer;
static pthread_mutex_t archive_lock = PTHREAD_MUTEX_INITIALIZER;

void archive_component(char *out, size_t size, const char *name)
{
    size_t i = 0;
    while (i + 1 < size && name[i]) {
        unsigned char c = name[i];
        out[i++] = c < 32 || strchr("<>:\"/\\|?*", c) ? '_' : c;
    }
    while (i && (out[i - 1] == '.' || out[i - 1] == ' ')) --i;
    out[i] = 0;
    if (!i) snprintf(out, size, "Guardado");
}

static bool put(Writer *w, const void *data, size_t size)
{
    if (w->error) return false;
    long offset = ftell(w->zip);
    if (offset < 0 || (unsigned long)offset + size > w->limit) {
        w->error = w->limit == SAVE_ARCHIVE_LIMIT ? "El ZIP supera el límite de 256 MiB del receptor." :
                   "El ZIP supera el tamaño máximo del respaldo en SD.";
        return false;
    }
    if (fwrite(data, 1, size, w->zip) != size) {
        w->error = "No se pudo escribir el ZIP temporal en la SD.";
        return false;
    }
    return true;
}

static void word(Writer *w, uint16_t n)
{
    uint8_t b[] = { n, n >> 8 };
    put(w, b, sizeof(b));
}

static void dword(Writer *w, uint32_t n)
{
    word(w, n);
    word(w, n >> 16);
}

static bool alive(Writer *w)
{
    if (w->error) return false;
    if (!w->running()) {
        w->error = "Transferencia cancelada.";
        return false;
    }
    return true;
}

static Entry *start_entry(Writer *w, const char *name, bool directory)
{
    if (!alive(w)) return NULL;
    if (w->count >= UINT16_MAX) {
        w->error = "Hay demasiados archivos para un ZIP estándar.";
        return NULL;
    }
    if (w->count == w->capacity) {
        size_t capacity = w->capacity ? w->capacity * 2 : 64;
        Entry *entries = realloc(w->entries, capacity * sizeof(*entries));
        if (!entries) {
            w->error = "Memoria insuficiente para crear el ZIP.";
            return NULL;
        }
        w->entries = entries;
        w->capacity = capacity;
    }
    char *copy = strdup(name);
    if (!copy) {
        w->error = "Memoria insuficiente para crear el ZIP.";
        return NULL;
    }
    Entry *entry = &w->entries[w->count++];
    *entry = (Entry){copy, (uint32_t)ftell(w->zip), 0, 0, directory};
    dword(w, 0x04034b50);
    word(w, 20);
    word(w, directory ? 0x0800 : 0x0808);
    word(w, 0);
    word(w, 0);
    word(w, 0x0021);
    dword(w, 0);
    dword(w, 0);
    dword(w, 0);
    word(w, (uint16_t)strlen(name));
    word(w, 0);
    put(w, name, strlen(name));
    return w->error ? NULL : entry;
}

int archive_request_save_access(FSClient *client, int flush_client)
{
    static pthread_mutex_t mocha_lock = PTHREAD_MUTEX_INITIALIZER;
    pthread_mutex_lock(&mocha_lock);
    MochaUtilsStatus status = Mocha_InitLibrary();
    if (status == MOCHA_RESULT_SUCCESS) {
        status = Mocha_UnlockFSClient(client);
        if (status == MOCHA_RESULT_SUCCESS && flush_client >= 0)
            status = Mocha_UnlockFSClientEx(flush_client);
        Mocha_DeInitLibrary();
    }
    pthread_mutex_unlock(&mocha_lock);
    return status;
}

static bool enable_save_access(Writer *w, int status)
{
    if (status != FS_STATUS_PERMISSION_ERROR || w->permission_attempted || !alive(w))
        return false;
    w->permission_attempted = true;
    w->permission_status = archive_request_save_access(&w->fs,-1);
    return w->permission_status == MOCHA_RESULT_SUCCESS;
}

static void read_error(Writer *w, const char *operation, const char *source, int status)
{
    const char *name = strrchr(source,'/');
    snprintf(w->detail,sizeof(w->detail),"%s: %.80s (Wii U %d).",
             operation,name ? name+1 : source,status);
    if (status == FS_STATUS_PERMISSION_ERROR && w->permission_attempted)
        snprintf(w->detail,sizeof(w->detail),"Acceso al guardado denegado: %.65s (Wii U %d, Mocha %d).",
                 name ? name+1 : source,status,w->permission_status);
    OSReport("CreamCloud: %s\n",w->detail);
    w->error = w->detail;
}

static bool add_file(Writer *w, const char *source, const char *path)
{
    FSFileHandle file;
    int status = FSOpenFile(&w->fs, &w->cmd, source, "r", &file, FS_ERROR_FLAG_ALL);
    if (enable_save_access(w,status))
        status = FSOpenFile(&w->fs,&w->cmd,source,"r",&file,FS_ERROR_FLAG_ALL);
    if (status < 0) {
        read_error(w,"No se pudo abrir el archivo",source,status);
        return false;
    }
    FSStat stat;
    status = FSGetStatFile(&w->fs, &w->cmd, file, &stat, FS_ERROR_FLAG_ALL);
    const bool know_size = status == FS_STATUS_OK;
    Entry *entry = start_entry(w, path, false);
    if (entry) while (alive(w)) {
        int bytes = FSReadFile(&w->fs, &w->cmd, w->buffer, 1, sizeof(w->buffer),
                               file, 0, FS_ERROR_FLAG_ALL);
        if (enable_save_access(w,bytes)) continue;
        if (bytes == 0 || bytes == FS_STATUS_END) break;
        if (bytes < 0 || (size_t)bytes > sizeof(w->buffer)) {
            read_error(w,"No se pudo leer el archivo",source,bytes);
            break;
        }
        if (!put(w, w->buffer, (size_t)bytes)) break;
        entry->crc = crc32(entry->crc, w->buffer, (uInt)bytes);
        entry->size += (uint32_t)bytes;
    }
    FSCloseFile(&w->fs, &w->cmd, file, FS_ERROR_FLAG_ALL);
    if (entry && !w->error && know_size && entry->size != stat.size)
        w->error = "La lectura de la partida terminó antes de completar el archivo.";
    if (entry && !w->error) {
        dword(w, 0x08074b50);
        dword(w, entry->crc);
        dword(w, entry->size);
        dword(w, entry->size);
    }
    return !w->error;
}

static bool add_dir(Writer *w, const char *source, const char *path, unsigned depth)
{
    if (!alive(w)) return false;
    if (depth >= MAX_DEPTH) {
        w->error = "La ruta del guardado es demasiado profunda.";
        return false;
    }
    FSDirectoryHandle handle;
    int opened = FSOpenDir(&w->fs, &w->cmd, source, &handle, FS_ERROR_FLAG_ALL);
    if (enable_save_access(w,opened))
        opened = FSOpenDir(&w->fs,&w->cmd,source,&handle,FS_ERROR_FLAG_ALL);
    if (opened < 0) {
        read_error(w,"No se pudo abrir la carpeta del perfil",source,opened);
        return false;
    }
    start_entry(w, path, true);
    FSDirectoryEntry item;
    while (alive(w)) {
        int status = FSReadDir(&w->fs, &w->cmd, handle, &item, FS_ERROR_FLAG_ALL);
        if (enable_save_access(w,status)) continue;
        if (status == FS_STATUS_END) break;
        if (status != FS_STATUS_OK) {
            read_error(w,"No se pudo listar el perfil",source,status);
            break;
        }
        item.name[sizeof(item.name) - 1] = 0;
        if (!strcmp(item.name, ".") || !strcmp(item.name, "..")) continue;
        const bool directory = (item.info.flags & FS_STAT_DIRECTORY) != 0;
        if (!item.name[0] || strpbrk(item.name, "/\\:") || (item.info.flags & FS_STAT_LINK)) {
            w->error = "La partida contiene una ruta que no se puede exportar.";
            break;
        }
        char child_source[MAX_PATH], child_path[MAX_PATH];
        int n = snprintf(child_source, sizeof(child_source), "%s/%s", source, item.name);
        int m = snprintf(child_path, sizeof(child_path), "%s%s%s", path, item.name, directory ? "/" : "");
        if (n < 0 || m < 0 || n >= MAX_PATH || m >= MAX_PATH) {
            w->error = "La ruta del guardado es demasiado larga.";
            break;
        }
        if (directory) add_dir(w, child_source, child_path, depth + 1);
        else add_file(w, child_source, child_path);
    }
    FSCloseDir(&w->fs, &w->cmd, handle, FS_ERROR_FLAG_ALL);
    return !w->error;
}

static void finish(Writer *w)
{
    uint32_t start = (uint32_t)ftell(w->zip);
    for (size_t i = 0; i < w->count && alive(w); ++i) {
        Entry *e = &w->entries[i];
        dword(w, 0x02014b50);
        word(w, 20);
        word(w, 20);
        word(w, e->directory ? 0x0800 : 0x0808);
        word(w, 0);
        word(w, 0);
        word(w, 0x0021);
        dword(w, e->crc);
        dword(w, e->size);
        dword(w, e->size);
        word(w, (uint16_t)strlen(e->name));
        word(w, 0);
        word(w, 0);
        word(w, 0);
        word(w, 0);
        dword(w, e->directory ? 0x10 : 0);
        dword(w, e->start);
        put(w, e->name, strlen(e->name));
    }
    uint32_t size = (uint32_t)ftell(w->zip) - start;
    dword(w, 0x06054b50);
    word(w, 0);
    word(w, 0);
    word(w, (uint16_t)w->count);
    word(w, (uint16_t)w->count);
    dword(w, size);
    dword(w, start);
    word(w, 0);
}

static bool start_archive(Writer *w, FILE *zip, bool (*running)(void), bool local_copy, const char **error)
{
    w->zip = zip;
    w->running = running;
    w->error = NULL;
    w->permission_attempted = false;
    w->permission_status = MOCHA_RESULT_LIB_UNINITIALIZED;
    w->limit = local_copy ? 0x7ffffffful : SAVE_ARCHIVE_LIMIT;
    if (FSAddClient(&w->fs, FS_ERROR_FLAG_ALL) < 0) {
        *error = "No se pudo acceder al almacenamiento de Wii U.";
        return false;
    }
    FSInitCmdBlock(&w->cmd);
    return true;
}

static uint32_t get_save_dirs(const SaveExport *save, ACPSaveDirInfo *dirs)
{
    uint32_t count = 0;
    ACPDeviceType device = save->usb ? ACP_DEVICE_TYPE_USB : ACP_DEVICE_TYPE_MLC;
    if (ACPGetTitleSaveDirEx(save->title_id, device, 0, dirs, ARCHIVE_PROFILES, &count) != ACP_RESULT_SUCCESS &&
        ACPGetTitleSaveDirExWithoutMetaCheck(save->title_id, device, 0, dirs, ARCHIVE_PROFILES,
                                             &count) != ACP_RESULT_SUCCESS) return 0;
    return count > ARCHIVE_PROFILES ? ARCHIVE_PROFILES : count;
}

static void add_game(Writer *w, const SaveExport *save, const ArchiveProfile *profiles, size_t count)
{
    static ACPSaveDirInfo locations[ARCHIVE_PROFILES] __attribute__((aligned(64)));
    uint32_t found = get_save_dirs(save,locations);
    char game[128];
    archive_component(game, sizeof(game), save->game);
    const unsigned high = (unsigned)(save->title_id >> 32), low = (unsigned)save->title_id;
    for (size_t i = 0; i < count && alive(w); ++i) {
        uint32_t id = profiles[i].id;
        const char *name = profiles[i].name;
        char account[100], user[12], source[160], path[384];
        archive_component(account, sizeof(account), name);
        if (id) snprintf(user, sizeof(user), "%08x", (unsigned)id);
        else strcpy(user, "common");
        snprintf(source, sizeof(source), "/vol/%s/usr/save/%08x/%08x/user/%s",
                 save->usb ? "storage_usb01" : "storage_mlc01", high, low, user);
        char folder[116];
        snprintf(folder, sizeof(folder), id ? "%s [%08X]" : "%s", account, (unsigned)id);
        snprintf(path, sizeof(path), "%s/%s/mlc01/usr/save/%08x/%08x/user/%s/",
                 game, folder, high, low, user);
        FSStat stat;
        if (FSGetStat(&w->fs,&w->cmd,source,&stat,FS_ERROR_FLAG_ALL) < 0) {
            for (uint32_t j = 0; j < found; ++j) {
                if (locations[j].persistentId != id) continue;
                char candidate[sizeof(locations[j].path)+1];
                memcpy(candidate,locations[j].path,sizeof(locations[j].path));
                candidate[sizeof(locations[j].path)] = 0;
                char expected[56];
                snprintf(expected,sizeof(expected),"/usr/save/%08x/%08x/user/%s",high,low,user);
                if (strncmp(candidate,"/vol/",5)) continue;
                const char *suffix = strchr(candidate+5,'/');
                if (!suffix || strcasecmp(suffix,expected)) continue;
                if (FSGetStat(&w->fs,&w->cmd,candidate,&stat,FS_ERROR_FLAG_ALL) == FS_STATUS_OK &&
                    (stat.flags & FS_STAT_DIRECTORY) && !(stat.flags & FS_STAT_LINK)) {
                    snprintf(source,sizeof(source),"%s",candidate);
                    break;
                }
            }
        }
        add_dir(w, source, path, 0);
    }
}

static bool close_archive(Writer *w, const char **error)
{
    if (!w->error && !w->count) w->error = "El juego no tiene partidas para enviar.";
    if (!w->error) finish(w);
    for (size_t i = 0; i < w->count; ++i) free(w->entries[i].name);
    free(w->entries);
    w->entries = NULL;
    w->count = w->capacity = 0;
    FSDelClient(&w->fs, FS_ERROR_FLAG_ALL);
    *error = w->error;
    return !w->error;
}

static bool archive_one(FILE *zip, const SaveExport *save, const ArchiveProfile *profiles,
                  size_t count, bool (*running)(void), bool local_copy, const char **error)
{
    Writer *w = &writer;
    if (!start_archive(w, zip, running, local_copy, error)) return false;
    add_game(w, save, profiles, count);
    return close_archive(w, error);
}

static bool archive_many(FILE *zip, SaveExport *games, size_t count,
                       const ArchiveProfile *only, bool (*running)(void), bool local_copy, const char **error)
{
    Writer *w = &writer;
    if (!start_archive(w, zip, running, local_copy, error)) return false;
    static ACPSaveDirInfo dirs[ARCHIVE_PROFILES] __attribute__((aligned(64)));
    static ArchiveProfile profiles[ARCHIVE_PROFILES];
    for (size_t i = 0; i < count && alive(w); ++i) {
        SaveExport *game = &games[i];
        ACPDeviceType device = game->usb ? ACP_DEVICE_TYPE_USB : ACP_DEVICE_TYPE_MLC;
        uint32_t dirs_count = 0;
        if (ACPGetTitleSaveDirEx(game->title_id, device, 0, dirs, ARCHIVE_PROFILES, &dirs_count) != ACP_RESULT_SUCCESS &&
            ACPGetTitleSaveDirExWithoutMetaCheck(game->title_id, device, 0, dirs, ARCHIVE_PROFILES,
                                                 &dirs_count) != ACP_RESULT_SUCCESS) {
            w->error = "No se pudieron leer los perfiles de un juego del respaldo.";
            break;
        }
        size_t selected = 0;
        for (uint32_t j = 0; j < dirs_count && j < ARCHIVE_PROFILES; ++j) {
            uint32_t id = dirs[j].persistentId;
            if (only && id != only->id) continue;
            bool duplicate = false;
            for (size_t k = 0; k < selected; ++k) duplicate |= profiles[k].id == id;
            if (duplicate) continue;
            profiles[selected].id = id;
            if (only) snprintf(profiles[selected].name, sizeof(profiles[selected].name), "%s", only->name);
            else saves_account_label(id, profiles[selected].name, sizeof(profiles[selected].name));
            ++selected;
        }
        if (!selected) continue;
        SaveExport output = *game;
        saves_export_title_name(&output);
        /* The title ID separates titles with identical names in a multi-game ZIP. */
        char folder[128];
        snprintf(folder, sizeof(folder), "%.96s [%016llX]", output.game,
                 (unsigned long long)output.title_id);
        snprintf(output.game, sizeof(output.game), "%s", folder);
        add_game(w, &output, profiles, selected);
    }
    return close_archive(w, error);
}




bool archive_save(FILE *zip, const SaveExport *save, const ArchiveProfile *profiles,
                  size_t count, bool (*running)(void), bool local_copy, const char **error, char *detail, size_t detail_size)
{
    pthread_mutex_lock(&archive_lock);
    bool ok = archive_one(zip, save, profiles, count, running, local_copy, error);
    if (!ok && *error == writer.detail && detail_size) {
        snprintf(detail,detail_size,"%s",writer.detail);
        *error = detail;
    } else if (!ok && *error == writer.detail) *error = "Error al leer la partida.";
    pthread_mutex_unlock(&archive_lock);
    return ok;
}

bool archive_save_many(FILE *zip, SaveExport *games, size_t count, const ArchiveProfile *only,
                       bool (*running)(void), bool local_copy, const char **error, char *detail, size_t detail_size)
{
    pthread_mutex_lock(&archive_lock);
    bool ok = archive_many(zip, games, count, only, running, local_copy, error);
    if (!ok && *error == writer.detail && detail_size) {
        snprintf(detail,detail_size,"%s",writer.detail);
        *error = detail;
    } else if (!ok && *error == writer.detail) *error = "Error al leer la partida.";
    pthread_mutex_unlock(&archive_lock);
    return ok;
}
