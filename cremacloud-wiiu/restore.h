#pragma once
#include "backup.h"

typedef struct {
    uint32_t source, target;
} RestoreMap;

typedef struct {
    char message[180], details[180];
    bool pending, can_retry;
} RestoreIncident;

int restore_probe(uint64_t title, bool usb, uint32_t target, bool *has_base);
bool restore_apply(const char *mount, const char *zip, uint64_t title, bool usb,
                   const RestoreMap *profiles, size_t count, RestoreIncident *incident);
bool restore_recover(const char *mount, RestoreIncident *incident);
bool restore_retry(const char *mount, RestoreIncident *incident);
bool restore_discard(const char *mount, RestoreIncident *incident);
void restore_request_cancel(void);
void restore_clear_cancel(void);
bool restore_log(const char *mount, const RestoreIncident *incident);
