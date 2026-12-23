#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
typedef struct {int64_t finished;uint64_t bytes,elapsed_ms;bool sent;
 char name[160],origin[100],destination[100],channel[24];} MovementReceipt;
void movement_begin(const char *journal);
bool movement_open(void);
size_t movement_count(void);
bool movement_read(size_t newest_first,MovementReceipt *record);
/* Caller holds the same mutex as appenders. No media path is an argument. */
bool movement_clear_previous(void);
