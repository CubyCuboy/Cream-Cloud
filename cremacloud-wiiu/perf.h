#pragma once
#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>
#include <coreinit/time.h>
#include "runtime_health.h"

#ifdef CREAM_PERF
typedef struct {
    unsigned fps, average, frame_us, logic_us, draw_us, present_us, p95_us, p99_us;
    unsigned late, samples, draws, textures, workers;
    unsigned trace[48];
} PerfView;
const PerfView *perf_view(void);
bool perf_enabled(void);
void perf_toggle(const char *mount, const char *backend);
void perf_logic(OSTime start, unsigned workers);
void perf_frame(OSTime start, OSTime before_present, unsigned draws, unsigned textures);
void perf_pause(void);
#else
static inline void perf_logic(OSTime start, unsigned workers) {(void)start;(void)workers;}
static inline void perf_frame(OSTime start, OSTime before_present, unsigned draws, unsigned textures)
{(void)before_present;(void)draws;(void)textures; cc_runtime_present((uint32_t)OSTicksToMicroseconds(OSGetSystemTime()-start));}
static inline void perf_pause(void) {cc_runtime_pause();}
#endif

