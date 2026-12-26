#include "archive.h"
#include <pthread.h>
#include <dirent.h>
#include <sys/stat.h>

#include <coreinit/filesystem.h>
#include <coreinit/debug.h>
#include <nn/acp/save.h>
#include <mocha/mocha.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <zlib.h>
#include <png.h>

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
        w->error = 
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

static pthread_mutex_t mocha_lock = PTHREAD_MUTEX_INITIALIZER;

int archive_request_save_access(FSClient *client, int flush_client)
{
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

// All directory entries and child joins use exactly one trailing slash.
static bool zip_folder(Writer *w, char out[MAX_PATH], const char *path)
{
    size_t n = strlen(path);
    if (!n || n + 2 > MAX_PATH) {
        w->error = "La ruta del respaldo es demasiado larga.";
        return false;
    }
    memcpy(out,path,n);
    if (out[n-1] != '/') out[n++] = '/';
    out[n] = 0;
    return true;
}

static bool add_dir(Writer *w, const char *source, const char *path, unsigned depth, bool skip_missing_root)
{
    if (!alive(w)) return false;
    if (depth >= MAX_DEPTH) {
        w->error = "La ruta del guardado es demasiado profunda.";
        return false;
    }
    char folder[MAX_PATH];
    if (!zip_folder(w,folder,path)) return false;
    FSDirectoryHandle handle;
    int opened = FSOpenDir(&w->fs, &w->cmd, source, &handle, FS_ERROR_FLAG_ALL);
    if (enable_save_access(w,opened))
        opened = FSOpenDir(&w->fs,&w->cmd,source,&handle,FS_ERROR_FLAG_ALL);
    if (opened == FS_STATUS_NOT_FOUND && !depth && skip_missing_root) {
        OSReport("CreamCloud: carpeta de guardado inexistente: %s\n",source);
        return true;
    }
    if (opened < 0) {
        read_error(w,"No se pudo abrir la carpeta del perfil",source,opened);
        return false;
    }
    start_entry(w, folder, true);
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
        int m = snprintf(child_path, sizeof(child_path), "%s%s%s", folder, item.name, directory ? "/" : "");
        if (n < 0 || m < 0 || n >= MAX_PATH || m >= MAX_PATH) {
            w->error = "La ruta del guardado es demasiado larga.";
            break;
        }
        if (directory) add_dir(w, child_source, child_path, depth + 1, false);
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
    w->limit = SAVE_ARCHIVE_LIMIT;
    if (FSAddClient(&w->fs, FS_ERROR_FLAG_ALL) < 0) {
        *error = "No se pudo acceder al almacenamiento de Wii U.";
        return false;
    }
    FSInitCmdBlock(&w->cmd);
    return true;
}

uint32_t archive_save_dirs(const SaveExport *save, ACPSaveDirInfo *dirs)
{
    uint32_t count = 0;
    ACPDeviceType device = save->usb ? ACP_DEVICE_TYPE_USB : ACP_DEVICE_TYPE_MLC;
    if (ACPGetTitleSaveDirEx(save->title_id, device, 0, dirs, ARCHIVE_PROFILES, &count) != ACP_RESULT_SUCCESS &&
        ACPGetTitleSaveDirExWithoutMetaCheck(save->title_id, device, 0, dirs, ARCHIVE_PROFILES,
                                             &count) != ACP_RESULT_SUCCESS) return 0;
    return count > ARCHIVE_PROFILES ? ARCHIVE_PROFILES : count;
}

static void add_game(Writer *w, const SaveExport *save, const ArchiveProfile *profiles, size_t count, bool bulk)
{
    static ACPSaveDirInfo locations[ARCHIVE_PROFILES] __attribute__((aligned(64)));
    uint32_t found = archive_save_dirs(save,locations);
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
        add_dir(w, source, path, 0, bulk);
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
    add_game(w, save, profiles, count, false);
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
        add_game(w, &output, profiles, selected, true);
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

static bool add_memory_file(Writer *w, const char *path, const void *data, size_t size)
{
    Entry *entry = start_entry(w, path, false);
    if (!entry) return false;
    if (size && !put(w, data, size)) return false;
    entry->crc = crc32(0, (const Bytef *)data, (uInt)size);
    entry->size = (uint32_t)size;
    dword(w, 0x08074b50);
    dword(w, entry->crc);
    dword(w, entry->size);
    dword(w, entry->size);
    return !w->error;
}

static bool add_sd_file(Writer *w, const char *source, const char *path)
{
    FILE *file = fopen(source, "rb");
    if (!file) return false;
    Entry *entry = start_entry(w, path, false);
    if (entry) while (alive(w)) {
        size_t bytes = fread(w->buffer, 1, sizeof(w->buffer), file);
        if (!bytes) break;
        if (!put(w, w->buffer, bytes)) break;
        entry->crc = crc32(entry->crc, w->buffer, (uInt)bytes);
        entry->size += (uint32_t)bytes;
    }
    bool read_err = ferror(file);
    fclose(file);
    if (read_err && !w->error) w->error = "Error al leer archivo de la SD.";
    if (entry && !w->error) {
        dword(w, 0x08074b50);
        dword(w, entry->crc);
        dword(w, entry->size);
        dword(w, entry->size);
    }
    return !w->error;
}

static bool add_sd_dir(Writer *w, const char *source, const char *path, unsigned depth)
{
    if (!alive(w) || depth >= MAX_DEPTH) return false;
    char folder[MAX_PATH];
    if (!zip_folder(w,folder,path)) return false;
    DIR *dir = opendir(source);
    if (!dir) return false;
    start_entry(w, folder, true);
    struct dirent *item;
    while (alive(w) && (item = readdir(dir))) {
        if (!strcmp(item->d_name, ".") || !strcmp(item->d_name, "..")) continue;
        char child_src[MAX_PATH], child_dst[MAX_PATH];
        if (snprintf(child_src, sizeof(child_src), "%s/%s", source, item->d_name) >= (int)sizeof(child_src) ||
            snprintf(child_dst, sizeof(child_dst), "%s%s", folder, item->d_name) >= (int)sizeof(child_dst)) continue;
        struct stat st;
        if (stat(child_src, &st) != 0) continue;
        if (S_ISDIR(st.st_mode)) add_sd_dir(w, child_src, child_dst, depth + 1);
        else add_sd_file(w, child_src, child_dst);
    }
    closedir(dir);
    return !w->error;
}

static bool fs_path_exists(Writer *w, const char *path, bool directory)
{
    if (directory) {
        FSDirectoryHandle h;
        int s = FSOpenDir(&w->fs, &w->cmd, path, &h, FS_ERROR_FLAG_ALL);
        if (enable_save_access(w, s)) s = FSOpenDir(&w->fs, &w->cmd, path, &h, FS_ERROR_FLAG_ALL);
        if (s >= 0) { FSCloseDir(&w->fs, &w->cmd, h, FS_ERROR_FLAG_ALL); return true; }
        return false;
    }
    FSFileHandle f;
    int s = FSOpenFile(&w->fs, &w->cmd, path, "r", &f, FS_ERROR_FLAG_ALL);
    if (enable_save_access(w, s)) s = FSOpenFile(&w->fs, &w->cmd, path, "r", &f, FS_ERROR_FLAG_ALL);
    if (s >= 0) { FSCloseFile(&w->fs, &w->cmd, f, FS_ERROR_FLAG_ALL); return true; }
    return false;
}

enum { SEEPROM_BYTES = 512 };

static bool dumpling_entry(const char *root, const char *name, size_t expected)
{
    char path[512];
    struct stat st;
    snprintf(path,sizeof(path),"%s/%s",root,name);
    if (stat(path,&st) != 0) return false;
    return expected ? S_ISREG(st.st_mode) && st.st_size == expected : S_ISDIR(st.st_mode);
}

bool archive_dumpling_root(const char *mount, char out[360], bool need_pair, bool need_mlc)
{
    const char *folders[] = {"/Dumpling/Online Files", "/dumpling/online_files",
                             "/dumpling/Online Files", "/Dumpling/online_files"};
    if (mount && *mount) for (size_t i=0; i<sizeof(folders)/sizeof(*folders); ++i) {
        int n = snprintf(out,360,"%s%s",mount,folders[i]);
        if (n < 0 || n >= 360) continue;
        if (need_mlc && !dumpling_entry(out,"mlc01",0)) continue;
        if (need_pair && (!dumpling_entry(out,"otp.bin",sizeof(WiiUConsoleOTP)) ||
                          !dumpling_entry(out,"seeprom.bin",SEEPROM_BYTES))) continue;
        return true;
    }
    out[0] = 0;
    return false;
}

#include "online_cache.inc"

static bool read_console_pair(FSClient *fs, WiiUConsoleOTP *otp, uint8_t seeprom[SEEPROM_BYTES],
                              const char *mount, OnlineCache *cache)
{
    bool complete = false;
    pthread_mutex_lock(&mocha_lock);
    if (Mocha_InitLibrary() == MOCHA_RESULT_SUCCESS) {
        Mocha_UnlockFSClient(fs);
        // Bundled libmocha returns a status for OTP but a byte count for SEEPROM.
        complete = Mocha_ReadOTP(otp) == MOCHA_RESULT_SUCCESS &&
                   (load_online(mount,otp,cache) ||
                    (int)Mocha_SEEPROMRead(seeprom,0,SEEPROM_BYTES) == SEEPROM_BYTES);
        Mocha_DeInitLibrary();
    }
    pthread_mutex_unlock(&mocha_lock);
    return complete;
}

/* Verify the private ZIP contents before writing its central directory.
 * The writer's entry offsets, lengths and CRCs were derived from local reads.
 * Each payload is reread through the same already-open private staging FILE. */
static bool verify_private_archive(Writer *w)
{
    if(fflush(w->zip)!=0)return false;
    const long end=ftell(w->zip);
    if(end<0)return false;
    bool ok=true;
    for(size_t i=0;i<w->count&&ok&&alive(w);++i){
        const Entry *e=&w->entries[i];
        if(e->directory)continue;
        const uint64_t data=(uint64_t)e->start+30+strlen(e->name);
        if(data>(uint64_t)end||e->size>(uint64_t)end-data||fseek(w->zip,(long)data,SEEK_SET)){ok=false;break;}
        uint32_t crc=crc32(0,Z_NULL,0),remaining=e->size;
        while(remaining&&alive(w)){
            const size_t n=remaining<sizeof(w->buffer)?remaining:sizeof(w->buffer);
            if(fread(w->buffer,1,n,w->zip)!=n){ok=false;break;}
            crc=crc32(crc,w->buffer,(unsigned)n);remaining-=(uint32_t)n;
        }
        if(remaining||crc!=e->crc)ok=false;
    }
    return ok&&alive(w)&&fseek(w->zip,end,SEEK_SET)==0;
}
static bool archive_account_inner(FILE *zip, const char *sd_mount, const ArchiveProfile *accounts, size_t count,
                                  const char *network_mode, bool (*running)(void), bool local_copy, bool strict_private, void (*verifying)(void), const char **error)
{
    Writer *w = &writer;
    if (!count || !accounts) {
        *error = "No hay cuentas seleccionadas para respaldar.";
        return false;
    }
    if (!start_archive(w, zip, running, local_copy, error)) return false;

    bool has_otp = false, has_seeprom = false, has_certs = false;
    WiiUConsoleOTP otp;
    uint8_t seeprom[SEEPROM_BYTES] __attribute__((aligned(64)));
    char dumpling[360]={0};
    OnlineCache cache={0};
    bool cached=false;
    if (read_console_pair(&w->fs,&otp,seeprom,sd_mount,&cache)) {
        if (cache.data) {
            cached=unpack_online(&cache,w,&otp,&has_certs);
            has_otp=has_seeprom=cached;
            release_online(&cache);
            if (!cached && !w->error) w->error="No se pudo preparar la caché online.";
        } else {
            has_otp = add_memory_file(w,"otp.bin",&otp,sizeof(otp));
            if (has_otp) has_seeprom = add_memory_file(w,"seeprom.bin",seeprom,sizeof(seeprom));
        }
        if(!strict_private)archive_dumpling_root(sd_mount,dumpling,false,true);
    } else if (!strict_private&&archive_dumpling_root(sd_mount,dumpling,true,false)) {
        char path[512];
        snprintf(path,sizeof(path),"%s/otp.bin",dumpling);
        has_otp = add_sd_file(w,path,"otp.bin");
        snprintf(path,sizeof(path),"%s/seeprom.bin",dumpling);
        if (has_otp) has_seeprom = add_sd_file(w,path,"seeprom.bin");
        if (!w->error && (!has_otp || !has_seeprom)) w->error = "No se pudieron leer los archivos online de la SD.";
    } else {
        w->error = "Lectura de consola fallida. Revisa Dumpling/Online Files en SD: otp.bin (1024 B) y seeprom.bin (512 B).";
    }

    mbedtls_platform_zeroize(&otp,sizeof(otp));
    mbedtls_platform_zeroize(seeprom,sizeof(seeprom));
    if (!w->error) {
        const char *common_src = "/vol/storage_mlc01/usr/save/system/act/common.dat";
        if (fs_path_exists(w, common_src, false)) {
            add_file(w, common_src, "mlc01/usr/save/system/act/common.dat");
        } else if (*dumpling) {
            char p[512];
            snprintf(p, sizeof(p), "%s/mlc01/usr/save/system/act/common.dat", dumpling);
            struct stat st;
            if (stat(p, &st) == 0) add_sd_file(w, p, "mlc01/usr/save/system/act/common.dat");
        }
    }

    size_t exported = 0;
    for (size_t i = 0; i < count && !w->error && alive(w); ++i) {
        char mlc_src[256], zip_dst[128];
        snprintf(mlc_src, sizeof(mlc_src), "/vol/storage_mlc01/usr/save/system/act/%08x", (unsigned)accounts[i].id);
        snprintf(zip_dst, sizeof(zip_dst), "mlc01/usr/save/system/act/%08x", (unsigned)accounts[i].id);
        size_t first = w->count;
        if (fs_path_exists(w, mlc_src, true)) {
            add_dir(w, mlc_src, zip_dst, 0, false);
        } else if (*dumpling) {
            char sd_src[512];
            snprintf(sd_src, sizeof(sd_src), "%s/mlc01/usr/save/system/act/%08x", dumpling, (unsigned)accounts[i].id);
            struct stat st;
            if (stat(sd_src, &st) == 0 && S_ISDIR(st.st_mode)) add_sd_dir(w, sd_src, zip_dst, 0);
        }
        char account_file[160];
        snprintf(account_file,sizeof(account_file),"%s/account.dat",zip_dst);
        for (size_t k=first; k<w->count; ++k) {
            const Entry *e = &w->entries[k];
            if (!e->directory && e->size && !strcasecmp(e->name,account_file)) {
                ++exported;
                break;
            }
        }
    }

    if (!w->error && exported != count && alive(w)) {
        w->error = "No se pudo leer account.dat de todas las cuentas seleccionadas.";
    }

    bool cached_certs=has_certs;
    if (!w->error && !cached_certs) {
        const char *certs_src = "/vol/storage_mlc01/sys/title/0005001b/10054000/content";
        const char *certs_dst = CERT_ROOT;
        if (fs_path_exists(w, certs_src, true)) {
            has_certs = add_dir(w, certs_src, certs_dst, 0, false);
        } else if (*dumpling) {
            char sd_src[512];
            snprintf(sd_src, sizeof(sd_src), "%s/%s", dumpling, certs_dst);
            struct stat st;
            if (stat(sd_src, &st) == 0 && S_ISDIR(st.st_mode)) has_certs = add_sd_dir(w, sd_src, certs_dst, 0);
        }
    }

    if (!strict_private && has_otp && has_seeprom && (!cached || (!cached_certs && has_certs)) && alive(w))
        store_online(sd_mount,w);
    if (!w->error) {
        const char *net = (network_mode && *network_mode) ? network_mode : "both";
        char manifest[2048];
        int pos = snprintf(manifest, sizeof(manifest),
            "{\n  \"version\": 1,\n  \"type\": \"wiiu-account\",\n  \"network\": \"%s\",\n"
            "  \"hasOtp\": %s,\n  \"hasSeeprom\": %s,\n  \"hasCerts\": %s,\n  \"accounts\": [",
            net, has_otp ? "true" : "false", has_seeprom ? "true" : "false", has_certs ? "true" : "false");
        for (size_t i = 0; i < count && pos > 0 && (size_t)pos + 160 < sizeof(manifest); ++i) {
            char safe_name[128];
            archive_component(safe_name, sizeof(safe_name), accounts[i].name);
            pos += snprintf(manifest + pos, sizeof(manifest) - (size_t)pos,
                "%s\n    {\"id\": \"%08x\", \"name\": \"%s\"}",
                i ? "," : "", (unsigned)accounts[i].id, safe_name);
        }
        if (pos > 0 && (size_t)pos + 16 < sizeof(manifest)) {
            snprintf(manifest + pos, sizeof(manifest) - (size_t)pos, "\n  ]\n}\n");
            add_memory_file(w, "creamcloud-account.json", manifest, strlen(manifest));
        }
    }

    if(strict_private&&!w->error){
        if(!has_otp||!has_seeprom||!has_certs||exported!=count)w->error="Private local export incomplete: online files unavailable.";
        else {
            if(verifying)verifying();
            if(!verify_private_archive(w))w->error="Private local export failed verification.";
        }
    }
    return close_archive(w, error);
}


/* A bounded read of the source record. It is held only in memory,
 * wiped after extracting the public allowlist and never written to ZIP. */
static size_t read_public_account_source(Writer *w,const char *path,char *raw)
{
    FSFileHandle file;
    int rc=FSOpenFile(&w->fs,&w->cmd,path,"r",&file,FS_ERROR_FLAG_ALL);
    if(enable_save_access(w,rc))rc=FSOpenFile(&w->fs,&w->cmd,path,"r",&file,FS_ERROR_FLAG_ALL);
    if(rc<0)return 0;
    FSStat stat;
    if(FSGetStatFile(&w->fs,&w->cmd,file,&stat,FS_ERROR_FLAG_ALL)!=FS_STATUS_OK||
       !stat.size||stat.size>ACCOUNT_PUBLIC_INPUT_MAX){
        FSCloseFile(&w->fs,&w->cmd,file,FS_ERROR_FLAG_ALL);
        return 0;
    }
    size_t used=0;
    while(used<stat.size&&alive(w)){
        size_t want=stat.size-used;
        if(want>sizeof(w->buffer))want=sizeof(w->buffer);
        int bytes=FSReadFile(&w->fs,&w->cmd,w->buffer,1,want,file,0,FS_ERROR_FLAG_ALL);
        if(bytes<=0||(size_t)bytes>want)break;
        memcpy(raw+used,w->buffer,(size_t)bytes);
        used+=(size_t)bytes;
    }
    FSCloseFile(&w->fs,&w->cmd,file,FS_ERROR_FLAG_ALL);
    mbedtls_platform_zeroize(w->buffer,sizeof(w->buffer));
    return used==stat.size&&alive(w)?used:0;
}
static size_t read_public_account_sd(Writer *w,const char *dumpling,uint32_t id,char *raw)
{
    char path[600];
    if(!dumpling[0]||snprintf(path,sizeof(path),"%s/mlc01/usr/save/system/act/%08x/account.dat",
                             dumpling,(unsigned)id)>=(int)sizeof(path))return 0;
    FILE *in=fopen(path,"rb");
    if(!in)return 0;
    size_t n=fread(raw,1,ACCOUNT_PUBLIC_INPUT_MAX,in);
    bool complete=feof(in)||fgetc(in)==EOF;
    complete=complete&&!ferror(in)&&alive(w);
    fclose(in);
    return complete?n:0;
}

/* Fresh decoded pixels, re-encoded as PNG: original source metadata and
 * unrelated ACT files are not copied. A missing portrait is not fatal. */
static void add_public_portrait(Writer *w,uint32_t id,const char *folder)
{
    CloudMiiRaster *raster=malloc(sizeof(*raster));
    if(!raster)return;
    if(saves_cloud_avatar(id,raster)&&raster->side&&raster->side<=CLOUD_MII_HIGH_SIDE&&alive(w)){
        png_image image={0};
        image.version=PNG_IMAGE_VERSION;
        image.width=image.height=raster->side;
        image.format=PNG_FORMAT_RGBA;
        png_alloc_size_t n=0;
        if(png_image_write_to_memory(&image,NULL,&n,0,raster->rgba,0,NULL)&&
           n&&n<=CLOUD_MII_HIGH_BYTES*2u){
            uint8_t *png=malloc(n);
            if(png&&png_image_write_to_memory(&image,png,&n,0,raster->rgba,0,NULL)){
                char path[192];
                snprintf(path,sizeof(path),"%s/miiimg00.png",folder);
                add_memory_file(w,path,png,n);
            }
            free(png);
        }
        png_image_free(&image);
    }
    free(raster);
}
static bool archive_public_account(FILE *zip,const char *mount,const ArchiveProfile *accounts,size_t count,
                                   bool (*running)(void),bool local_copy,const char **error)
{
    if(!count||count>12||!accounts){*error="No hay cuentas seleccionadas para respaldar.";return false;}
    Writer *w=&writer;
    if(!start_archive(w,zip,running,local_copy,error))return false;
    char *raw=malloc(ACCOUNT_PUBLIC_INPUT_MAX);
    char dumpling[360]={0};bool tried_sd=false;
    if(!raw)w->error="Memoria insuficiente para preparar el perfil.";
    for(size_t i=0;i<count&&alive(w);++i){
        uint32_t id=accounts[i].id;
        char folder[128],source[200],path[168],record[ACCOUNT_PUBLIC_RECORD_MAX];size_t len=0;
        snprintf(folder,sizeof(folder),"mlc01/usr/save/system/act/%08x",(unsigned)id);
        snprintf(source,sizeof(source),"/vol/storage_mlc01/usr/save/system/act/%08x/account.dat",(unsigned)id);
        size_t bytes=read_public_account_source(w,source,raw);
        if(!bytes&&alive(w)){
            if(!tried_sd){archive_dumpling_root(mount,dumpling,false,true);tried_sd=true;}
            bytes=read_public_account_sd(w,dumpling,id,raw);
        }
        bool valid=account_public_record(raw,bytes,id,record,&len);
        mbedtls_platform_zeroize(raw,ACCOUNT_PUBLIC_INPUT_MAX);
        if(!valid){w->error="No se pudo leer la apariencia pública de todas las cuentas.";break;}
        snprintf(path,sizeof(path),"%s/account.dat",folder);
        if(!add_memory_file(w,path,record,len))break;
        add_public_portrait(w,id,folder);
    }
    if(raw){mbedtls_platform_zeroize(raw,ACCOUNT_PUBLIC_INPUT_MAX);free(raw);}
    if(alive(w)){
        char manifest[4096];
        int pos=snprintf(manifest,sizeof(manifest),
            "{\n  \"version\": 1,\n  \"type\": \"wiiu-account\",\n  \"network\": \"offline\",\n"
            "  \"appearanceOnly\": true,\n  \"hasOtp\": false,\n  \"hasSeeprom\": false,\n  \"hasCerts\": false,\n  \"accounts\": [");
        for(size_t i=0;i<count&&pos>0&&(size_t)pos+160<sizeof(manifest);++i){
            char safe_name[96];
            archive_component(safe_name,sizeof(safe_name),accounts[i].name);
            pos+=snprintf(manifest+pos,sizeof(manifest)-(size_t)pos,
                "%s\n    {\"id\": \"%08x\", \"name\": \"%s\"}",i?",":"",(unsigned)accounts[i].id,safe_name);
        }
        if(pos>0&&(size_t)pos+16<sizeof(manifest)){
            snprintf(manifest+pos,sizeof(manifest)-(size_t)pos,"\n  ]\n}\n");
            add_memory_file(w,"creamcloud-account.json",manifest,strlen(manifest));
        }else w->error="No se pudo crear el manifiesto del perfil.";
    }
    return close_archive(w,error);
}

bool archive_account(FILE *zip, const char *sd_mount, const ArchiveProfile *accounts, size_t count,
                     const char *network_mode, AccountOnlineChoice online, bool (*running)(void), bool local_copy,
                     const char **error, char *detail, size_t detail_size)
{
    if(!account_online_valid(online)){*error="Elige si quieres incluir archivos online.";return false;}
    pthread_mutex_lock(&archive_lock);
    bool ok = online==ACCOUNT_ONLINE_INCLUDE ?
        archive_account_inner(zip,sd_mount,accounts,count,network_mode,running,local_copy,false,NULL,error) :
        archive_public_account(zip,sd_mount,accounts,count,running,local_copy,error);
    if (!ok && *error == writer.detail && detail_size) {
        snprintf(detail, detail_size, "%s", writer.detail);
        *error = detail;
    } else if (!ok && *error == writer.detail) *error = "Error al respaldar la cuenta.";
    pthread_mutex_unlock(&archive_lock);
    return ok;
}

/* Explicit SD-only backup of the active profile. Its exact identity remains
 * unchanged, and no network upload or cross-profile install is attempted. */
bool archive_account_local_verified(FILE *zip,const char *mount,const ArchiveProfile *account,
                                    bool (*running)(void),void (*verifying)(void),const char **error)
{
    if(!zip||!account||!account->id||!running){*error="No active local account";return false;}
    pthread_mutex_lock(&archive_lock);
    bool ok=archive_account_inner(zip,mount,account,1,"both",running,true,true,verifying,error);
    if(!ok&&*error==writer.detail)*error="Private local export failed.";
    pthread_mutex_unlock(&archive_lock);
    return ok;
}
