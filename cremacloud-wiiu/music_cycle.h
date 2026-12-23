#pragma once
#include <stdbool.h>
#include <stdint.h>

enum { SYSTEM_MUSIC_REPEATS = 3, SYSTEM_MUSIC_FADE_MS = 1200 };

typedef struct {
    unsigned completed;
    uint64_t position, duration;
    bool system;
} MusicCycle;

/* Learn the decoded duration at a clean EOF. This avoids scanning an MP3 on
 * the UI thread and counts decoded samples instead of container estimates. */
static inline bool music_cycle_repeat(MusicCycle *cycle,bool repeat)
{
    if(!cycle->system)return repeat;
    if(!cycle->position)return false; /* Empty/corrupt track is not a completed pass. */
    cycle->duration=cycle->position;
    cycle->position=0;
    if(cycle->completed<SYSTEM_MUSIC_REPEATS)++cycle->completed;
    return repeat && cycle->completed<SYSTEM_MUSIC_REPEATS;
}

static inline unsigned music_cycle_sample(MusicCycle *cycle,bool repeat,unsigned rate)
{
    if(!cycle->system)return 256;
    const uint64_t at=++cycle->position;
    uint64_t fade=(uint64_t)rate*SYSTEM_MUSIC_FADE_MS/1000;
    if((repeat && cycle->completed+1<SYSTEM_MUSIC_REPEATS) || !fade || !cycle->duration)return 256;
    if(fade>cycle->duration)fade=cycle->duration;
    const uint64_t remaining=at<cycle->duration?cycle->duration-at:0;
    return remaining>=fade?256:(unsigned)(remaining*256/fade);
}
