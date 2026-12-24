#ifndef CC_NOTES_HOLD_H
#define CC_NOTES_HOLD_H
#include <stdint.h>
#include <stdbool.h>
/* A tap is one ordinary note-row action. A continued physical hold starts
 * after the normal tap interval, then moves at a time-based pixel speed.
 * No fling on release and no catch-up jump after a stalled render. */
typedef struct {
    int source, direction;
    uint64_t start,last;
    bool armed;
} CcNotesHold;
static inline float cc_notes_hold_tick(CcNotesHold *h,uint64_t now,int source,int direction,bool pressed,int pitch){
    if(!direction || source<0 || pitch<=0){*h=(CcNotesHold){0};return 0;}
    if(pressed || (h->armed&&(h->direction!=direction||h->source!=source))){
        *h=(CcNotesHold){.source=source,.direction=direction,.start=now,.last=now,.armed=pressed};
        return 0;
    }
    if(!h->armed)return 0; /* held before the modal opened, or interrupted by a gesture */
    if(now<h->last){*h=(CcNotesHold){0};return 0;}
    uint64_t begin=h->start+250u,from=h->last>begin?h->last:begin;
    h->last=now;
    if(now<=from)return 0;
    uint64_t dt=now-from;if(dt>50u)dt=50u;
    float ramp=(float)(now-begin)/400.f;if(ramp>1.f)ramp=1.f;
    return direction*(float)pitch*(5.f+7.f*ramp)*(float)dt/1000.f;
}
#endif
