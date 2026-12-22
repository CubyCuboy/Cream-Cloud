#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

enum { BACKUP_PROFILES = 13, BACKUP_GAMES = 256 };
typedef struct {
    char title[160];
    uint64_t title_id;
    size_t count;
    bool multiple_games;
    size_t game_count;
    uint64_t games[BACKUP_GAMES];
    struct { uint32_t id; char name[96]; } profiles[BACKUP_PROFILES];
} BackupInfo;

typedef bool (*BackupEntry)(void *, uint64_t, uint32_t, const char *, bool,
                            FILE *, uint16_t, uint32_t, uint32_t, uint32_t);
bool backup_read(const char *path, BackupInfo *info, BackupEntry visit, void *context);
bool backup_read_game(const char *path, uint64_t game, BackupInfo *info);
/* Stream and verify all data entries of one game; never writes to disk. */
bool backup_verify_game(const char *path, uint64_t game, bool (*running)(void));

bool backup_repack(const char *base, const char *update, const char *out, const BackupInfo *mask);

typedef struct RawBackup RawBackup;
RawBackup *backup_begin_raw(const char *path);
bool backup_add_raw(RawBackup *backup, const char *path, bool directory, FILE *source);
bool backup_finish_raw(RawBackup *backup, bool commit);
bool backup_unpack_entry(FILE *src, FILE *out, uint16_t method, uint32_t packed,
                         uint32_t size, uint32_t crc, bool (*running)(void));

#define SAVE_TREE_MIME "application/vnd.cremacloud.save-tree"
enum { SAVE_TREE_MAX = 0x7fffffff };
bool save_tree_from_zip(const char *path, FILE *out, bool (*running)(void));
bool save_tree_to_zip(const char *path, const char *out);
