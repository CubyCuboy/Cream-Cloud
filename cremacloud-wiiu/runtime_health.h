#pragma once
#include <stdbool.h>
#include <stdint.h>
/* Visible UI and audio must never wait for the local technical log. */
void cc_runtime_init(const char *mount);
void cc_runtime_present(uint32_t render_us);
typedef enum { CC_LOG_UPLOAD=1, CC_LOG_SD_SCAN, CC_LOG_MUSIC_IMPORT, CC_LOG_MUSIC_SCAN, CC_LOG_UPDATE, CC_LOG_MUSIC_UNDERRUN, CC_LOG_MUSIC_RECOVERY, CC_LOG_MUSIC_CALLBACK_GAP } CcRuntimeEvent;
void cc_runtime_event(CcRuntimeEvent event,int result);
void cc_runtime_tick(unsigned video_status, unsigned backend, unsigned fallbacks, bool video_busy, unsigned audio_pending,
                     unsigned jobs, uint64_t now_ms);
bool cc_runtime_pressure(void);
void cc_runtime_pause(void);
void cc_runtime_shutdown(void);
