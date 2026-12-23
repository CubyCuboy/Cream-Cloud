/* In GamePad logical pixels. One owner, one contact and one time base.
 * No allocations, timers, frames, or work scheduled after settling. */
#ifndef CREAM_KINETIC_SCROLL_H
#define CREAM_KINETIC_SCROLL_H
#include <stdint.h>
#include <stdbool.h>
#include <math.h>
typedef struct {
 float p, v, limit;
 int origin, across, last;
 uint64_t stamp, moved, tick;
 bool down, drag, stopped, rejected;
} KineticScroll;
/* One phase-locked 30 Hz deadline (thirds of a millisecond). Rendering time
 * is part of each period, not a delay to add after presentation. Long stalls
 * re-anchor without replaying stale positions or burst-redrawing old frames. */
static inline bool cc_scroll_due(uint64_t due,uint64_t ms){return !due||ms*3u+2u>=due;}
static inline uint64_t cc_scroll_presented(uint64_t due,uint64_t ms){
 const uint64_t t=ms*3u;
 if(!due||t>=due+100u)return t+100u;
 if(t+2u<due)return due; /* unrelated, urgent model redraw before this slot */
 return due+100u;
}
static inline float ks_clamp(float p,float ceiling){return p<0?0:p>ceiling?ceiling:p;}
static inline void ks_begin(KineticScroll *s,float position,float limit,int along,int across,uint64_t ms){
 const bool stopped=fabsf(s->v)>0.01f;
 *s=(KineticScroll){.p=ks_clamp(position,limit),.limit=limit,.origin=along,.across=across,
   .last=along,.stamp=ms,.moved=ms,.tick=ms,.down=true,.stopped=stopped};
}
static inline bool ks_drag(KineticScroll *s,int along,int across,uint64_t ms) {
 if(!s->down||s->rejected)return false;
 const int delta=s->last-along;
 const float distance=fabsf((float)(along-s->origin)),cross=fabsf((float)(across-s->across));
 if(!s->drag) {
  if(cross>13 && cross>distance*1.3f){s->rejected=true;return false;}
  if(distance<7 || distance<cross*1.10f)return false;
  s->drag=true;
 }
 if(delta){
  uint64_t dt=ms>=s->moved?ms-s->moved:0;
  if(!dt)dt=1;
  float iv=(float)delta/(float)dt;
  if(iv>3.4f)iv=3.4f;if(iv< -3.4f)iv=-3.4f;
  const float weight=dt>80?0.90f:(float)dt/((float)dt+16.f);
  s->v+=(iv-s->v)*weight;
  s->p=ks_clamp(s->p+delta,s->limit);
  s->last=along;s->moved=ms;
 }
 s->stamp=ms;return true;
}
static inline bool ks_release(KineticScroll *s,uint64_t ms,bool reduce) {
 if(!s->down)return false;
 s->down=false;s->tick=ms;
 if(!s->drag || reduce || ms<s->moved || ms-s->moved>85 || fabsf(s->v)<0.12f)s->v=0;
 return s->drag || s->stopped;
}
static inline bool ks_tick(KineticScroll *s,uint64_t ms) {
 if(s->down || s->v==0 || ms<=s->tick)return false;
 const uint64_t elapsed=ms-s->tick;
 /* Integrate ahead of the compositor, rather than quantizing 16.7-ms
  * display intervals into alternating 12/24-ms jumps. Float position stays
  * exact; a new raster is requested only if a visible pixel has changed. */
 if(elapsed<4)return false;
 s->tick=ms;
 if(elapsed>220){s->v=0;return false;} /* suspend/resume must not fling */
 const float dt=(float)elapsed,v=s->v;
 /* Closed form for a constant deceleration: frame-rate independent. */
 const float friction=0.0042f, t=fminf(dt,fabsf(v)/friction);
 const float sign=v>0?1.f:-1.f;
 float pos=s->p+t*(v-sign*0.5f*friction*t);
 s->p=ks_clamp(pos,s->limit);
 s->v=t<dt || s->p!=pos?0:v-sign*friction*t;
 if(fabsf(s->v)<0.022f)s->v=0;
 return true;
}
#endif
