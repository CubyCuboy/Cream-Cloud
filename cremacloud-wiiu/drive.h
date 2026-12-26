#pragma once
#include <stdbool.h>
#include <stddef.h>
#include "restore.h"
#include "backup_history.h"
#include "media.h"
#include "lan.h"
#include "account_export_choice.h"
#include "cloud_delete.h"
#include "cloud_zone.h"
#include "drive_profile_cache.h"
#include "cloud_slot_policy.h"
enum { DRIVE_LOCAL, DRIVE_CLOUD, DRIVE_RECEIVED, DRIVE_INCIDENTS, DRIVE_HISTORY };
enum { DRIVE_ENTRIES = 256 };
enum { DRIVE_FILE, DRIVE_FOLDER, DRIVE_ZIP, DRIVE_SAVE_FOLDER, DRIVE_MEDIA };
typedef struct {
    bool upload_prompt, restoring;
    GameBackupScope history_scope;
    char history_game_name[160];
    unsigned char history_origin[DRIVE_ENTRIES];
    /* Date is the real file mtime, not a claimed game-save timestamp. */
    char history_titles[DRIVE_ENTRIES][160], history_days[DRIVE_ENTRIES][12], history_times[DRIVE_ENTRIES][8], history_accounts[DRIVE_ENTRIES][96];
    unsigned char history_profiles[DRIVE_ENTRIES];
    uint32_t history_account_ids[DRIVE_ENTRIES];
    bool history_recovery_ready,history_recovery_review;
    RestoreRecoveryReview history_recovery;

    bool slot_chooser,slot_loading,slot_confirm,slot_choices_error,slot_choices_more;
    size_t slot_choice,slot_choice_count;
    struct {char label[41],name[160],note[241];} slot_choices[CC_SLOT_LIMIT];
    bool linked, pending, busy, detail, review, usb, slot_source, slot_review, transfer;
    unsigned percent, transfer_bytes;
    bool transfer_paused,transfer_can_pause,transfer_pause_requested;
    uint64_t transfer_elapsed_ms;
    char storage_summary[128];
    unsigned restore_destinations;
    bool restore_cloned, restore_finished, restore_failed, sd_source;
    uint64_t restore_title_id;
    size_t review_cursor;
    struct { char from[96], to[64], source_date[11], destination_date[11];
             uint64_t source_bytes,destination_bytes;bool destination_known;
             uint32_t source, target;
    } review_rows[BACKUP_PROFILES];
    BackupInfo backup;
    RestoreIncident restore;
    size_t profile;
    bool include[BACKUP_PROFILES];
    uint32_t targets[BACKUP_PROFILES];
    char target_labels[BACKUP_PROFILES][64];
    char url[100], code[24], status[150], transfer_label[150];
    char files[DRIVE_ENTRIES][160], details[DRIVE_ENTRIES][160],slot_notes[DRIVE_ENTRIES][241];
    char folder[160];
    char uploaded_utc[DRIVE_ENTRIES][21], uploaded_from[DRIVE_ENTRIES][61];
    char updated_from[DRIVE_ENTRIES][61];
    bool drive_created[DRIVE_ENTRIES], listed_contents[DRIVE_ENTRIES], listed_size[DRIVE_ENTRIES];
    unsigned char size_state[DRIVE_ENTRIES]; /* CC_SIZE_* metadata completeness */
    bool size_directory[DRIVE_ENTRIES]; /* authoritative MIME, not app properties */
    unsigned short contents_count[DRIVE_ENTRIES], slot_count[DRIVE_ENTRIES];
    char modified_utc[DRIVE_ENTRIES][21], updated_utc[DRIVE_ENTRIES][21],
         sizes[DRIVE_ENTRIES][25];
    unsigned char kinds[DRIVE_ENTRIES];
    uint64_t title_ids[DRIVE_ENTRIES];
    bool more_files;
    unsigned char qr[512];
    unsigned page;
    size_t count, selected;
    char transfer_result[160];
    unsigned item_percent, item_index, item_count;
    char item_name[104];
    bool auth_error, list_error;
    unsigned trash_state; /* CLOUD_TRASH_* : actual worker result */
    unsigned trash_serial;
    long trash_http;
    int trash_transport;
    CloudTrashError trash_error;
    CloudTrashStage trash_stage;
    CloudTrashReply trash_reply;
    bool trash_checking,trash_already;
    char trash_name[160],trash_reason[64],trash_status[40];
    CloudTrashMessage trash_message;
    bool transfer_cancelling;
    unsigned transfer_outcome; /* 1 active, 2 success, 3 error, 4 cancelled */
    bool create_profile, downloading;
    unsigned downloaded;
} DriveView;
/* UI thread: requests an asynchronous refresh, returns snapshot or NULL if unlinked. */
const DriveProfile *drive_profile(void);
const DriveView *drive_view(void);
enum { DRIVE_DIAG_IDLE,DRIVE_DIAG_RUNNING,DRIVE_DIAG_OK,DRIVE_DIAG_FAILED };
unsigned drive_diagnostic_state(void);
bool drive_diagnostic_start(void);
CloudZonePreference drive_timezone(void);
CloudZoneComparison drive_timezone_comparison(CloudZonePreference p);
bool drive_timezone_set(CloudZonePreference next);
void drive_timezone_label(CloudZonePreference p,unsigned locale,char *out,size_t capacity);
const char *drive_timezone_hint(void);
bool drive_cloud_local_stamp(const char *utc,bool short_form,char out[32]);
const char *drive_cloud_size_caption(size_t index,bool full);
const char *drive_cloud_size_value(size_t index);
void drive_cloud_measure_visible(bool visible);
typedef struct {const char *origin,*key,*channel;int64_t date;uint64_t elapsed_ms;} ActivityReceipt;
void drive_note_session_receipt(const char *key,int64_t completed);
size_t drive_activity_session_count(void);
size_t drive_activity_session_index(size_t ordinal);
bool drive_activity_receipt(size_t ordinal, ActivityReceipt *receipt);
enum { DRIVE_LIB_SAVES, DRIVE_LIB_MEDIA, DRIVE_LIB_ACCOUNTS, DRIVE_LIB_DEBUG, DRIVE_LIB_COUNT };
void drive_library(unsigned library);
unsigned drive_cloud_library(void);
bool drive_cloud_loading(void);
bool drive_upload_accounts(size_t selection, bool full, const char *network, const uint8_t *marked,AccountOnlineChoice online);
bool drive_cloud_media(void);
/* Stable until next drive_tick publication. Optional real account thumbnail. */
const uint8_t *drive_cloud_mii(size_t index,unsigned side);
bool drive_cloud_account_pack(size_t index);
bool drive_trash_available(void);
void drive_init(const char *mount, const char *executable);
bool drive_tick(void);
int drive_take_upload_result(void);
unsigned drive_take_issue(char *title, size_t title_cap, char *error, size_t error_cap);
void drive_action(void);
bool drive_can_browse_save(void);
void drive_browse_save(void);
void drive_refresh(void);
void drive_invalidate_received(void);
bool drive_take_received_media(void);
void drive_show_page(unsigned page);
bool drive_history_game(uint64_t title,bool usb,bool recovery,const char *name);
void drive_leave_game_history(void);
bool drive_history_scoped(void);
bool drive_history_recovery(void);
bool drive_history_select_common(void);
void drive_select(int direction);
void drive_choose(size_t index);
bool drive_open_received_identity(const MediaItem *item);
bool drive_open_sd_backup(const char *path);
bool drive_open_cloud_folder(void);
void drive_page(int direction);
void drive_unlink(void);
void drive_pick_slot_source(void);
void drive_replace_slot(void);
void drive_upload_opened(void);
void drive_confirm_upload(const char *name, const char *note);
void drive_slot_move(int direction);
void drive_slot_choose(size_t index);
bool drive_slot_accept(void);
bool drive_slot_back(void);
bool drive_slot_replacing(void);
const char *drive_slot_previous_note(void);
void drive_cancel_upload_prompt(void);
bool drive_upload_debug(const char *path,const char *name);
bool drive_upload_media(size_t selected, bool multiple,bool visible_drc);
bool drive_take_media(void);
void drive_link_for_upload(void);
/* Wizard-owned authorization is not stored before final confirmation. */
bool drive_setup_begin(void);
bool drive_setup_ready(void);
bool drive_setup_finish(bool commit);
bool drive_upload_save(size_t game, size_t profile, bool all, const uint8_t *games,
                       const uint8_t *profiles, bool profile_backup);
void drive_export_opened(void);
const char *drive_opened_path(void);
bool drive_get_selection(BackupInfo *selection);
const char *drive_cloud_item_id(size_t index);
bool drive_cloud_item_can_rename(size_t index);
bool drive_cloud_item_can_trash(size_t index);
bool drive_name_available(void);
void drive_rename(const char *name);
bool drive_trash(void);
const char *drive_trash_result_message(void);
const char *drive_trash_phase_label(void);
const char *drive_trash_reply_label(void);
const char *drive_trash_message_label(void);
void drive_trash_diagnostic_label(char *out,size_t capacity);
void drive_back(void);
void drive_target(int direction);
bool drive_set_target(uint32_t id, const char *name);
void drive_match_profiles(void);
void drive_clone_all(void);
void drive_next_game(void);
void drive_toggle_profile(void);
void drive_prepare_restore(void);
void drive_storage(void);
void drive_incident_discard(void);
void drive_incident_log(void);
void drive_confirm_delete(void);
void drive_retry(void);
void drive_dismiss_restore(void);
bool drive_retry_restore_result(void);
unsigned drive_issue_ticket(void);
unsigned drive_take_resolved_ticket(void);
bool drive_can_retry_ticket(unsigned ticket);
bool drive_retry_snapshot(unsigned ticket);
bool drive_lan_temporary(char *path, size_t capacity);
int drive_lan_received(const char *path, const char *filename, const char *digest, const char *source,uint64_t elapsed_ms);
bool drive_transfer_control(TransferControl action);
void drive_shutdown(void);


/* Shared local account copy workflow, no Cloud connection required. */
const LocalCopyView *drive_local_copy_view(void);
bool drive_local_copy_begin(const SaveExport *game);
void drive_local_copy_unavailable(const SaveExport *game);
void drive_local_copy_move(int direction);
void drive_local_copy_page(int direction);
bool drive_local_copy_choose(size_t row);
bool drive_local_copy_confirm(void);
bool drive_local_copy_back(void);
