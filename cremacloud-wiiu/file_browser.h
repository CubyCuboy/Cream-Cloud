#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "sd_scan_state.h"

enum { FILE_EXTERNAL, FILE_MULTIMEDIA, FILE_RECEIVED, FILE_BACKUP, FILE_ONLINE, FILE_CAPTURE, FILE_APP, FILE_KIND_COUNT };
typedef struct {
    char name[256];
    uint64_t size;
    int64_t date;
    unsigned kind;
    bool folder, shortcut, removable;
} BrowserEntry;
typedef struct {
    char path[768], notice[120];
    uint64_t total, free, used[FILE_KIND_COUNT];
    size_t count;
    const BrowserEntry *entries;
    bool loading, cached, cache_failed, scanning, scan_cancelling;
    SdScanPhase scan_phase;
    SdScanResult scan_result;
    unsigned scan_items;
    int64_t scanned_at;
} BrowserView;

void file_browser_open(const char *mount);
void file_browser_close(void);
void file_browser_shutdown(void);
bool file_browser_tick(void);
bool file_browser_progress_tick(void);
const BrowserView *file_browser_view(void);
bool file_browser_enter(size_t index);
bool file_browser_up(void);
bool file_browser_get_path(size_t index, char *path, size_t capacity);
bool file_browser_delete(size_t index);
void file_browser_refresh(void);
bool file_browser_analyze(void);
bool file_browser_cancel_analysis(void);
uint64_t file_browser_entry_size(const BrowserEntry *entry);
bool sd_free_space(const char *mount, uint64_t *bytes);
void file_browser_size(char *out, size_t capacity, uint64_t bytes);

/* Same admission used by rendering, hover and actual activation. */
bool file_browser_entry_openable(const BrowserEntry *entry);
bool file_browser_open_media(size_t index);
