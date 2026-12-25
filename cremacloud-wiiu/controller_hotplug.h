#pragma once
#include <stdbool.h>
#include <stdint.h>
/* Channel labels are not identities across a disconnect. An episode is
 * armed only after neutral input; the synchronization key cannot become
 * A, a destructive confirmation or a long-press on the first sample. */
typedef struct {uint32_t generation;unsigned extension;bool connected,armed;} CcPadEpisode;
static inline bool cc_pad_observe(CcPadEpisode *e,bool connected,unsigned extension){
    if(e->connected==connected&&(!connected||e->extension==extension))return false;
    if(++e->generation==0)++e->generation;
    e->connected=connected;e->extension=extension;e->armed=false;
    return true;
}
static inline bool cc_pad_input(CcPadEpisode *e,bool neutral){
    if(!e->connected)return false;
    if(e->armed)return true;
    if(neutral)e->armed=true;
    return false;
}
static inline bool cc_pad_recent(const CcPadEpisode *e,uint32_t generation,uint64_t seen,uint64_t now){
    return e->connected&&e->armed&&generation&&generation==e->generation&&seen&&now>=seen&&now-seen<=750;
}

enum { CC_REMOTE_REST_MS=3000 };
typedef struct {uint64_t since;bool held,eligible;} CcRemotePlusTap;
/* The raw + tap routes the existing short shortcut. It is disjoint from
 * the shared Rest hold, and a chord/long release never becomes a tap. */
static inline bool cc_remote_plus_tap(CcRemotePlusTap *s,bool held,bool chord,uint64_t now){
    if(held&&!s->held){s->since=now;s->eligible=!chord;}
    if(chord)s->eligible=false;
    const bool tap=!held&&s->held&&s->eligible&&now>=s->since&&now-s->since<CC_REMOTE_REST_MS;
    s->held=held;if(!held)s->eligible=false;
    return tap;
}
