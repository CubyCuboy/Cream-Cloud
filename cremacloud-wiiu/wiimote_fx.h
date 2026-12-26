#pragma once
#include <stdbool.h>
#include <stdint.h>
#include "wiimote_pointer.h"

enum { WII_FX_TRAIL=8, WII_FX_TRAIL_MS=220, WII_FX_CLICK_MS=290,
       WII_FX_HOLD_MS=350, WII_FX_HOLD_FILL_MS=600, WII_FX_RELEASE_MS=200 };
typedef struct { int x,y; uint64_t at; bool grip,down; } WiiFxPoint;
typedef struct {
    WiiFxPoint points[WII_FX_TRAIL];
    unsigned count,next;
    bool visible,held,have_press,have_release;
    int press_x,press_y;
    uint64_t pressed_at,released_at,input_press_at;
} WiiPointerFx;
static inline unsigned wii_fx_distance(int ax,int ay,int bx,int by)
{
    int dx=ax-bx,dy=ay-by;
    return (unsigned)((dx<0?-dx:dx)+(dy<0?-dy:dy));
}
static inline void wii_fx_push(WiiPointerFx *fx,WiiPointerCursor c,uint64_t now)
{
    fx->points[fx->next]=(WiiFxPoint){c.x,c.y,now,c.grabbing,c.held||c.grabbing};
    fx->next=(fx->next+1)%WII_FX_TRAIL;
    if(fx->count<WII_FX_TRAIL)++fx->count;
}
static inline void wii_fx_update(WiiPointerFx *fx,WiiPointerCursor cursor,uint64_t now)
{
    if(!cursor.visible){*fx=(WiiPointerFx){0};return;}
    if(!fx->visible) {
        *fx=(WiiPointerFx){.visible=true};
        wii_fx_push(fx,cursor,now);
    } else if(fx->count) {
        const WiiFxPoint *tip=&fx->points[(fx->next+WII_FX_TRAIL-1)%WII_FX_TRAIL];
        const unsigned delta=wii_fx_distance(tip->x,tip->y,cursor.x,cursor.y);
        if(delta>165 || now-tip->at>=WII_FX_TRAIL_MS) {
            fx->count=fx->next=0;
            wii_fx_push(fx,cursor,now);
        } else if(tip->grip!=cursor.grabbing || (delta>=4 && now-tip->at>=14))wii_fx_push(fx,cursor,now);
    }
    /* Input stores the last accepted press timestamp, so a click survives redraw throttling. */
    const bool down=cursor.held || cursor.grabbing;
    const bool input_press=cursor.pressed_ms && cursor.pressed_ms!=fx->input_press_at;
    /* A+B suppresses action clicks/holds in the dispatcher. A grip still
       owns a visual press, including a B-first grab with no new action stamp.
       Never synthesize an action or reset an A hold on a change of pose. */
    if(input_press || (cursor.grabbing && !fx->held)) {
        fx->have_press=true;
        fx->pressed_at=input_press?cursor.pressed_ms:now;
        fx->input_press_at=cursor.pressed_ms;
        fx->press_x=cursor.x;fx->press_y=cursor.y;
        fx->have_release=false;
    }
    if(fx->held && !down && fx->have_press && now-fx->pressed_at>=WII_FX_HOLD_MS) {
        fx->have_release=true;fx->released_at=now;
    }
    fx->held=down;
}
static inline bool wii_fx_animating(const WiiPointerFx *fx,uint64_t now)
{
    if(!fx->visible)return false;
    if(fx->count>1 && now-fx->points[(fx->next+WII_FX_TRAIL-1)%WII_FX_TRAIL].at<WII_FX_TRAIL_MS)return true;
    if(fx->have_press && now-fx->pressed_at<WII_FX_CLICK_MS)return true;
    if(fx->held && fx->have_press && now-fx->pressed_at<WII_FX_HOLD_MS+WII_FX_HOLD_FILL_MS)return true;
    return fx->have_release && now-fx->released_at<WII_FX_RELEASE_MS;
}
static inline unsigned wii_fx_scale(const WiiPointerFx *fx,uint64_t now,bool reduce)
{
    if(reduce || !fx->have_press)return 100;
    if(fx->held)return 89;
    const uint64_t age=now-fx->pressed_at;
    if(age<70)return 92;
    if(age<180)return 100+(unsigned)((180-age)*8/110);
    return 100;
}
