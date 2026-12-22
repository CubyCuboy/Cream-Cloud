#pragma once
#include <stdbool.h>
#include <stdint.h>
#include <string.h>

enum { CC_PAD_GAMEPAD,CC_PAD_REMOTE,CC_PAD_PRO,CC_PAD_CLASSIC,CC_PAD_UNKNOWN };
typedef struct { unsigned kind, level, max; bool valid, charging; } CcBattery;
static inline CcBattery cc_gamepad_battery(unsigned raw)
{
    /* VPAD: 0 charging, 1 critical through 6 full, other values unknown. */
    return (CcBattery){CC_PAD_GAMEPAD,raw>=1 && raw<=6?raw:0,6,raw<=6,raw==0};
}
static inline CcBattery cc_external_battery(unsigned kind,unsigned raw,bool charging)
{
    /* WPADGetBatteryLevel is explicitly 0..4. Pro charging is reported by KPAD. */
    return (CcBattery){kind,raw<=4?raw:0,4,raw<=4,charging};
}
typedef struct {
    uint8_t pattern[15];
    unsigned bits;
    uint64_t began;
    bool enabled;
} CcRumble;
static inline unsigned cc_scale_motor(const uint8_t *pattern,unsigned bits,unsigned strength,uint8_t out[15])
{
    memset(out,0,15);
    if(bits>120)bits=120;
    if(strength>100)strength=100;
    unsigned duty=50, active=0;
    for(unsigned i=0;i<bits;i++){
        const uint8_t mask=0x80u>>(i%8);
        if(pattern[i/8]&mask){
            duty+=strength;
            if(duty>=100){out[i/8]|=mask;duty-=100;++active;}
        }
    }
    return active;
}
static inline bool cc_rumble_state(CcRumble *r,uint64_t now)
{
    if(!r->enabled || now<r->began)return false;
    const uint64_t tick=(now-r->began)/16;
    if(tick>=r->bits){r->enabled=false;return false;}
    return (r->pattern[tick/8]&(0x80u>>(tick%8)))!=0;
}
