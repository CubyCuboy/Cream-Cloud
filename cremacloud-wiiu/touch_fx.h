#pragma once
#include <stdbool.h>
#include <stdint.h>

enum { TOUCH_TRAIL_LIMIT=10, TOUCH_WARNING_MS=2000, TOUCH_PULSE_MS=310,
       TOUCH_TRAIL_MS=225, TOUCH_HOLD_MS=320, TOUCH_RELEASE_MS=180 };
typedef struct { int x,y; uint64_t at; } TouchPoint;
typedef struct {
    bool raw,accepted,wait_release,dragged,has_press,release_pulse;
    int start_x,start_y,x,y;
    uint64_t down_at,warning_until,released_at;
    unsigned next,count;
    TouchPoint trail[TOUCH_TRAIL_LIMIT];
} TouchFx;

static inline void touch_fx_suspend(TouchFx *fx)
{
    *fx=(TouchFx){.wait_release=true};
}
static inline unsigned touch_fx_distance(int x,int y)
{
    return (unsigned)(x<0?-x:x)+(unsigned)(y<0?-y:y);
}
static inline void touch_fx_push(TouchFx *fx,int x,int y,uint64_t now)
{
    fx->trail[fx->next]=(TouchPoint){x,y,now};
    fx->next=(fx->next+1)%TOUCH_TRAIL_LIMIT;
    if(fx->count<TOUCH_TRAIL_LIMIT)++fx->count;
}
/* Returns a logical contact. Raw contact remains observable when disabled,
 * but a held press never becomes a tap when touch is re-enabled. */
static inline bool touch_fx_poll(TouchFx *fx,bool enabled,bool down,int x,int y,uint64_t now)
{
    bool start=down && !fx->raw;
    fx->raw=down;
    if(!enabled) {
        fx->accepted=false;
        fx->has_press=false;
        fx->release_pulse=false;
        fx->count=0;
        if(start && !fx->wait_release)fx->warning_until=now+TOUCH_WARNING_MS;
        fx->wait_release=down;
        return false;
    }
    fx->warning_until=0;
    if(!down) {
        if(fx->accepted && !fx->dragged && now-fx->down_at>=TOUCH_HOLD_MS) {
            fx->release_pulse=true;
            fx->released_at=now;
        }
        fx->accepted=false;
        fx->wait_release=false;
        return false;
    }
    if(fx->wait_release)return false;
    if(start) {
        fx->accepted=fx->has_press=true;
        fx->dragged=fx->release_pulse=false;
        fx->down_at=now;
        fx->start_x=x;fx->start_y=y;
        fx->next=fx->count=0;
        touch_fx_push(fx,x,y,now);
    }
    if(!fx->accepted)return false;
    fx->x=x;fx->y=y;
    if(touch_fx_distance(x-fx->start_x,y-fx->start_y)>=10)fx->dragged=true;
    if(fx->dragged && fx->count) {
        const TouchPoint *last=&fx->trail[(fx->next+TOUCH_TRAIL_LIMIT-1)%TOUCH_TRAIL_LIMIT];
        if(now-last->at>=12 && touch_fx_distance(x-last->x,y-last->y)>=5)
            touch_fx_push(fx,x,y,now);
    }
    return true;
}
static inline bool touch_fx_warning(const TouchFx *fx,uint64_t now){return fx->warning_until>now;}
static inline bool touch_fx_visual(const TouchFx *fx,uint64_t now,bool reduce)
{
    if(reduce)return fx->accepted;
    if(fx->release_pulse && now-fx->released_at<TOUCH_RELEASE_MS)return true;
    if(fx->accepted || (fx->has_press && now-fx->down_at<TOUCH_PULSE_MS))return true;
    return fx->dragged && fx->count &&
        now-fx->trail[(fx->next+TOUCH_TRAIL_LIMIT-1)%TOUCH_TRAIL_LIMIT].at<TOUCH_TRAIL_MS;
}

/* Once a stationary touch settles, the cached HUD can stay idle. */
static inline bool touch_fx_animating(const TouchFx *fx,uint64_t now)
{
    if(fx->release_pulse && now-fx->released_at<TOUCH_RELEASE_MS+24)return true;
    if(fx->dragged && fx->count)
        return now-fx->trail[(fx->next+TOUCH_TRAIL_LIMIT-1)%TOUCH_TRAIL_LIMIT].at<TOUCH_TRAIL_MS+24;
    if(fx->accepted)return now-fx->down_at<TOUCH_HOLD_MS+580+24;
    return fx->has_press && now-fx->down_at<TOUCH_PULSE_MS+24;
}
