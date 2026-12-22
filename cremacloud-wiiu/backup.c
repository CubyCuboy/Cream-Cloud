#include <zlib.h>
#include "backup.h"
#include <stdlib.h>
#include <string.h>

enum { ZIP_END = 22, ZIP_DIRECTORY = 46, ZIP_LOCAL = 30, PATH_CAP = 480,
       ENTRY_LIMIT = 8192, UNPACKED_LIMIT = 128 * 1024 * 1024 };

static uint16_t u16(const unsigned char *p) { return p[0] | (uint16_t)p[1] << 8; }
static uint32_t u32(const unsigned char *p) { return u16(p) | (uint32_t)u16(p + 2) << 16; }

static bool hex_id(const char *s, uint32_t *id)
{
    if (strlen(s) != 8 || strspn(s, "0123456789abcdefABCDEF") != 8) return false;
    *id = (uint32_t)strtoul(s, NULL, 16);
    return true;
}

static bool read_at(FILE *zip, long offset, void *buffer, size_t bytes)
{
    return offset >= 0 && !fseek(zip, offset, SEEK_SET) && fread(buffer, 1, bytes, zip) == bytes;
}

static bool inspect_entry(char path[PATH_CAP], bool directory, BackupInfo *info, uint64_t wanted, BackupEntry visit,
                          void *context, FILE *zip, uint16_t method, uint32_t packed, uint32_t size, uint32_t crc)
{
    size_t length = strlen(path);
    if (!length || *path == '/' || strpbrk(path, "\\:\r\n")) return false;
    if (directory) path[--length] = 0;
    char *parts[9] = {path};
    size_t i = 0;
    for (char *c = path; ; ++c) {
        if (*c != '/' && *c) continue;
        char delimiter = *c;
        *c = 0;
        if (!*parts[i] || !strcmp(parts[i], ".") || !strcmp(parts[i], "..")) return false;
        if (!delimiter) break;
        if (++i == 9) {
            *c = '/';
            for (const char *part = parts[8]; part; ) {
                const char *end = strchr(part, '/');
                size_t n = end ? (size_t)(end - part) : strlen(part);
                if (!n || (n == 1 && part[0] == '.') || (n == 2 && !memcmp(part, "..", 2))) return false;
                part = end ? end + 1 : NULL;
            }
            break;
        }
        parts[i] = c + 1;
    }
    if (i < 7) return directory;
    uint32_t high, low, profile = 0;
    if (strcmp(parts[2], "mlc01") || strcmp(parts[3], "usr") || strcmp(parts[4], "save") ||
        !hex_id(parts[5], &high) || !hex_id(parts[6], &low) || strcmp(parts[7], "user")) return directory;
    if (i < 8) return directory;
    /* Index 8 holds the profile. Separate it from the preserved relative path. */
    char *relative = strchr(parts[8], '/');
    if (relative) *relative++ = 0;
    if (strcmp(parts[8], "common") && (!hex_id(parts[8], &profile) || !profile)) return false;
    uint64_t title_id = (uint64_t)high << 32 | low;
    if (info) {
        size_t game = 0;
        while (game < info->game_count && info->games[game] != title_id) ++game;
        if (game == info->game_count) {
            if (game == BACKUP_GAMES) return false;
            info->games[info->game_count++] = title_id;
        }
        info->multiple_games = info->game_count > 1;
    }
    if (info && (!wanted || wanted == title_id)) {
        if (!info->title_id) {
            info->title_id = title_id;
            snprintf(info->title, sizeof(info->title), "%s", parts[0]);
        }
        if (info->title_id == title_id) {
            size_t index = 0;
            while (index < info->count && info->profiles[index].id != profile) ++index;
            if (index == info->count) {
                if (index == BACKUP_PROFILES) return false;
                info->profiles[index].id = profile;
                snprintf(info->profiles[index].name, sizeof(info->profiles[index].name),
                         "%s", profile ? parts[1] : "Datos compartidos");
                ++info->count;
            }
        }
    }
    return !visit || visit(context, title_id, profile, relative ? relative : "", directory,
                           zip, method, packed, size, crc);
}

static bool read_directory(FILE *zip, long end, BackupInfo *info, uint64_t wanted, BackupEntry visit, void *context)
{
    size_t tail_size = end < 65557 ? (size_t)end : 65557;
    unsigned char *tail = malloc(tail_size);
    if (!tail) return false;
    bool read = read_at(zip, end - (long)tail_size, tail, tail_size);
    long eocd = -1;
    uint16_t entries = 0;
    uint32_t current = 0, directory_size = 0;
    if (read) for (long i = (long)tail_size - ZIP_END; i >= 0; --i) {
        if (u32(tail+i) != 0x06054b50 || i + ZIP_END + u16(tail+i+20) != (long)tail_size) continue;
        if (u16(tail+i+4) || u16(tail+i+6) || u16(tail+i+8) != u16(tail+i+10)) break;
        entries = u16(tail+i+10);
        directory_size = u32(tail+i+12);
        current = u32(tail+i+16);
        eocd = end - (long)tail_size + i;
        break;
    }
    free(tail);
    if (eocd < 0 || !entries || entries > ENTRY_LIMIT || (uint64_t)current + directory_size != (uint64_t)eocd) return false;
    uint64_t expanded = 0;
    const uint32_t directory_start = current;
    for (uint16_t i = 0; i < entries; ++i) {
        unsigned char record[ZIP_DIRECTORY], local[ZIP_LOCAL];
        char path[PATH_CAP], local_path[PATH_CAP];
        if (current > (uint32_t)eocd || (uint32_t)eocd - current < sizeof(record) ||
            !read_at(zip,current,record,sizeof(record)) || u32(record)!=0x02014b50) return false;
        uint16_t name_size = u16(record+28), flags = u16(record+8), method = u16(record+10);
        uint32_t packed = u32(record+20), size = u32(record+24), offset = u32(record+42);
        uint64_t next = current + sizeof(record) + name_size + u16(record+30) + u16(record+32);
        uint16_t type = (uint16_t)(u32(record+38) >> 16) & 0170000;
        if (!name_size || name_size >= sizeof(path) || next > (uint64_t)eocd || (flags & ~0x080eu) ||
            (method != 0 && method != 8) || (method == 0 && size != packed) ||
            (type && type != 0100000 && type != 0040000) || u16(record+34) ||
            !read_at(zip,current+sizeof(record),path,name_size) || memchr(path,0,name_size) ||
            offset >= directory_start || !read_at(zip,offset,local,sizeof(local)) ||
            u32(local)!=0x04034b50 || u16(local+6)!=flags || u16(local+8)!=method || u16(local+26)!=name_size ||
            !read_at(zip,offset+sizeof(local),local_path,name_size) || memcmp(path,local_path,name_size)) return false;
        path[name_size] = 0;
        bool directory = path[name_size-1] == '/';
        uint64_t data = (uint64_t)offset + sizeof(local) + name_size + u16(local+28);
        expanded += size;
        if ((directory && size) || expanded > UNPACKED_LIMIT || data + packed > directory_start ||
            fseek(zip, (long)data, SEEK_SET) ||
            !inspect_entry(path,directory,info,wanted,visit,context,zip,method,packed,size,u32(record+16))) return false;
        current = (uint32_t)next;
    }
    return current == (uint32_t)eocd;
}

static bool read_backup(const char *path, uint64_t wanted, BackupInfo *info, BackupEntry visit, void *context)
{
    if (info) memset(info, 0, sizeof(*info));
    FILE *zip = fopen(path, "rb");
    if (!zip) return false;
    long end = fseek(zip,0,SEEK_END) ? -1 : ftell(zip);
    bool valid = end >= ZIP_END && end <= 128L*1024*1024 && read_directory(zip, end, info, wanted, visit, context);
    fclose(zip);
    return valid && (!info || (info->title_id && info->count));
}


bool backup_read(const char *path, BackupInfo *info, BackupEntry visit, void *context)
{
    return read_backup(path,0,info,visit,context);
}

bool backup_read_game(const char *path, uint64_t game, BackupInfo *info)
{
    return read_backup(path,game,info,NULL,NULL);
}

/* Rebuild a ZIP from validated profile entries, preserving their compressed byte streams. */
typedef struct {
    char *path;
    uint32_t offset, packed, size, crc;
    uint16_t method;
    bool directory;
} RepackedEntry;

typedef struct {
    FILE *out;
    const BackupInfo *info, *mask;
    bool inverse;
    RepackedEntry *entries;
    size_t count, capacity;
} Repack;

static bool write16(FILE *out, uint16_t value)
{
    unsigned char bytes[2] = {value, value >> 8};
    return fwrite(bytes,1,2,out) == 2;
}

static bool write32(FILE *out, uint32_t value)
{
    return write16(out,(uint16_t)value) && write16(out,(uint16_t)(value>>16));
}

static bool repack_chunk(FILE *input, FILE *output, uint32_t size)
{
    unsigned char bytes[8192];
    while (size) {
        size_t n = size < sizeof(bytes) ? size : sizeof(bytes);
        if (fread(bytes,1,n,input) != n || fwrite(bytes,1,n,output) != n) return false;
        size -= n;
    }
    return true;
}

static bool repack_entry(void *context, uint64_t title, uint32_t id, const char *relative,
                         bool folder, FILE *input, uint16_t method, uint32_t packed,
                         uint32_t size, uint32_t crc)
{
    Repack *zip = context;
    if (title != zip->info->title_id) return true;
    bool selected = false;
    for (size_t i = 0; i < zip->mask->count; ++i) selected |= zip->mask->profiles[i].id == id;
    if (selected == zip->inverse) return true;
    size_t profile = 0;
    while (profile < zip->info->count && zip->info->profiles[profile].id != id) ++profile;
    if (profile == zip->info->count || zip->count == ENTRY_LIMIT) return false;
    if (zip->count == zip->capacity) {
        size_t capacity = zip->capacity ? zip->capacity * 2 : 64;
        RepackedEntry *items = realloc(zip->entries, capacity * sizeof(*items));
        if (!items) return false;
        zip->entries = items;
        zip->capacity = capacity;
    }
    char user[12], path[PATH_CAP];
    if (id) snprintf(user,sizeof(user),"%08x",(unsigned)id);
    else strcpy(user,"common");
    int count = snprintf(path,sizeof(path),"%s/%s/mlc01/usr/save/%08x/%08x/user/%s/%s%s",
        zip->info->title,zip->info->profiles[profile].name,(unsigned)(title>>32),(unsigned)title,
        user,relative,folder && *relative ? "/" : "");
    long offset = ftell(zip->out);
    if (count < 0 || (size_t)count >= sizeof(path) || offset < 0 ||
        (uint64_t)offset + packed > UNPACKED_LIMIT) return false;
    for (size_t i = 0; i < zip->count; ++i)
        if (!strcmp(zip->entries[i].path,path)) return false;
    FILE *out = zip->out;
    char *name = strdup(path);
    if (!name) return false;
    zip->entries[zip->count++] = (RepackedEntry){name,(uint32_t)offset,packed,size,crc,method,folder};
    return write32(out,0x04034b50) && write16(out,20) && write16(out,0x0800) &&
           write16(out,method) && write16(out,0) && write16(out,0x0021) &&
           write32(out,crc) && write32(out,packed) && write32(out,size) &&
           write16(out,(uint16_t)count) && write16(out,0) &&
           fwrite(path,1,(size_t)count,out) == (size_t)count && repack_chunk(input,out,packed);
}

static bool write_directory(Repack *zip)
{
    FILE *out = zip->out;
    long start = ftell(out);
    if (start < 0 || !zip->count) return false;
    for (size_t i = 0; i < zip->count; ++i) {
        RepackedEntry *entry = &zip->entries[i];
        uint16_t length = (uint16_t)strlen(entry->path);
        if (!write32(out,0x02014b50) || !write16(out,20) || !write16(out,20) ||
            !write16(out,0x0800) || !write16(out,entry->method) ||
            !write16(out,0) || !write16(out,0x0021) || !write32(out,entry->crc) ||
            !write32(out,entry->packed) || !write32(out,entry->size) || !write16(out,length) ||
            !write16(out,0) || !write16(out,0) || !write16(out,0) || !write16(out,0) ||
            !write32(out,entry->directory ? 0x10 : 0) || !write32(out,entry->offset) ||
            fwrite(entry->path,1,length,out) != length) return false;
    }
    long end = ftell(out);
    return end >= start && write32(out,0x06054b50) && write16(out,0) && write16(out,0) &&
           write16(out,(uint16_t)zip->count) && write16(out,(uint16_t)zip->count) &&
           write32(out,(uint32_t)(end-start)) && write32(out,(uint32_t)start) && write16(out,0);
}

bool backup_repack(const char *base, const char *update, const char *out, const BackupInfo *mask)
{
    BackupInfo older, newer;
    if (mask ? (!mask->count || !backup_read_game(update,mask->title_id,&newer)) :
               (!backup_read(update,&newer,NULL,NULL) || newer.multiple_games)) return false;
    if (base && (!backup_read(base,&older,NULL,NULL) || older.multiple_games || older.title_id != newer.title_id)) return false;
    Repack zip = {.mask = mask ? mask : &newer};
    zip.out = fopen(out,"wb");
    if (!zip.out) return false;
    bool ok = true;
    if (base) {
        zip.info = &older;
        zip.inverse = true;
        ok = backup_read(base,NULL,repack_entry,&zip);
    }
    zip.info = &newer;
    zip.inverse = false;
    ok = ok && backup_read(update,NULL,repack_entry,&zip) && write_directory(&zip);
    if (fclose(zip.out) != 0) ok = false;
    for (size_t i = 0; i < zip.count; ++i) free(zip.entries[i].path);
    free(zip.entries);
    if (ok) ok = backup_read(out,NULL,NULL,NULL);
    if (!ok) remove(out);
    return ok;
}

struct RawBackup { Repack zip; };

RawBackup *backup_begin_raw(const char *path)
{
    RawBackup *b = calloc(1, sizeof(*b));
    if (!b) return NULL;
    b->zip.out = fopen(path, "wb");
    if (!b->zip.out) { free(b); return NULL; }
    return b;
}

static bool raw_add(RawBackup *b, const char *name, bool directory, FILE *source, long exact)
{
    Repack *zip = &b->zip;
    size_t length = strlen(name);
    long offset = ftell(zip->out);
    if (!length || length >= PATH_CAP || zip->count >= ENTRY_LIMIT || offset < 0 ||
        (directory ? name[length - 1] != '/' : source == NULL)) return false;
    uint32_t size = 0, crc = crc32(0, Z_NULL, 0);
    if (!directory) {
        unsigned char buffer[8192];
        size_t n;
        long start = ftell(source);
        if (start < 0) return false;
        while (exact < 0 || size < (uint32_t)exact) {
            size_t amount = exact >= 0 && (uint32_t)exact - size < sizeof(buffer) ? (uint32_t)exact - size : sizeof(buffer);
            n = fread(buffer, 1, amount, source);
            if (!n) break;
            if ((uint64_t)offset + size + n > UNPACKED_LIMIT) return false;
            size += (uint32_t)n;
            crc = crc32(crc, buffer, (unsigned)n);
        }
        if ((exact >= 0 && size != (uint32_t)exact) || ferror(source) || fseek(source, start, SEEK_SET)) return false;
    }
    if (zip->count == zip->capacity) {
        size_t capacity = zip->capacity ? zip->capacity * 2 : 64;
        RepackedEntry *entries = realloc(zip->entries, capacity * sizeof(*entries));
        if (!entries) return false;
        zip->entries = entries;
        zip->capacity = capacity;
    }
    char *path = strdup(name);
    if (!path) return false;
    zip->entries[zip->count++] = (RepackedEntry){path, (uint32_t)offset, size, size, crc, 0, directory};
    FILE *out = zip->out;
    return write32(out,0x04034b50) && write16(out,20) && write16(out,0x0800) &&
        write16(out,0) && write16(out,0) && write16(out,0x0021) &&
        write32(out,crc) && write32(out,size) && write32(out,size) &&
        write16(out,(uint16_t)length) && write16(out,0) &&
        fwrite(name,1,length,out) == length && (directory || repack_chunk(source,out,size));
}

bool backup_add_raw(RawBackup *b, const char *name, bool directory, FILE *source)
{
    return raw_add(b, name, directory, source, -1);
}

bool backup_finish_raw(RawBackup *b, bool commit)
{
    bool ok = commit && write_directory(&b->zip);
    ok = fclose(b->zip.out) == 0 && ok;
    for (size_t i = 0; i < b->zip.count; ++i) free(b->zip.entries[i].path);
    free(b->zip.entries);
    free(b);
    return ok;
}

bool backup_unpack_entry(FILE *src, FILE *out, uint16_t method, uint32_t packed,
                         uint32_t size, uint32_t expected, bool (*running)(void))
{
    if (method != 0 && method != 8) return false;
    z_stream stream = {0};
    if (method && inflateInit2(&stream, -MAX_WBITS) != Z_OK) return false;
    unsigned char input[8192], output[8192];
    uint32_t copied = 0, crc = crc32(0, Z_NULL, 0);
    bool ok = true;
    int status = Z_OK;
    while (ok && running() && (packed || (method && status != Z_STREAM_END))) {
        size_t n = stream.avail_in ? 0 : packed < sizeof(input) ? packed : sizeof(input);
        if (n && fread(input, 1, n, src) != n) { ok = false; break; }
        packed -= (uint32_t)n;
        const unsigned char *bytes = input;
        if (method) {
            if (n) { stream.next_in = input; stream.avail_in = (unsigned)n; }
            stream.next_out = output;
            stream.avail_out = sizeof(output);
            status = inflate(&stream, Z_NO_FLUSH);
            if (status != Z_OK && status != Z_STREAM_END) { ok = false; break; }
            n = sizeof(output) - stream.avail_out;
            bytes = output;
        }
        if (n > size - copied || (out && fwrite(bytes, 1, n, out) != n)) { ok = false; break; }
        copied += (uint32_t)n;
        crc = crc32(crc, bytes, (unsigned)n);
        if (method && status == Z_STREAM_END) { ok = !packed && !stream.avail_in; break; }
    }
    if (method) inflateEnd(&stream);
    return ok && running() && copied == size && crc == expected;
}

typedef struct {uint64_t game; bool (*running)(void); bool found;} VerifyContext;
static bool verify_entry(void *context,uint64_t title,uint32_t profile,const char *relative,
                        bool directory,FILE *src,uint16_t method,uint32_t packed,uint32_t size,uint32_t crc)
{
    (void)profile;(void)relative;
    VerifyContext *v=context;
    if (!v->running()) return false;
    if (title!=v->game) return true;
    if (!directory) v->found=true;
    return backup_unpack_entry(src,NULL,method,packed,size,crc,v->running);
}

bool backup_verify_game(const char *path,uint64_t game,bool (*running)(void))
{
    VerifyContext v={.game=game,.running=running};
    return path && game && running && backup_read(path,NULL,verify_entry,&v) && v.found;
}

/* A save tree is a bounded sequence of raw file/directory records over the LAN file channel. */
static const char tree_magic[] = "CCSAVE1\n";
typedef struct {
    FILE *out;
    const char *archive;
    BackupInfo game;
    bool (*running)(void);
} TreeEncoder;

static bool write_tree_entry(void *context, uint64_t title, uint32_t id, const char *relative,
                             bool directory, FILE *in, uint16_t method, uint32_t packed,
                             uint32_t size, uint32_t crc)
{
    TreeEncoder *encoder = context;
    if (!encoder->running()) return false;
    if (encoder->game.title_id != title && !backup_read_game(encoder->archive,title,&encoder->game)) return false;
    const char *label = NULL;
    for (size_t i = 0; i < encoder->game.count; ++i)
        if (encoder->game.profiles[i].id == id) label = encoder->game.profiles[i].name;
    if (!label) return false;
    char user[12], name[PATH_CAP];
    if (id) snprintf(user,sizeof(user),"%08x",(unsigned)id);
    else strcpy(user,"common");
    int n = snprintf(name,sizeof(name),"%s/%s/mlc01/usr/save/%08x/%08x/user/%s%s%s",
        encoder->game.title,label,(unsigned)(title >> 32),(unsigned)title,user,*relative ? "/" : "",relative);
    long position = ftell(encoder->out);
    if (n <= 0 || (size_t)n >= sizeof(name) || position < 0 ||
        (uint64_t)position + 7 + (unsigned)n + size + 1 > SAVE_TREE_MAX) return false;
    unsigned char header[7] = {directory ? 1 : 2, n >> 8, n, size >> 24, size >> 16, size >> 8, size};
    return fwrite(header,1,sizeof(header),encoder->out) == sizeof(header) &&
           fwrite(name,1,(size_t)n,encoder->out) == (size_t)n &&
           (directory ? size == 0 : backup_unpack_entry(in,encoder->out,method,packed,size,crc,encoder->running));
}

bool save_tree_from_zip(const char *path, FILE *out, bool (*running)(void))
{
    TreeEncoder encoder = {.out=out,.archive=path,.running=running};
    BackupInfo info;
    return backup_read(path,&info,NULL,NULL) &&
        fwrite(tree_magic,1,sizeof(tree_magic)-1,out) == sizeof(tree_magic)-1 &&
        backup_read(path,NULL,write_tree_entry,&encoder) && fputc(0,out) != EOF && fflush(out) == 0;
}

bool save_tree_to_zip(const char *path, const char *out)
{
    FILE *file = fopen(path,"rb");
    if (!file) return false;
    char magic[sizeof(tree_magic)-1];
    bool ok = fread(magic,1,sizeof(magic),file) == sizeof(magic) && !memcmp(magic,tree_magic,sizeof(magic));
    RawBackup *backup = ok ? backup_begin_raw(out) : NULL;
    ok = backup != NULL;
    if (backup) {
        int type;
        while (ok && (type = fgetc(file)) != 0) {
            unsigned char header[6];
            if ((type != 1 && type != 2) || fread(header,1,sizeof(header),file) != sizeof(header)) { ok = false; break; }
            unsigned n = (unsigned)header[0] << 8 | header[1];
            uint32_t size = (uint32_t)header[2] << 24 | (uint32_t)header[3] << 16 | (uint32_t)header[4] << 8 | header[5];
            char name[PATH_CAP];
            if (!n || n + 1 >= sizeof(name) || size > SAVE_TREE_MAX || (type == 1 && size) ||
                fread(name,1,n,file) != n || memchr(name,0,n) || name[n-1] == '/') { ok = false; break; }
            if (type == 1) name[n++] = '/';
            name[n] = 0;
            ok = raw_add(backup,name,type == 1,file,size);
        }
        ok = backup_finish_raw(backup,ok && fgetc(file) == EOF && feof(file));
    }
    fclose(file);
    BackupInfo info;
    ok = ok && backup_read(out,&info,NULL,NULL);
    if (!ok) remove(out);
    return ok;
}
