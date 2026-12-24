#pragma once
#include <stdbool.h>
#include <stdint.h>

/* The drawer uses its own physical chord capture. A menu may take longer to
 * paint than a stationary IR sample takes to expire; a single lost point or
 * stale hold bit must not be treated as the user releasing A+B. The ordinary
 * scroll/tap recognizer intentionally retains its existing tighter policy. */
enum { WII_DRAWER_LOSS_MS=360, WII_DRAWER_HOLD_GRACE_MS=90 };
typedef struct {
    bool candidate,active,blocked,began,released,cancelled,uncertain;
    unsigned prior;
    int anchor_x,anchor_y,x,y;
    uint64_t last_point,last_packet,uncertain_since;
} WiiDrawerChord;
typedef struct {
    bool began,down,released,cancelled,consumed;
    int anchor_x,anchor_y,x,y;
} WiiDrawerContact;

static inline bool wii_drawer_elapsed(uint64_t now,uint64_t then,unsigned limit)
{
    return now>=then && now-then>=limit;
}
static inline void wii_drawer_finish(WiiDrawerChord *g,bool lost)
{
    g->candidate=g->active=g->uncertain=false;
    g->blocked=true;g->cancelled=lost;g->released=!lost;
}
static inline void wii_drawer_frame(WiiDrawerChord *g,uint64_t now)
{
    g->began=g->released=g->cancelled=false;
    if(g->active && (wii_drawer_elapsed(now,g->last_point,WII_DRAWER_LOSS_MS) ||
                     wii_drawer_elapsed(now,g->last_packet,WII_DRAWER_LOSS_MS)))
        wii_drawer_finish(g,true); /* prolonged IR loss: restore the starting endpoint */
    if(g->candidate && wii_drawer_elapsed(now,g->last_point,WII_DRAWER_LOSS_MS))
        g->candidate=false;
}
/* Call once for a valid controller packet, even when the sensor point is
 * missing. Button releases win over contradictory hold/trigger bits. */
static inline void wii_drawer_sample(WiiDrawerChord *g,uint64_t now,bool point,bool tab,int x,int y,
    bool a,bool b,bool down_a,bool down_b,bool release_a,bool release_b)
{
    unsigned held=(!release_a&&(a||down_a)?1u:0u)|(!release_b&&(b||down_b)?2u:0u);
    const bool release=release_a||release_b;
    g->last_packet=now;
    if(g->active){
        if(point)g->last_point=now;
        if(point&&(held==3||release)){g->x=x;g->y=y;}
        if(release)wii_drawer_finish(g,false);
        else if(held==3)g->uncertain=false;
        else if(!g->uncertain){g->uncertain=true;g->uncertain_since=now;}
        else if(wii_drawer_elapsed(now,g->uncertain_since,WII_DRAWER_HOLD_GRACE_MS))
            wii_drawer_finish(g,false); /* also recover a missed release edge */
    }else if(!g->blocked){
        if(!held || release)g->candidate=false;
        if(!g->prior && held && point && tab && (down_a||down_b)){
            g->candidate=true;g->anchor_x=g->x=x;g->anchor_y=g->y=y;
        }
        if(g->candidate && point){
            g->last_point=now;
            if(held==3&&!release){
                g->candidate=false;g->active=g->blocked=g->began=true;
                g->uncertain=false;g->x=x;g->y=y;
            }
        }
    }
    if(g->blocked&&!g->active&&!held)g->blocked=false;
    g->prior=held;
}
static inline WiiDrawerContact wii_drawer_contact(const WiiDrawerChord *g)
{
    return (WiiDrawerContact){.began=g->began,.down=g->active,.released=g->released,
        .cancelled=g->cancelled,.consumed=g->blocked||g->active||g->released||g->cancelled,
        .anchor_x=g->anchor_x,.anchor_y=g->anchor_y,.x=g->x,.y=g->y};
}
