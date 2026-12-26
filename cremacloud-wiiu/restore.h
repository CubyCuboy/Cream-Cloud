#pragma once
#include "backup.h"
#include "local_save_copy.h"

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

/* Local account copy uses the existing registered save roots and transactional
 * restore path. Both account probes are read only; only one explicit target
 * is passed to restore_apply after a verified source snapshot. */
bool restore_local_account(const SaveExport *game,LocalCopyAccount *account);
bool restore_local_copy(const char *mount,const LocalCopyPlan *plan,RestoreIncident *incident);
unsigned restore_local_copy_stage(void);

/* Pending/retry recovery can be reviewed without touching live saves.
 * Only the exact approved journal checksum and physical game can execute. */
typedef struct {uint64_t title;bool usb,pending;uint32_t checksum;size_t count;RestoreMap maps[BACKUP_PROFILES];} RestoreRecoveryReview;
bool restore_recovery_review(const char *mount,uint64_t title,bool usb,RestoreRecoveryReview *review);
bool restore_recovery_apply(const char *mount,const RestoreRecoveryReview *review,RestoreIncident *incident);
