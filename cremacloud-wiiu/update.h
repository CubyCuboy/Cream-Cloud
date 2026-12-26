#pragma once
#include <stdbool.h>
#include "update_policy.h"

#ifndef CREAM_INTERNAL_BUILD
#define CREAM_UPDATE_VERSION "1.5.0"
#else
#define CREAM_UPDATE_VERSION "1.5.0-i1"
#endif
typedef enum {
    UPDATE_IDLE, UPDATE_CHECKING, UPDATE_CURRENT, UPDATE_AVAILABLE, UPDATE_DOWNLOADING,
    UPDATE_VERIFYING, UPDATE_INSTALLING, UPDATE_READY, UPDATE_ERROR
} UpdatePhase;
typedef struct {
    UpdatePhase phase,failed_phase; /* Exact worker phase for terminal errors. */
    unsigned progress,received_bytes,expected_bytes,elapsed_seconds;
    unsigned release_count,release_index;
    bool downgrade,ready_persisted;
    char version[32],notes[16384],status[192],filename[96];
} UpdateView;
/* A selected alternate verified release owns its own notes; checking must
 * not expose stale release metadata and the installed version stays one card. */
static inline bool update_has_selected_notes(const UpdateView *v){
    return v->version[0] && v->phase!=UPDATE_IDLE &&
        v->phase!=UPDATE_CHECKING && v->phase!=UPDATE_CURRENT;
}
/* Calls are made by the UI thread, after curl_global_init for check/install. */
const UpdateView *update_view(void);
const char *update_installed_notes(void);
bool update_restart_supported(void);
/* Must follow verified successful update_apply_on_exit and closing all SD consumers. */
bool update_restart_after_apply(int result);
bool update_check(void);
bool update_install(void);
bool update_install_background(void);
bool update_background_active(void);
bool update_ready_fence(void);
bool update_ready_available(void);
bool update_ready_probe_active(void);
bool update_take_ready_prompt(bool quiet);
bool update_ready_prompt_pending(void);
bool update_park_ready(void);
void update_open_ready(void);
bool update_authorize_apply(void);
bool update_cancel_allowed(void);
/* Only the distinct, explicit older-version confirmation may call this. */
bool update_install_older(void);
/* Browse the verified catalogue in descending version order; never downloads. */
bool update_release_step(int direction);
bool update_cancel(void);
bool update_tick(void);
void update_init(const char *mount);
void update_shutdown(void);
/* Called only after all content consumers stop, before unmounting the SD. */
int update_apply_on_exit(void);
void update_release_loader(void);
typedef enum { UPDATE_OFFER_OPEN,UPDATE_OFFER_LATER,UPDATE_OFFER_SKIP,UPDATE_OFFER_DISABLE } UpdateOfferAction;
const CcUpdatePolicy *update_policy(void);
bool update_set_automatic(bool enabled);
bool update_notification_popups(void);
bool update_set_notification_popups(bool enabled);
bool update_notice_visible(const CcUpdateNotice *notice);
bool update_notice_flag(const char *version,unsigned flag,bool enabled);
bool update_notice_later(const char *version);
bool update_notice_select(const char *version);
bool update_select_previous(void);
bool update_metadata_active(void);
void update_startup_poll(bool network,bool quiet,uint64_t now);
/* Leaving initial Home or explicitly checking ends the startup offer window. */
void update_startup_abandon(void);
/* Only new in-session discoveries may produce a transient notification. */
bool update_take_notice_toast(char version[32]);
bool update_take_prompt(bool quiet,bool *resumed);
void update_background_pause(bool blocked);
bool update_promote_background(void);
void update_defer_prompt(void);
bool update_offer_action(UpdateOfferAction action);
void update_mark_foreground_ready(void);
const char *update_backup_name(void);
bool update_boot_verified(void);
void update_find_legacy_backup(void);
const char *update_legacy_backup_name(void);
bool update_enable_legacy_backup(void);

bool update_recovery_available(void);
bool update_recovery_prepare(void);
bool update_is_recovery(void);
void update_recovery_authorize(void);
void update_recovery_abort(void);
