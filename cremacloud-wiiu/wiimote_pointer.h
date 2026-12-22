#pragma once
#include <stdbool.h>
#include <stdint.h>

enum { WIIMOTE_POINTER_WIDTH=854, WIIMOTE_POINTER_HEIGHT=480,
       WIIMOTE_POINTER_STALE_MS=125, WIIMOTE_OWNER_TIMEOUT_MS=1200 };

typedef struct { bool visible,clicked,held; int x,y; uint64_t pressed_ms; bool grabbing,grab_block; } WiiPointerCursor;
/* A+B owns both until both buttons have been released. In a scrollable
 * viewport defer B (Back) until release, so B-first and A-first both work. */
typedef struct { bool waiting_b,blocked,grabbing; } WiiScrollChord;
static inline bool wiimote_scroll_chord(WiiScrollChord *g,bool point,bool zone,
    bool a,bool b,bool down_a,bool down_b)
{
    if(!point){g->waiting_b=false;g->grabbing=false;}
    if(g->blocked){
        g->grabbing=g->grabbing && point && a && b;
        if(!a&&!b)*g=(WiiScrollChord){0};
        return false;
    }
    if(point && a && b && (down_a||down_b)){
        g->blocked=true;g->grabbing=zone;g->waiting_b=false;return false;
    }
    if(point&&zone&&down_b){g->waiting_b=true;return false;}
    if(g->waiting_b && !b){g->waiting_b=false;return point;}
    return down_b;
}
typedef struct {
    WiiPointerCursor cursor;
    WiiScrollChord grab;
    bool armed,seen;
    uint64_t last_track_ms;
} WiiPointerTrack;

/* Keep a single Remote until it disconnects. Losing the sensor bar does not
 * transfer ownership to another controller. */
typedef struct { int channel; uint64_t last_read_ms; } WiiRemoteOwner;
static inline void wiimote_owner_idle(WiiRemoteOwner *owner,uint64_t now)
{
    if(owner->channel>=0 && now-owner->last_read_ms>=WIIMOTE_OWNER_TIMEOUT_MS)
        owner->channel=-1;
}
static inline bool wiimote_owner_accept(WiiRemoteOwner *owner,int channel,uint64_t now)
{
    if(owner->channel<0)owner->channel=channel;
    if(owner->channel!=channel)return false;
    owner->last_read_ms=now;
    return true;
}
static inline void wiimote_owner_disconnect(WiiRemoteOwner *owner,int channel)
{
    if(owner->channel==channel)owner->channel=-1;
}

static inline bool wiimote_pointer_xy(float norm_x,float norm_y,int *x,int *y)
{
    /* The ordered comparisons reject NaN and infinity as well as off-screen points. */
    if(!(norm_x>=-1.f && norm_x<=1.f && norm_y>=-1.f && norm_y<=1.f))return false;
    *x=(int)((norm_x+1.f)*((WIIMOTE_POINTER_WIDTH-1)/2.f)+0.5f);
    *y=(int)((norm_y+1.f)*((WIIMOTE_POINTER_HEIGHT-1)/2.f)+0.5f);
    return true;
}

static inline void wiimote_pointer_idle(WiiPointerTrack *track,uint64_t now)
{
    track->cursor.clicked=false;
    if(track->seen && now-track->last_track_ms>=WIIMOTE_POINTER_STALE_MS) {
        track->cursor.visible=false;
        track->cursor.grabbing=false;track->grab.waiting_b=false;track->grab.grabbing=false;
        track->cursor.held=false;
        track->cursor.pressed_ms=0;
        track->armed=false;
    }
}

/* Returns true when A is owned by pointer input. A lost IR point cannot
 * activate the old D-pad focus; explicit D-pad navigation can release ownership.
 * A press held during acquisition/re-acquisition cannot dispatch a click. */
static inline bool wiimote_pointer_read(WiiPointerTrack *track,uint64_t now,bool valid,
    float x,float y,bool trigger,bool held)
{
    wiimote_pointer_idle(track,now);
    int px,py;
    if(!valid || !wiimote_pointer_xy(x,y,&px,&py)) {
        track->cursor.visible=false;
        track->cursor.grabbing=false;track->grab.waiting_b=false;track->grab.grabbing=false;
        track->cursor.held=false;
        track->cursor.pressed_ms=0;
        track->armed=false;
        return track->seen;
    }
    const bool accepted=trigger && track->armed;
    const bool held_accepted=held && (accepted || track->cursor.held);
    const uint64_t press=accepted?now:track->cursor.pressed_ms;
    track->cursor=(WiiPointerCursor){.visible=true,.x=px,.y=py,.clicked=accepted,
                                     .held=held_accepted,.pressed_ms=press};
    track->seen=true;
    track->last_track_ms=now;
    if(track->cursor.clicked || held)track->armed=false;
    else if(!trigger)track->armed=true;
    return true;
}
