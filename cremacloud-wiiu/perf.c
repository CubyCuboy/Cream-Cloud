#include "perf.h"
#ifdef CREAM_PERF
#include <stdio.h>
#include <string.h>

enum { WINDOW=240, STEP=250, BINS=1001 };
static bool enabled;
static OSTime previous, next_view;
static unsigned frame[WINDOW], cursor, count, samples, late, worst;
static unsigned bins[BINS];
static uint64_t total, logic_total, draw_total, present_total;
static unsigned logic, jobs;
static PerfView view;

static unsigned micros(OSTime delta) { return (unsigned)OSTicksToMicroseconds(delta); }
static unsigned percentile(const unsigned *hist, unsigned n, unsigned percent)
{
    unsigned target = (unsigned)(((uint64_t)n * percent + 99) / 100), seen = 0;
    if (!target) return 0;
    for (unsigned i = 0; i < BINS; ++i)
        if ((seen += hist[i]) >= target) return i * STEP;
    return 0;
}

bool perf_enabled(void) { return enabled; }
const PerfView *perf_view(void) { return &view; }
void perf_pause(void) { previous = 0; logic = 0; cc_runtime_pause(); }

void perf_toggle(const char *mount, const char *backend)
{
    if (!enabled) {
        enabled = true;
        previous = next_view = 0;
        cursor = count = samples = late = worst = logic = jobs = 0;
        total = logic_total = draw_total = present_total = 0;
        memset(bins, 0, sizeof(bins));
        memset(&view, 0, sizeof(view));
        return;
    }
    enabled = false;
    if (!mount || !samples) return;
    char path[256];
#ifdef CREAM_PERF_BASELINE
    const char *mode = "base";
#else
    const char *mode = "opt";
#endif
    for (unsigned run = 1; run <= 100; ++run) {
        snprintf(path, sizeof(path), "%s/cream-perf-%s-%02u.tsv", mount, mode, run);
        FILE *existing = fopen(path, "rb");
        if (existing) {
            fclose(existing);
            continue;
        }
        FILE *file = fopen(path, "w");
        if (!file) return;
        fprintf(file, "variant\tbackend\tframes\tfps\tmean_us\tp95_bucket_us\tp99_bucket_us\tmax_us\tover_16667us\tlogic_avg_us\tdraw_avg_us\tpresent_avg_us\n");
        fprintf(file, "%s\t%s\t%u\t%.2f\t%llu\t%u\t%u\t%u\t%u\t%llu\t%llu\t%llu\n", mode,
                backend, samples, total ? 1000000.0 * samples / total : 0.0,
                (unsigned long long)(total / samples), percentile(bins,samples,95),
                percentile(bins,samples,99), worst, late,
                (unsigned long long)(logic_total / samples), (unsigned long long)(draw_total / samples),
                (unsigned long long)(present_total / samples));
        fclose(file);
        break;
    }
}

void perf_logic(OSTime start, unsigned workers)
{
    if (!enabled) return;
    logic += micros(OSGetSystemTime() - start);
    jobs = workers;
}

void perf_frame(OSTime start, OSTime before_present, unsigned draws, unsigned textures)
{
    OSTime now = OSGetSystemTime();
    cc_runtime_present(micros(now-start));
    if (!enabled) return;
    if (!previous) { previous = now; logic = 0; return; }
    unsigned gap = micros(now - previous);
    previous = now;
    if (!gap) return;

    frame[cursor++ % WINDOW] = gap;
    if (count < WINDOW) ++count;
    ++samples;
    total += gap;
    draw_total += micros(before_present - start);
    present_total += micros(now - before_present);
    logic_total += logic;
    if (gap > 16667) ++late;
    if (gap > worst) worst = gap;
    unsigned bucket = (gap + STEP - 1) / STEP;
    ++bins[bucket < BINS ? bucket : BINS - 1];
    unsigned sampled_logic = logic;
    logic = 0;
    if (now < next_view) return;
    next_view = now + OSMillisecondsToTicks(500);
    uint64_t recent = 0;
    for (unsigned i = 0; i < count; ++i) recent += frame[i];
    view = (PerfView){
        .fps = (unsigned)(1000000ull * count / (recent ? recent : 1)),
        .average = (unsigned)(1000000ull * samples / total),
        .frame_us = gap, .logic_us = sampled_logic, .draw_us = micros(before_present - start),
        .present_us = micros(now - before_present), .p95_us = percentile(bins,samples,95),
        .p99_us = percentile(bins,samples,99), .late = late, .samples = samples,
        .draws = draws, .textures = textures, .workers = jobs
    };
    unsigned n = count < 48 ? count : 48;
    for (unsigned i = 0; i < n; ++i) view.trace[48-n+i] = frame[(cursor-n+i) % WINDOW];
}
#endif

