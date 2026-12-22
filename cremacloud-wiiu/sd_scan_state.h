#pragma once
#include <stdbool.h>
#include <stdatomic.h>

typedef enum { SD_SCAN_IDLE, SD_SCAN_CAPACITY, SD_SCAN_MULTIMEDIA, SD_SCAN_RECEIVED, SD_SCAN_BACKUPS,
    SD_SCAN_ACCOUNTS, SD_SCAN_CAPTURES, SD_SCAN_APP, SD_SCAN_TEMPORARY, SD_SCAN_SAVE } SdScanPhase;
enum { SD_SCAN_STEPS=SD_SCAN_TEMPORARY };
typedef enum { SD_SCAN_NONE, SD_SCAN_SUCCESS, SD_SCAN_ABORTED, SD_SCAN_FAILED } SdScanResult;

typedef enum { SD_WORK_RUNNING, SD_WORK_CANCELLED, SD_WORK_COMMITTING } SdWorkState;

/* Exactly one operation can own the transition out of RUNNING. A cancelled
 * walk cannot replace the old cache; once committing begins, keep the complete
 * new snapshot and wait for that short atomic write to finish. */
static inline bool sd_claim_work(atomic_int *state,SdWorkState goal)
{
    int expected=SD_WORK_RUNNING;
    return atomic_compare_exchange_strong(state,&expected,goal);
}
static inline unsigned sd_steps_done(SdScanPhase phase)
{
    if(phase<=SD_SCAN_CAPACITY)return 0;
    if(phase>=SD_SCAN_SAVE)return SD_SCAN_STEPS;
    return (unsigned)phase-1;
}
