#pragma once
#include <stdbool.h>
#include "local_cache.h"
typedef enum { SPEED_IDLE,SPEED_LATENCY,SPEED_DOWNLOAD,SPEED_UPLOAD,SPEED_DONE,SPEED_ERROR,SPEED_CANCELLED } SpeedStage;
typedef struct {
    SpeedStage stage;
    int progress, latency_ms, download_kbps, upload_kbps, error;
} SpeedView;
/* The saved history is local only. A zero position denotes the current network. */
void speed_open(const char *mount);
bool speed_start(void);
bool speed_has_network(void);
bool speed_move_history(int direction);
size_t speed_history_count(void);
unsigned speed_history_position(void);
const CcSpeedSample *speed_history_sample(void);
bool speed_history_is_current_network(void);
const char *speed_cache_status(void);
bool speed_tick(void);
void speed_cancel(void);
void speed_shutdown(void);
const SpeedView *speed_view(void);
