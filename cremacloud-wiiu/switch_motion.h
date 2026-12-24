#pragma once
#include <stdint.h>
#include <stdbool.h>
/* A bounded elastic thumb retargets from its exact visual position. A
 * slight overshoot is compressed into the track instead of crossing its rim. */
enum { CC_SWITCH_MS=240, CC_SWITCH_ONE=1024, CC_SWITCH_COUNT=12 };
typedef struct { uint64_t started,seen; int from; bool ready,target,moving; } CcSwitchMotion;
typedef struct { int progress; unsigned squash; } CcSwitchPose;
static inline CcSwitchPose cc_switch_pose(const CcSwitchMotion *m,uint64_t now){
    if(!m->ready||!m->moving||now>=m->started+CC_SWITCH_MS)
        return (CcSwitchPose){m->target?CC_SWITCH_ONE:0,0};
    const uint64_t dt=now>m->started?now-m->started:0;
    /* Sampled critically damped bounce: increasingly small rebound,
       with an exact resting value. Interpolate between phase points. */
    static const int ease[]={0,148,465,775,1004,1092,1034,1000,1024};
    const unsigned phase=(unsigned)(dt*8u/CC_SWITCH_MS);
    const unsigned f=(unsigned)(dt*8u%CC_SWITCH_MS);
    const int q=ease[phase]+(ease[phase+1]-ease[phase])*(int)f/CC_SWITCH_MS;
    int p=m->from+((m->target?CC_SWITCH_ONE:0)-m->from)*q/CC_SWITCH_ONE;
    unsigned squash=0;
    if(p<0){squash=(unsigned)-p;p=0;}else if(p>CC_SWITCH_ONE){squash=(unsigned)(p-CC_SWITCH_ONE);p=CC_SWITCH_ONE;}
    return (CcSwitchPose){p,squash};
}
static inline CcSwitchPose cc_switch_update(CcSwitchMotion *m,bool on,bool reduce,uint64_t now){
    if(!m->ready||reduce||now<m->seen||now-m->seen>400){
        *m=(CcSwitchMotion){.started=now,.seen=now,.from=on?CC_SWITCH_ONE:0,.ready=true,.target=on};
        return (CcSwitchPose){on?CC_SWITCH_ONE:0,0};
    }
    CcSwitchPose p=cc_switch_pose(m,now);
    if(m->target!=on){
        m->from=p.progress;m->target=on;m->started=now;m->moving=true;
        p=(CcSwitchPose){m->from,0};
    }else if(m->moving&&now>=m->started+CC_SWITCH_MS)m->moving=false;
    m->seen=now;
    return p;
}
static inline bool cc_switch_due(const CcSwitchMotion *m,uint64_t now){
    /* A terminal paint is required even if a frame was delayed. Hidden
       rows and abandoned settings never keep the idle display repainting. */
    return m->ready&&m->moving&&now>=m->seen&&now-m->seen<=400u;
}
static inline int cc_switch_thumb_travel(CcSwitchPose p,int span){return (span*p.progress+CC_SWITCH_ONE/2)/CC_SWITCH_ONE;}
