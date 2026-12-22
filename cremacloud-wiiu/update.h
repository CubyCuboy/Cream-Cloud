#pragma once
#include <stdbool.h>

#define CREAM_UPDATE_VERSION "0.9.0"
typedef enum {
    UPDATE_IDLE, UPDATE_CHECKING, UPDATE_CURRENT, UPDATE_AVAILABLE, UPDATE_DOWNLOADING,
    UPDATE_VERIFYING, UPDATE_INSTALLING, UPDATE_READY, UPDATE_ERROR
} UpdatePhase;
typedef struct {
    UpdatePhase phase;
    unsigned progress;
    char version[32],notes[16384],status[192],filename[96];
} UpdateView;
/* Calls are made by the UI thread, after curl_global_init for check/install. */
const UpdateView *update_view(void);
bool update_check(void);
bool update_install(void);
bool update_cancel(void);
bool update_tick(void);
void update_init(const char *mount);
void update_shutdown(void);
