#pragma once
#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include "input_preferences.h"
#include "controller_status.h"
#include "control_symbols.h"
#include "controller_art.inc"

enum { CC_ART_MAX_PIXELS=CC_ART_GAMEPAD_W*CC_ART_GAMEPAD_H, CC_ART_DRAW_SIDE=64 };
typedef enum { CC_ART_GAMEPAD,CC_ART_REMOTE,CC_ART_NUNCHUK,CC_ART_PRO,CC_ART_PS,CC_ART_XBOX,CC_ART_CLASSIC,CC_ART_NONE } CcControllerArtKind;
typedef struct{unsigned w,h;const uint8_t *runs;size_t size;} CcControllerArt;
#define CC_ART_ENTRY(name,NAME) {CC_ART_##NAME##_W,CC_ART_##NAME##_H,cc_art_##name,sizeof(cc_art_##name)}
static inline CcControllerArt cc_controller_art(CcControllerArtKind kind){
    static const CcControllerArt art[]={CC_ART_ENTRY(gamepad,GAMEPAD),CC_ART_ENTRY(remote,REMOTE),
        CC_ART_ENTRY(nunchuk,NUNCHUK),CC_ART_ENTRY(pro,PRO),CC_ART_ENTRY(ps,PS),CC_ART_ENTRY(xbox,XBOX),CC_ART_ENTRY(classic,CLASSIC)};
    return (unsigned)kind<CC_ART_NONE?art[kind]:(CcControllerArt){0};
}
#undef CC_ART_ENTRY
/* Only the depiction of an actual Pro Controller follows the button alias
 * family. A GamePad, Remote and Classic Controller retain physical identity. */
static inline ControllerStyle cc_controller_button_style(unsigned physical,ControllerStyle preference){
    return physical==CC_PAD_PRO&&(unsigned)preference<CONTROL_STYLE_COUNT?preference:CONTROL_WIIU;
}
static inline CcControllerArtKind cc_controller_depiction(unsigned physical,ControllerStyle style,bool nunchuk){
    switch(physical){
    case CC_PAD_GAMEPAD:return CC_ART_GAMEPAD;
    case CC_PAD_REMOTE:return nunchuk?CC_ART_NUNCHUK:CC_ART_REMOTE;
    case CC_PAD_PRO:return style==CONTROL_PS4?CC_ART_PS:style==CONTROL_XBOX?CC_ART_XBOX:CC_ART_PRO;
    case CC_PAD_CLASSIC:return CC_ART_CLASSIC;
    default:return CC_ART_NONE;
    }
}
static inline bool cc_controller_decode(CcControllerArt art,uint8_t *alpha,size_t cap){
    if(!alpha||!art.runs||!art.w||!art.h||art.w*art.h>cap||art.size%2)return false;
    size_t pos=0,need=(size_t)art.w*art.h;
    for(size_t i=0;i<art.size;i+=2){
        size_t count=art.runs[i];if(!count||count>need-pos)return false;
        memset(alpha+pos,art.runs[i+1],count);pos+=count;
    }
    return pos==need;
}
static inline bool cc_controller_fit(CcControllerArt art,unsigned w,unsigned h,unsigned *out_w,unsigned *out_h){
    if(!art.w||!art.h||!w||!h||!out_w||!out_h)return false;
    if(w>CC_ART_DRAW_SIDE)w=CC_ART_DRAW_SIDE;
    if(h>CC_ART_DRAW_SIDE)h=CC_ART_DRAW_SIDE;
    if(w*art.h<=h*art.w){h=(w*art.h+art.w/2)/art.w;}
    else{w=(h*art.w+art.h/2)/art.h;}
    *out_w=w?w:1;*out_h=h?h:1;
    return true;
}
