#pragma once
#include <stdint.h>
#include <stdbool.h>
#include "update.h"

/* Only actually reached stages are shown. A failed stage is reported by
 * the worker itself even if it changed phases between two screen frames. */
enum { UPDATE_STAGE_COUNT=4, UPDATE_STAGE_MS=320, UPDATE_PULSE_MS=300 };
typedef struct {
    unsigned visible,completed; int active,failed;
} UpdateStageState;
static inline int update_stage_index(UpdatePhase phase){
    switch(phase){
    case UPDATE_CHECKING:return 0;
    case UPDATE_DOWNLOADING:return 1;
    case UPDATE_VERIFYING:return 2;
    case UPDATE_INSTALLING:return 3;
    default:return -1;
    }
}
static inline UpdateStageState update_stage_state(UpdatePhase phase,UpdatePhase failed_phase){
    UpdateStageState v={1,0,-1,-1};
    int step=update_stage_index(phase);
    if(step>=0){v.visible=(unsigned)step+1;v.completed=(unsigned)step;v.active=step;}
    else if(phase==UPDATE_CURRENT||phase==UPDATE_AVAILABLE)v.completed=1;
    else if(phase==UPDATE_READY)v.visible=v.completed=4;
    else if(phase==UPDATE_ERROR){
        int bad=update_stage_index(failed_phase);if(bad<0)bad=0;
        v.visible=(unsigned)bad+1;v.completed=(unsigned)bad;v.failed=bad;
    }
    return v;
}
static inline int update_stage_center(unsigned count,unsigned i){
    return 427+((int)(2*i)-(int)(count-1))*205/2;
}
static inline unsigned update_ease(unsigned t,unsigned duration){
    if(t>=duration)return 1000;
    const uint64_t p=(uint64_t)t*1000/duration;
    return (unsigned)(p*p*(3000-2*p)/1000000);
}
static inline unsigned update_pulse(unsigned t,unsigned duration){
    if(t>=duration)return 0;
    unsigned q=t*2000/duration;
    if(q>1000)q=2000-q;
    return q;
}
typedef struct {
    UpdateStageState stage; UpdatePhase phase,failed_phase;
    uint64_t started;
    int from_x[UPDATE_STAGE_COUNT];
    unsigned from_visible;
    bool initialized,changed,settled;
} UpdateStageMotion;
typedef struct {int x;unsigned scale,label,connector;} UpdateStageNode;
static inline unsigned update_stage_age(const UpdateStageMotion *m,uint64_t now){
    const uint64_t elapsed=now>=m->started?now-m->started:0;
    return elapsed>UPDATE_STAGE_MS?UPDATE_STAGE_MS:(unsigned)elapsed;
}
static inline UpdateStageNode update_stage_node(const UpdateStageMotion *m,unsigned i,uint64_t now,bool reduced){
    const unsigned age=reduced||m->settled?UPDATE_STAGE_MS:update_stage_age(m,now);
    const unsigned ease=update_ease(age,UPDATE_STAGE_MS);
    const int dest=update_stage_center(m->stage.visible,i);
    const bool fresh=i>=m->from_visible;
    const int from=m->from_x[i];
    unsigned scale=100,label=1000;
    if(fresh && age<UPDATE_STAGE_MS){
        scale=65+35*ease/1000+14*update_pulse(age,UPDATE_STAGE_MS)/1000;
        label=i==0?1000:age>=160?update_ease(age-160,160):0;
    }else if(i+1==m->stage.completed || (int)i==m->stage.active || (int)i==m->stage.failed)
        scale=100+22*update_pulse(age,UPDATE_STAGE_MS)/1000;
    return (UpdateStageNode){from+(dest-from)*(int)ease/1000,scale,label,
        fresh?ease:1000};
}
static inline bool update_stage_sync(UpdateStageMotion *m,UpdatePhase phase,UpdatePhase failed,uint64_t now,bool reduced){
    if(m->initialized&&m->phase==phase&&m->failed_phase==failed){
        if(reduced)m->settled=true;
        return false;
    }
    UpdateStageState next=update_stage_state(phase,failed);
    int old[UPDATE_STAGE_COUNT]={0};
    unsigned prior=m->initialized?m->stage.visible:0;
    for(unsigned i=0;i<prior;++i)old[i]=update_stage_node(m,i,now,reduced).x;
    /* Do not invent intermediate work if the worker advanced quickly.
       Completed states that were missed appear together, at actual status. */
    m->stage=next;m->phase=phase;m->failed_phase=failed;m->started=now;
    m->initialized=true;m->changed=!reduced;m->settled=reduced||phase==UPDATE_IDLE;
    m->from_visible=prior>next.visible?next.visible:prior;
    for(unsigned i=0;i<UPDATE_STAGE_COUNT;++i)
        m->from_x[i]=i<m->from_visible?old[i]:update_stage_center(next.visible,i)+(prior?12:0);
    return true;
}
static inline bool update_stage_due(const UpdateStageMotion *m,bool reduced){
    return m->initialized&&!reduced&&(!m->settled||m->phase==UPDATE_CHECKING);
}
static inline void update_stage_presented(UpdateStageMotion *m,uint64_t now,bool reduced){
    if(reduced){m->settled=true;m->changed=false;return;}
    if(m->changed){m->started=now;m->changed=false;}
    else if(update_stage_age(m,now)>=UPDATE_STAGE_MS)m->settled=true;
}
/* Activity, not a progress indicator: a small orbit continues for as long
 * as CHECKING is real, then leaves the terminal stage pulse to the result.
 * Interpolate 24 fixed samples to avoid trig or allocation on every frame. */
typedef struct {int x,y;unsigned diameter,intensity;} UpdateCheckDot;
static inline UpdateCheckDot update_check_dot(uint64_t elapsed,unsigned i){
    static const int8_t xs[24]={23,22,20,16,11,6,0,-6,-11,-16,-20,-22,-23,-22,-20,-16,-11,-6,0,6,11,16,20,22};
    static const int8_t ys[24]={0,6,11,16,20,22,23,22,20,16,11,6,0,-6,-11,-16,-20,-22,-23,-22,-20,-16,-11,-6};
    const unsigned phase=((unsigned)(elapsed%1200u)+1200u-(i%6)*50u)%1200u;
    const unsigned a=phase/50u,b=(a+1u)%24u,t=phase%50u;
    return (UpdateCheckDot){xs[a]+(xs[b]-xs[a])*(int)t/50,
        ys[a]+(ys[b]-ys[a])*(int)t/50,i<2?6u:4u,240u-(i%6)*33u};
}
/* Shared geometry for paint and pointer: single card width 806, split
 * endpoints exactly 397/397 separated by 12. The right card grows in from
 * the outside edge; reversing mid-flight starts from the displayed width. */
enum { UPDATE_NOTES_MS=240, UPDATE_NOTES_GAP=12, UPDATE_NOTES_H=74, UPDATE_NOTES_W=806 };
typedef struct {unsigned left,right,gap;} UpdateNotesWidths;
static inline UpdateNotesWidths update_notes_widths(unsigned split){
    if(split>1000u)split=1000u;
    const unsigned right=(UPDATE_NOTES_W-UPDATE_NOTES_GAP)/2u*split/1000u;
    const unsigned gap=UPDATE_NOTES_GAP*split/1000u;
    return (UpdateNotesWidths){UPDATE_NOTES_W-right-gap,right,gap};
}
typedef struct {
    uint64_t started;unsigned from,to,painted;
    bool initialized,changed,settled;
} UpdateNotesMotion;
static inline unsigned update_notes_age(const UpdateNotesMotion *m,uint64_t now){
    const uint64_t dt=now>=m->started?now-m->started:0;
    return dt>=UPDATE_NOTES_MS?UPDATE_NOTES_MS:(unsigned)dt;
}
static inline unsigned update_notes_split(const UpdateNotesMotion *m,uint64_t now,bool reduce){
    if(reduce||m->settled)return m->to;
    return (unsigned)((int)m->from+((int)m->to-(int)m->from)*(int)update_ease(update_notes_age(m,now),UPDATE_NOTES_MS)/1000);
}
static inline bool update_notes_sync(UpdateNotesMotion *m,bool selected,uint64_t now,bool reduce){
    const unsigned goal=selected?1000u:0u;
    if(m->initialized&&m->to==goal){
        if(reduce){m->settled=true;m->from=m->painted=goal;}
        return false;
    }
    const unsigned from=m->initialized?m->painted:0u;
    *m=(UpdateNotesMotion){.started=now,.from=from,.to=goal,.painted=reduce?goal:from,
        .initialized=true,.changed=!reduce&&from!=goal,.settled=reduce||from==goal};
    return true;
}
static inline bool update_notes_due(const UpdateNotesMotion *m,bool reduce){
    return m->initialized&&!reduce&&!m->settled;
}
static inline void update_notes_presented(UpdateNotesMotion *m,uint64_t now,uint64_t sample,bool reduce){
    if(!m->initialized)return;
    if(reduce){m->settled=true;m->changed=false;m->painted=m->to;return;}
    if(m->changed){m->started=now;m->changed=false;}
    else if(update_notes_age(m,sample)>=UPDATE_NOTES_MS){m->settled=true;m->painted=m->to;}
}
typedef struct {uint64_t started;bool active,settled,fresh;} UpdateDiscoveryMotion;
static inline void update_discovery_sync(UpdateDiscoveryMotion *m,bool visible,uint64_t now,bool reduced){
    if(!visible){*m=(UpdateDiscoveryMotion){0};return;}
    if(!m->active){*m=(UpdateDiscoveryMotion){.started=now,.active=true,.settled=reduced,.fresh=!reduced};}
    if(reduced)m->settled=true;
}
static inline unsigned update_discovery_age(const UpdateDiscoveryMotion *m,uint64_t now){
    const uint64_t elapsed=now>=m->started?now-m->started:0;
    return m->settled||elapsed>=UPDATE_PULSE_MS?UPDATE_PULSE_MS:(unsigned)elapsed;
}
static inline void update_discovery_presented(UpdateDiscoveryMotion *m,uint64_t now,bool reduced){
    if(reduced){m->settled=true;m->fresh=false;}
    else if(m->fresh){m->started=now;m->fresh=false;}
    else if(update_discovery_age(m,now)>=UPDATE_PULSE_MS)m->settled=true;
}
