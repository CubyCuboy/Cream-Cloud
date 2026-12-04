#pragma once
#include "saves.h"
#include <stdio.h>
#include <coreinit/filesystem.h>

enum { SAVE_ARCHIVE_LIMIT = 256 * 1024 * 1024 };
int archive_request_save_access(FSClient *client, int flush_client);
void archive_component(char *out, size_t size, const char *name);
enum { ARCHIVE_PROFILES = 128 };
typedef struct {
    uint32_t id;
    char name[256];
} ArchiveProfile;
bool archive_save(FILE *zip, const SaveExport *save, const ArchiveProfile *profiles,
                  size_t count, bool (*running)(void), bool local_copy, const char **error, char *detail, size_t detail_size);

bool archive_save_many(FILE *zip, SaveExport *games, size_t count,
                       const ArchiveProfile *only, bool (*running)(void), bool local_copy, const char **error, char *detail, size_t detail_size);
