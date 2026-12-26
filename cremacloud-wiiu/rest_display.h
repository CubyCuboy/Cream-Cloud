#pragma once
#include <stdbool.h>
#include <stdint.h>

/* Firmware power state stays in main.c; this clock only drives the local eyelids.
 * The last close frame must be presented before the firmware sleeps the panel. */
typedef enum { REST_DISPLAY_LIVE, REST_DISPLAY_CLOSING, REST_DISPLAY_ASLEEP, REST_DISPLAY_OPENING } RestDisplayPhase;
typedef struct {
    RestDisplayPhase phase;
    uint64_t changed_ms;
    unsigned from;
    bool final_frame;
    uint64_t blocked_plus_started_ms, wake_hint_until_ms;
    bool blocked_plus_held, blocked_plus_shown;
} RestDisplay;

enum { REST_DISPLAY_CLOSE_MS=260, REST_DISPLAY_OPEN_MS=230, REST_DISPLAY_MAX_WAIT_MS=1800 };
static inline unsigned rest_display_coverage(const RestDisplay *display,uint64_t now_ms)
{
    static const unsigned ease[]={0,3,11,24,40,59,81,104,128,151,174,196,215,231,244,252,255};
    if(display->phase==REST_DISPLAY_ASLEEP)return 255;
    if(display->phase==REST_DISPLAY_LIVE)return 0;
    const uint64_t elapsed=now_ms>=display->changed_ms?now_ms-display->changed_ms:0;
    const unsigned duration=display->phase==REST_DISPLAY_CLOSING?REST_DISPLAY_CLOSE_MS:REST_DISPLAY_OPEN_MS;
    unsigned value;
    if(elapsed>=duration)value=255;
    else {
        const unsigned scaled=(unsigned)elapsed*16;
        const unsigned at=scaled/duration;
        value=ease[at]+(ease[at+1]-ease[at])*(scaled%duration)/duration;
    }
    return display->phase==REST_DISPLAY_CLOSING?value:(255-value)*display->from/255;
}
static inline void rest_display_close(RestDisplay *display,uint64_t now_ms)
{
    *display=(RestDisplay){.phase=REST_DISPLAY_CLOSING,.changed_ms=now_ms};
}
static inline void rest_display_open(RestDisplay *display,uint64_t now_ms)
{
    const unsigned cover=rest_display_coverage(display,now_ms);
    *display=(RestDisplay){.phase=REST_DISPLAY_OPENING,.changed_ms=now_ms,.from=cover};
}
static inline void rest_display_presented(RestDisplay *display,uint64_t drawn_ms)
{
    if(display->phase==REST_DISPLAY_CLOSING && rest_display_coverage(display,drawn_ms)==255)
        display->final_frame=true;
}
static inline bool rest_display_can_sleep(const RestDisplay *display,bool input_released)
{
    return display->phase==REST_DISPLAY_CLOSING && display->final_frame && input_released;
}

typedef enum { REST_POWER_NONE, REST_POWER_SLEEP, REST_POWER_WAKE } RestPowerAction;
static inline RestPowerAction rest_power_action(const RestDisplay *display,bool resting,bool overlay,
                                                 bool gamepad_chord,bool gamepad_lcd_touch)
{
    if(!resting)return REST_POWER_NONE;
    if(display->phase==REST_DISPLAY_ASLEEP || display->phase==REST_DISPLAY_CLOSING)
        return gamepad_chord?REST_POWER_WAKE:REST_POWER_NONE;
    if(display->phase==REST_DISPLAY_LIVE && !overlay && (gamepad_chord || gamepad_lcd_touch))return REST_POWER_SLEEP;
    return REST_POWER_NONE;
}

enum { REST_WAKE_HOLD_HINT_MS=450, REST_WAKE_HINT_DURATION_MS=2700 };
static inline bool rest_display_update_wake_hint(RestDisplay *display,bool resting,bool plus_held,uint64_t now)
{
    bool changed=false;
    if(display->wake_hint_until_ms && (now>=display->wake_hint_until_ms ||
       !resting || display->phase!=REST_DISPLAY_ASLEEP)) {
        display->wake_hint_until_ms=0;
        changed=true;
    }
    if(!resting || display->phase!=REST_DISPLAY_ASLEEP || !plus_held) {
        display->blocked_plus_held=display->blocked_plus_shown=false;
        return changed;
    }
    if(!display->blocked_plus_held) {
        display->blocked_plus_held=true;
        display->blocked_plus_started_ms=now;
    }
    if(!display->blocked_plus_shown && now-display->blocked_plus_started_ms>=REST_WAKE_HOLD_HINT_MS) {
        display->blocked_plus_shown=true;
        display->wake_hint_until_ms=now+REST_WAKE_HINT_DURATION_MS;
        return true;
    }
    return changed;
}

/* Both physical stick clicks, not the media shoulders/Y. Preserve the latch
 * through a missed sample and re-arm only after a real release. */
static inline bool rest_lcd_chord_edge(bool sample,bool left,bool right,bool *latched)
{
    if(!sample)return false;
    const bool both=left&&right;const bool edge=both&&!*latched;
    *latched=both;return edge;
}
