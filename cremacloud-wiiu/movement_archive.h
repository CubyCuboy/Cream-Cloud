#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
typedef struct {int64_t finished;uint64_t bytes,elapsed_ms;bool sent,failed,general;
 char name[160],origin[100],destination[100],channel[24],device_type[24],error[160];} MovementReceipt;
enum { MOVEMENT_ALL, MOVEMENT_LAN_SENT, MOVEMENT_LAN_RECEIVED, MOVEMENT_CLOUD_SENT, MOVEMENT_CLOUD_RECEIVED, MOVEMENT_CATEGORIES };
void movement_begin(const char *journal);
bool movement_open(void);
size_t movement_count(void);
bool movement_read(size_t newest_first,MovementReceipt *record);
size_t movement_count_filtered(unsigned category,bool errors_only);
bool movement_read_filtered(unsigned category,bool errors_only,size_t newest_first,MovementReceipt *record);
bool movement_truncated(void);
/* Caller holds the same mutex as appenders. No media path is an argument. */
bool movement_clear_previous(void);
