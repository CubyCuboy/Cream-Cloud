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
/* Phase-locked 30/60 Hz deadlines (thirds of a millisecond).
 * Promote only after several actually completed light GPU frames. One
 * expensive frame drops back to 30Hz; a short retry cooldown prevents oscillation.
 * No queued catch-up frames; a long stall re-anchors to the current time. */
typedef struct {unsigned good,cooldown;bool fast;} CcScrollPacing;
static inline unsigned cc_scroll_period(const CcScrollPacing *p){return p->fast?50u:100u;}
static inline void cc_scroll_observe(CcScrollPacing *p,unsigned work_us,unsigned frame_us){
 if(p->fast){
  if(work_us>13500u||frame_us>20500u){p->fast=false;p->good=0;p->cooldown=8;}
  return;
 }
 if(p->cooldown){--p->cooldown;return;}
 if(work_us<=10000u&&frame_us<=18000u){
  if(++p->good>=4u){p->fast=true;p->good=0;}
 }else p->good=0;
}
static inline bool cc_scroll_due(uint64_t due,uint64_t ms){return !due||ms*3u+2u>=due;}
static inline uint64_t cc_scroll_advance(uint64_t due,uint64_t ms,unsigned period){
 const uint64_t t=ms*3u;
 if(!due||(t>due&&t-due>period/2u))return t+period; /* skip late slots, never burst */
 if(t+2u<due)return due; /* unrelated, urgent model redraw before this slot */
 return due+period;
}
static inline uint64_t cc_scroll_presented(uint64_t due,uint64_t ms){return cc_scroll_advance(due,ms,100u);}
/* A controller step moves directly to its next focus; only the viewport
 * follows over a short easing curve. A repeated step retargets from the
 * current position, and a drag interrupts without waiting for the curve. */
typedef struct {float from,to,velocity;uint64_t at;unsigned duration;bool active;} CcScrollFollow;
/* Derivative of the actual previous follow at its displayed position; a
 * same-direction hold keeps momentum instead of restarting from zero.
 * Hermite monotonic bounds prevent overshoot in either direction. */
static inline float cc_scroll_follow_velocity(const CcScrollFollow *f,uint64_t ms){
 if(!f->active||!f->duration||ms<f->at||ms-f->at>=f->duration)return 0.f;
 const float t=(float)(ms-f->at)/(float)f->duration,t2=t*t;
 return (f->to-f->from)*(6.f*t-6.f*t2)/(float)f->duration+f->velocity*(3.f*t2-4.f*t+1.f);
}
static inline void cc_scroll_follow_retarget(CcScrollFollow *f,float from,float to,uint64_t ms,float retained){
 const float delta=to-from,distance=fabsf(delta);
 const unsigned duration=110u+(unsigned)(distance<120.f?distance/2.f:60.f);
 const float sign=delta>=0?1.f:-1.f,pace=distance/(float)duration;
 /* Fresh input/reversal responds immediately. A continuing same-direction
  * step retains its real velocity, clamped to a monotone curve. */
 const float inherited=retained*sign;
 const float speed=inherited>0.001f?fminf(3.f*pace,fmaxf(.8f*pace,inherited)):2.f*pace;
 *f=(CcScrollFollow){.from=from,.to=to,.velocity=sign*speed,.at=ms,.duration=duration,.active=from!=to};
}
static inline void cc_scroll_follow_begin(CcScrollFollow *f,float from,float to,uint64_t ms){
 cc_scroll_follow_retarget(f,from,to,ms,0.f);
}
static inline float cc_scroll_follow_at(CcScrollFollow *f,uint64_t ms){
 if(!f->active)return f->to;
 const uint64_t elapsed=ms>=f->at?ms-f->at:0;
 if(elapsed>=f->duration){f->active=false;return f->to;}
 const float t=(float)elapsed/(float)f->duration,t2=t*t,t3=t2*t;
 const float p=f->from+(f->to-f->from)*(3.f*t2-2.f*t3)+f->velocity*(float)f->duration*(t3-2.f*t2+t);
 return fmaxf(fminf(f->from,f->to),fminf(fmaxf(f->from,f->to),p));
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
  if(iv*s->v<0.f && (delta>=2||delta<=-2))s->v=0.f; /* a real reversal cannot fling in the old direction */
  s->v+=(iv-s->v)*weight;
  const float next=s->p+delta;
  s->p=ks_clamp(next,s->limit);if(next!=s->p)s->v=0.f;
  s->last=along;s->moved=ms;
 }
 s->stamp=ms;return true;
}
static inline bool ks_release(KineticScroll *s,uint64_t ms,bool reduce) {
 if(!s->down)return false;
 s->down=false;s->tick=ms;
 if(!s->drag || reduce || ms<s->moved || ms-s->moved>=85 || fabsf(s->v)<0.12f)s->v=0;
 else if(ms-s->moved>16){ /* paused finger, progressively shorter coast */
  const float remaining=(85.f-(float)(ms-s->moved))/69.f;
  s->v*=remaining*remaining;if(fabsf(s->v)<.12f)s->v=0;
 }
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
