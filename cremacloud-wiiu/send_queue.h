#pragma once

#include "lan.h"
#include "backup.h"
#include <stdint.h>

enum { QUEUE_MAX_TARGETS = LAN_MAX_SERVERS * 3, QUEUE_BATCHES = 8,
       QUEUE_ROWS = QUEUE_MAX_TARGETS * QUEUE_BATCHES };
typedef enum { QUEUED, PACKING, UPLOADING, SENT, OFFERED, SEND_REJECTED, SEND_FAILED, SEND_CANCELLED } SendState;
typedef struct {
    unsigned batch;
    size_t target;
    SendState state;
    unsigned progress;
    unsigned attempts;
    unsigned short port;
    char error[220];
    char game[96], device[80], host[16], scope[72], type[40];
} SendRow;
typedef struct {
    unsigned revision;
    size_t count, pending, active, sent, failed;
    SendRow rows[QUEUE_ROWS];
} QueueView;

bool send_queue_add(const char *mount, size_t game, size_t profile, bool all,
                    const LanServer *targets, size_t count, unsigned checked,
                    const uint8_t *games, const uint8_t *profiles, bool profile_backup,
                    bool local_copy, const char **error);
bool send_queue_add_file(const char *path, const char *title, const BackupInfo *selection,
                         const LanServer *targets, size_t count, unsigned checked, const char **error);
bool send_queue_add_media(const char *path, const char *name, const LanServer *targets,
                          size_t count, unsigned checked, const char **error);
bool send_queue_uses_file(const char *path);
bool send_queue_snapshot(QueueView *view);
bool send_queue_retry(unsigned batch, size_t target);
bool send_queue_save_log(const char *mount, const SendRow *row);
void send_queue_cancel(unsigned batch, size_t target);
void send_queue_shutdown(void);
