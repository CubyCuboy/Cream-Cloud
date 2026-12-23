#pragma once
#include "backup.h"

typedef struct {
    uint32_t source, target;
} RestoreMap;

typedef struct {
    char message[180], details[180], backup[150];
    uint64_t title_id;
    bool usb,pending,can_retry;
} RestoreIncident;

typedef struct {
    bool base, installed, common, target_data;
    unsigned profiles;
    uint64_t free_bytes;
    bool space_known;
    int target_dir;
} RestoreStorage;
typedef struct {
    uint64_t source_bytes,destination_bytes;
    bool source_known,destination_known;
    char destination_date[11];
} RestorePreview;
bool restore_describe(const char *zip,uint64_t title,bool usb,const RestoreMap *maps,size_t count,
                      RestorePreview preview[BACKUP_PROFILES],char source_date[11]);
bool restore_target_ready(uint64_t title, bool usb, uint32_t target);
/* Read-only comparison; never establishes a restoration journal or writes a save. */
bool restore_compare(const char *zip,uint64_t title,bool usb,const RestoreMap *maps,size_t count,unsigned *same);
bool restore_probe(uint64_t title, uint32_t target, RestoreStorage volumes[2]);
bool restore_apply(const char *mount, const char *zip, uint64_t title, bool usb,
                   const RestoreMap *profiles, size_t count, RestoreIncident *incident);
void restore_inspect(const char *mount, RestoreIncident *incident);
bool restore_recover(const char *mount, RestoreIncident *incident);
bool restore_retry(const char *mount, RestoreIncident *incident);
bool restore_discard(const char *mount, RestoreIncident *incident);
void restore_request_cancel(void);
void restore_clear_cancel(void);
unsigned restore_progress(void);
bool restore_log(const char *mount, const RestoreIncident *incident);
