#pragma once
#include <stdbool.h>
#include <stdint.h>

enum { SYSTEM_MUSIC_REPEATS = 3, SYSTEM_MUSIC_FADE_MS = 6500 };

typedef struct {
    unsigned completed;
    uint64_t position, duration;
    bool system;
    /* Only for the new, gapless system tracks: reduce clicks from discontinuous
       source boundaries without changing tempo, file duration, or decoding. */
    int previous_l,previous_r,delta_l,delta_r;
    unsigned seam_left,seam_total;
    bool wrapping;
} MusicCycle;

static inline bool music_cycle_repeat(MusicCycle *cycle,bool repeat)
{
    if(!cycle->system)return repeat;
    if(!cycle->position)return false;
    cycle->duration=cycle->position;
    cycle->position=0;
    if(repeat)cycle->completed=0;
    else if(cycle->completed<SYSTEM_MUSIC_REPEATS)++cycle->completed;
    bool again=repeat || cycle->completed<SYSTEM_MUSIC_REPEATS;
    cycle->wrapping=again;
    return again;
}

static inline unsigned music_cycle_sample(MusicCycle *cycle,bool repeat,unsigned rate)
{
    if(!cycle->system)return 256;
    const uint64_t at=++cycle->position;
    uint64_t fade=(uint64_t)rate*SYSTEM_MUSIC_FADE_MS/1000;
    if(repeat || cycle->completed+1<SYSTEM_MUSIC_REPEATS || !fade || !cycle->duration)return 256;
    if(fade>cycle->duration)fade=cycle->duration;
    const uint64_t remaining=at<cycle->duration?cycle->duration-at:0;
    return remaining>=fade?256:(unsigned)(remaining*256/fade);
}
static inline int music_cycle_clip(int x)
{
    return x>32767?32767:x<-32768?-32768:x;
}
static inline void music_cycle_smooth(MusicCycle *c,unsigned rate,int16_t *l,int16_t *r)
{
    if(!c->system)return;
    if(c->wrapping){
        c->wrapping=false;
        c->seam_total=c->seam_left=rate/80; /* 12.5 ms, preserves sample count. */
        if(c->duration<c->seam_total*4u)c->seam_total=c->seam_left=0;
        c->delta_l=c->previous_l-*l;c->delta_r=c->previous_r-*r;
    }
    if(c->seam_left){
        int gain=(int)(c->seam_left*256u/c->seam_total);
        *l=(int16_t)music_cycle_clip(*l+c->delta_l*gain/256);
        *r=(int16_t)music_cycle_clip(*r+c->delta_r*gain/256);
        --c->seam_left;
    }
    c->previous_l=*l;c->previous_r=*r;
}
