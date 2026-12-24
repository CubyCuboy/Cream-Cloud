#pragma once

#include "lan.h"
#include "account_export_choice.h"
#include "peer_drop.h"
#include "backup.h"
#include "media.h"
#include <stdint.h>

enum { QUEUE_MAX_TARGETS = LAN_MAX_SERVERS * 3, QUEUE_BATCHES = 8,
       QUEUE_ROWS = QUEUE_MAX_TARGETS * QUEUE_BATCHES + MEDIA_SEND_HISTORY };
typedef enum { QUEUED, PACKING, UPLOADING, SENT, OFFERED, SEND_REJECTED, SEND_FAILED, SEND_CANCELLED, RECONNECTING } SendState;
typedef struct {
    unsigned batch;
    size_t target;
    SendState state;
    unsigned progress;
    unsigned record_id;int64_t completed_at;
    unsigned attempts;
    uint64_t bytes, elapsed_ms, confirmed_bytes;
    bool from_previous_session,local_copy; /* display-only route, never inferred from a LAN peer name */
    bool paused, pause_requested, can_pause, priority, interrupted,receiver_failed, can_retry, can_continue;
    unsigned short port;
    char error[220];
    char game[96], device[80], host[16], scope[72], type[40];
} SendRow;
typedef struct {
    unsigned revision;
    size_t count, pending, active, sent, failed;
    SendRow rows[QUEUE_ROWS];
    size_t confirmed_n;uint64_t confirmed[QUEUE_MAX_TARGETS * QUEUE_BATCHES]; /* batch:target, not display row */
} QueueView;

bool send_queue_add(const char *mount, size_t game, size_t profile, bool all,
                    const LanServer *targets, size_t count, unsigned checked,
                    const uint8_t *games, const uint8_t *profiles, bool profile_backup,
                    bool local_copy, const char **error);
bool send_queue_add_file(const char *path, const char *title, const BackupInfo *selection,
                         const LanServer *targets, size_t count, unsigned checked, const char **error);
bool send_queue_add_media(const char *path, const char *name, const LanServer *targets,
                          size_t count, unsigned checked, const char **error);
bool send_queue_add_account(const char *mount, const char *title, const uint32_t *account_ids,
                            const char (*account_names)[64], size_t account_count, const char *network_mode, AccountOnlineChoice online,
                            const LanServer *targets, size_t count, unsigned checked,
                            bool local_copy, const char **error);
bool send_queue_uses_file(const char *path);
bool send_queue_snapshot(QueueView *view);
bool send_queue_busy(void);
void send_queue_drop_list(PeerDropPlan *plan);
bool send_queue_drop_apply(const PeerDropPlan *approved);
bool send_queue_withdraw(unsigned batch,size_t target,unsigned attempt);
bool send_queue_retry_attempt(unsigned batch,size_t target,unsigned attempt);
bool send_queue_retry(unsigned batch, size_t target);
bool send_queue_save_log(const char *mount, const SendRow *row);
bool send_queue_control(unsigned batch,size_t target,TransferControl action);
void send_queue_cancel(unsigned batch, size_t target);
void send_queue_load_interrupted(const char *mount);
void send_queue_shutdown(void);

