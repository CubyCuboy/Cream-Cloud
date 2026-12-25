#pragma once
#include <stdint.h>
#include <stdbool.h>
#include "update_policy.h"

/* Primary and mirror are separate HTTP origins; a server's retry instruction
 * must never silence the other. Five-minute comparison only when a healthy
 * primary has no newer release (Raw GitHub also caches for five minutes). */
enum { CC_FEED_PRIMARY,CC_FEED_MIRROR,CC_FEED_COUNT,CC_FEED_CONFIRM_MS=300000,
       CC_FEED_FAILURE_MS=30000,CC_FEED_FAILURE_MAX_MS=900000 };
typedef struct {uint64_t until_ms;unsigned failures;} CcFeedSchedule;
static inline bool cc_feed_due(const CcFeedSchedule *s,uint64_t now){return now>=s->until_ms;}
static inline uint64_t cc_feed_wait(const CcFeedSchedule *s,uint64_t now){return s->until_ms>now?s->until_ms-now:0;}
static inline void cc_feed_finished(CcFeedSchedule *s,uint64_t now,bool valid,uint64_t server_delay){
    uint64_t delay=0;
    if(valid)s->failures=0;
    else{
        if(s->failures<6)++s->failures;
        delay=(uint64_t)CC_FEED_FAILURE_MS<<(s->failures-1);
        if(delay>CC_FEED_FAILURE_MAX_MS)delay=CC_FEED_FAILURE_MAX_MS;
    }
    if(delay<server_delay)delay=server_delay;
    s->until_ms=cc_update_deadline(now,delay);
}
