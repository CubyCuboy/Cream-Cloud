#pragma once
#include <stdint.h>
#include <stddef.h>
#include <stdio.h>

/* UI uses decimal byte units; network bit-rate labels remain separate.
 * The input is always bytes, never bits or a pre-scaled count. */
static inline void cream_display_bytes(char *out, size_t capacity, uint64_t bytes)
{
    static const char *const units[] = {"B", "KB", "MB", "GB", "TB", "PB", "EB"};
    unsigned unit = 0;
    uint64_t scale = 1;
    while (unit < 6 && bytes / scale >= 1000) { scale *= 1000; ++unit; }
    if (!unit) snprintf(out, capacity, "%llu B", (unsigned long long)bytes);
    else {
        /* Divide the remainder before multiplying, avoiding overflow at EB. */
        uint64_t tenth = (bytes % scale) / (scale / 10);
        snprintf(out, capacity, "%llu.%llu %s",
                 (unsigned long long)(bytes / scale), (unsigned long long)tenth, units[unit]);
    }
}
