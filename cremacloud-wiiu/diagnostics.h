#pragma once
#include "controller_status.h"
#include "control_press.h"
#include <stdio.h>

enum { CC_DIAG_KEYS,CC_DIAG_VIBRATE,CC_DIAG_NETWORK,CC_DIAG_DRIVE,CC_DIAG_ACTIONS };
typedef struct {
    CcBattery battery;
    uint32_t buttons;
    bool live, nunchuk;
} CcDiagPad;
typedef struct {
    unsigned interval_ms, frames, max_us, slow_frames;
} CcDiagPerformance;
typedef struct {
    CcDiagPad pads[5];
    CcDiagPerformance perf;
    bool capture,speed_return;
    unsigned drive_result;
    uint64_t escape_since;
} CcDiagnostics;
static inline bool cc_diag_fresh(uint64_t seen,uint64_t now,unsigned limit){
    return seen && now>=seen && now-seen<=limit;
}
static inline CcDiagPad cc_diag_pad(CcBattery b,uint64_t seen,uint64_t now,uint32_t held,bool nunchuk){
    if(!cc_diag_fresh(seen,now,2500))return (CcDiagPad){0};
    return (CcDiagPad){.battery=b,.buttons=cc_diag_fresh(seen,now,250)?held:0,.live=true,.nunchuk=nunchuk};
}
static inline void cc_diag_buttons(char *out,size_t cap,CcDiagPad p){
    static const char *regular[]={"","A","B","X","Y","L","R","ZL","ZR","L3","R3","+","-","<",">","^","v","HOME","Touch"};
    static const char *remote[]={"","A","B","1","2","","","Z","C","","","+","-","<",">","^","v","HOME",""};
    if(!out||!cap)return;
    out[0]=0;size_t used=0;
    for(unsigned k=1;k<=PAD_STYLUS;++k)if(p.buttons&CC_PAD_BIT(k)){
        const char *name=p.battery.kind==CC_PAD_REMOTE?remote[k]:regular[k];
        if(!*name)continue;
        int n=snprintf(out+used,cap-used,"%s%s",used?" ":"",name);
        if(n<0||(size_t)n>=cap-used)break;
        used+=(size_t)n;
    }
}
