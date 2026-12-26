#pragma once
#include <stdbool.h>
#include <stdint.h>
/* Visible UI and audio must never wait for the local technical log. */
void cc_runtime_init(const char *mount);
void cc_runtime_present(uint32_t render_us);
/* Main presentation thread only. No device IDs/filenames, no per-frame IO. */
void cc_runtime_scroll_present(unsigned scope,unsigned input,int visible_px,bool retained,
    unsigned paint_us,unsigned upload_us,unsigned swap_us,uint64_t now_us);
typedef enum { CC_LOG_UPLOAD=1, CC_LOG_SD_SCAN, CC_LOG_MUSIC_IMPORT, CC_LOG_MUSIC_SCAN, CC_LOG_UPDATE, CC_LOG_MUSIC_UNDERRUN, CC_LOG_MUSIC_RECOVERY, CC_LOG_MUSIC_CALLBACK_GAP, CC_LOG_NAVIGATION, CC_LOG_CONNECTION, CC_LOG_QUEUE, CC_LOG_RECEIVE, CC_LOG_DRIVE_ERROR, CC_LOG_DISCOVERY } CcRuntimeEvent;
void cc_runtime_event(CcRuntimeEvent event,int result);
void cc_runtime_tick(unsigned video_status, unsigned backend, unsigned fallbacks, bool video_busy, unsigned audio_pending,
                     unsigned jobs, uint64_t now_ms);
bool cc_runtime_pressure(void);
void cc_runtime_pause(void);
void cc_runtime_shutdown(void);

#include "diagnostics.h"
CcDiagPerformance cc_runtime_performance(void);
