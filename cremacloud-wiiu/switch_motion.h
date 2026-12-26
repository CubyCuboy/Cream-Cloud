#pragma once
#include <stdint.h>
#include <stdbool.h>
/* Leading edge travels first, then the delayed trailing edge catches up.
 * All motion is relative to the two physical end stops. A visible stretch
 * (not a barely perceptible 1 px squash) is bounded within the track. */
enum { CC_SWITCH_MS=320, CC_SWITCH_LEAD_MS=215, CC_SWITCH_DELAY_MS=70, CC_SWITCH_ONE=1024, CC_SWITCH_MUSIC_FIRST=12,CC_SWITCH_PACKAGE_SCROLL=17,CC_SWITCH_SENSOR=18,CC_SWITCH_PERFORMANCE=19,CC_SWITCH_COUNT=28 };
typedef struct { uint64_t started,seen; int from,left_from,right_from; bool ready,target,moving; } CcSwitchMotion;
typedef struct { int progress; unsigned squash; int left,right; } CcSwitchPose;
static inline CcSwitchPose cc_switch_rest(bool on){int p=on?CC_SWITCH_ONE:0;return(CcSwitchPose){p,0,p,p};}
/* Smooth cubic on fixed units; elapsed never overflows. */
static inline int cc_switch_ease(unsigned elapsed,unsigned duration){
    if(elapsed>=duration)return CC_SWITCH_ONE;
    const int t=(int)(elapsed*CC_SWITCH_ONE/duration);
    return (int)((int64_t)t*t*(3*CC_SWITCH_ONE-2*t)/(CC_SWITCH_ONE*CC_SWITCH_ONE));
}
static inline int cc_switch_mix(int a,int b,int q){return a+(b-a)*q/CC_SWITCH_ONE;}
static inline CcSwitchPose cc_switch_pose(const CcSwitchMotion *m,uint64_t now){
    if(!m->ready||!m->moving||now>=m->started+CC_SWITCH_MS)
        return cc_switch_rest(m->target);
    unsigned dt=now>m->started?(unsigned)(now-m->started):0;
    const int destination=m->target?CC_SWITCH_ONE:0;
    const int lead=cc_switch_ease(dt,CC_SWITCH_LEAD_MS);
    const int tail=cc_switch_ease(dt>CC_SWITCH_DELAY_MS?dt-CC_SWITCH_DELAY_MS:0,CC_SWITCH_MS-CC_SWITCH_DELAY_MS);
    int left=cc_switch_mix(m->left_from,destination,m->target?tail:lead);
    int right=cc_switch_mix(m->right_from,destination,m->target?lead:tail);
    /* A retargeted stretched shape must stay physically ordered even if
       the user reverses direction half way through a gesture. */
    if(left>right){int center=(left+right)/2;left=right=center;}
    const int progress=cc_switch_mix(m->from,destination,cc_switch_ease(dt,CC_SWITCH_MS));
    return (CcSwitchPose){progress,0,left,right};
}
static inline CcSwitchPose cc_switch_update(CcSwitchMotion *m,bool on,bool reduce,uint64_t now){
    /* Last presented state survives arbitrary idle time in this scene.
       The former 400ms expiry snapped almost every real toggle after
       the user paused to read a setting. */
    if(!m->ready||reduce||now<m->seen){
        CcSwitchPose p=cc_switch_rest(on);
        *m=(CcSwitchMotion){.started=now,.seen=now,.from=p.progress,.left_from=p.left,.right_from=p.right,.ready=true,.target=on};
        return p;
    }
    CcSwitchPose p=cc_switch_pose(m,now);
    if(m->target!=on){
        m->from=p.progress;m->left_from=p.left;m->right_from=p.right;
        m->target=on;m->started=now;m->moving=true;
    }else if(m->moving&&now>=m->started+CC_SWITCH_MS)m->moving=false;
    m->seen=now;
    return p;
}
static inline bool cc_switch_due(const CcSwitchMotion *m,uint64_t now){
    /* Terminal draw must settle the exact state. The scene scheduler excludes hidden controls,
       so even a stall longer than the animation must settle the visible thumb. */
    return m->ready&&m->moving&&now>=m->started;
}
static inline int cc_switch_thumb_travel(CcSwitchPose p,int span){return (span*p.progress+CC_SWITCH_ONE/2)/CC_SWITCH_ONE;}
static inline int cc_switch_edge_travel(int p,int span){return (span*p+CC_SWITCH_ONE/2)/CC_SWITCH_ONE;}
