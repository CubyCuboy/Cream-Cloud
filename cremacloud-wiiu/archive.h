#pragma once
#include "saves.h"
#include "account_export_choice.h"
#include <stdio.h>
#include <coreinit/filesystem.h>
#include <nn/acp/save.h>

enum { SAVE_ARCHIVE_LIMIT = 0x7fffffff };
int archive_request_save_access(FSClient *client, int flush_client);
void archive_component(char *out, size_t size, const char *name);
enum { ARCHIVE_PROFILES = 128 };
typedef struct {
    uint32_t id;
    char name[256];
} ArchiveProfile;
uint32_t archive_save_dirs(const SaveExport *save, ACPSaveDirInfo *dirs);
bool archive_save(FILE *zip, const SaveExport *save, const ArchiveProfile *profiles,
                  size_t count, bool (*running)(void), bool local_copy, const char **error, char *detail, size_t detail_size);

bool archive_save_many(FILE *zip, SaveExport *games, size_t count,
                       const ArchiveProfile *only, bool (*running)(void), bool local_copy, const char **error, char *detail, size_t detail_size);

bool archive_clear_online_cache(const char *mount);
bool archive_dumpling_root(const char *mount, char out[360], bool need_pair, bool need_mlc);
bool archive_account(FILE *zip, const char *sd_mount, const ArchiveProfile *accounts, size_t count,
                     const char *network_mode, AccountOnlineChoice online, bool (*running)(void), bool local_copy,
                     const char **error, char *detail, size_t detail_size);

bool archive_account_local_verified(FILE *zip,const char *mount,const ArchiveProfile *account,
                                    bool (*running)(void),void (*verifying)(void),const char **error);
