#pragma once
#include <stdint.h>
#include <stdbool.h>
#include <string.h>
#include "input_preferences.h"

enum { CC_PRESS_KEYS=PAD_STYLUS+1, CC_PRESS_IN_MS=76, CC_PRESS_OUT_MS=112 };
#define CC_PAD_BIT(key) (1u<<(unsigned)(key))
typedef struct {
    uint8_t value[CC_PRESS_KEYS],from[CC_PRESS_KEYS];
    uint64_t since[CC_PRESS_KEYS];
    uint32_t target;
    int source;
    bool initialized;
} CcPadPressure;
static inline unsigned cc_press_sample(unsigned from,bool target,uint64_t age){
    const unsigned duration=target?CC_PRESS_IN_MS:CC_PRESS_OUT_MS;
    if(age>=duration)return target?255u:0;
    unsigned q=(unsigned)(age*255u/duration);
    unsigned smooth=q*q*(765u-2u*q)/(255u*255u);
    return target?from+(255u-from)*smooth/255u:from*(255u-smooth)/255u;
}
/* Retarget from the actual sampled pressure. Controller switches cannot
 * inherit another device's held buttons, even if the logical alias matches. */
static inline bool cc_pad_pressure(CcPadPressure *p,int source,uint32_t held,uint64_t now,bool reduced,uint8_t out[CC_PRESS_KEYS]){
    bool changed=false;
    if(!p->initialized||p->source!=source){
        memset(p,0,sizeof(*p));p->initialized=true;p->source=source;
    }
    if(source<0)held=0;
    for(unsigned k=1;k<CC_PRESS_KEYS;++k){
        const uint32_t bit=1u<<k;const bool old=(p->target&bit)!=0,on=(held&bit)!=0;
        uint64_t age=now>=p->since[k]?now-p->since[k]:0;
        unsigned sampled=cc_press_sample(p->from[k],old,age);
        if(old!=on){p->from[k]=(uint8_t)sampled;p->since[k]=now;}
        unsigned next=reduced?(on?255u:0):old==on?sampled:p->from[k];
        p->value[k]=(uint8_t)next;
        if(out[k]!=next){out[k]=(uint8_t)next;changed=true;}
    }
    p->target=held;
    return changed;
}
/* The compact notch always belongs to the physical minus key. C substitutes
 * physical 2 in the workspace, but retains the real detail/repeat shoulder
 * while the notch (including its simulation) or Rest owns the controls. */
static inline bool cc_nunchuk_c_alias(bool resting,bool queue_open,unsigned preview_level){
    return !resting&&!queue_open&&!preview_level;
}
typedef enum {CC_NC_NONE,CC_NC_NOTCH,CC_NC_ALT1,CC_NC_ALT2,CC_NC_DETAIL,CC_NC_RAIL} CcNunchukAction;
static inline CcNunchukAction cc_nunchuk_shortcut(bool cup_plus,bool cup_minus,bool cup_held,bool cup_released,
    bool c_tap,bool z_tap,bool extension_held,bool extension_released,bool capture,bool c_alias){
    /* A release of the minus key must never simultaneously emit a Y action,
     * even if both controllers' shortcut release packets arrive together. */
    if(cup_minus&&!extension_held&&!extension_released)return CC_NC_NOTCH;
    if(!cup_held&&!extension_held&&!capture&&!cup_released){
        if(c_tap)return c_alias?CC_NC_ALT2:CC_NC_DETAIL;
        if(z_tap)return CC_NC_RAIL;
    }
    return cup_plus&&!extension_held&&!extension_released?CC_NC_ALT1:CC_NC_NONE;
}
/* Preferred near-thumb + and C replace physical 1/2 labels with Nunchuk.
 * Physical minus never changes; the original 1/2 remain fallback presses.
 * The same context gate drives the actual dispatcher and the displayed key. */
static inline PadButton cc_remote_hint(PadButton semantic,bool nunchuk,bool c_alias){
    if(nunchuk){
        if(semantic==PAD_X)return PAD_PLUS;
        if(semantic==PAD_Y&&c_alias)return PAD_ZR; /* real Nunchuk C */
    }
    return semantic;
}
static inline PadButton cc_remote_live_hint(const uint8_t *press,PadButton semantic,bool nunchuk,bool c_alias){
    PadButton preferred=cc_remote_hint(semantic,nunchuk,c_alias);
    /* Actual fallback 1/2 can act too: show the physically held button
       instead of falsely depressing a preferred +/C that was never held. */
    if(press&&preferred!=semantic&&(semantic==PAD_X||semantic==PAD_Y)&&press[semantic]&&!press[preferred])return semantic;
    return preferred;
}
