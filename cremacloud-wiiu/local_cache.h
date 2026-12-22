#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

enum { CC_STORAGE_CATEGORIES=7, CC_SPEED_SAVED_MAX=12 };
typedef struct {
    uint64_t total, free, categories[CC_STORAGE_CATEGORIES];
    int64_t date;
} CcStorageSnapshot;
typedef struct {
    uint64_t key;
    int64_t date;
    unsigned network_kind, profile;
    int latency_ms, download_kbps, upload_kbps;
} CcSpeedSample;
typedef struct {
    size_t count;
    CcSpeedSample entries[CC_SPEED_SAVED_MAX];
} CcSpeedHistory;

bool cc_storage_load(const char *path,CcStorageSnapshot *out);
bool cc_storage_save(const char *path,const CcStorageSnapshot *snapshot);
bool cc_speed_load(const char *path,CcSpeedHistory *out);
bool cc_speed_save(const char *path,const CcSpeedHistory *history);
bool cc_speed_record(CcSpeedHistory *history,CcSpeedSample sample);
uint64_t cc_network_key(unsigned kind,unsigned profile,const unsigned char *ssid,size_t length,
                        uint32_t gateway,uint32_t subnet);
