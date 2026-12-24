#pragma once
#include <stdint.h>
#include <stdbool.h>
#include "music_customization.h"
enum {CC_MUSIC_INPUT_BUTTON,CC_MUSIC_INPUT_POINTER,CC_MUSIC_INPUT_TOUCH,CC_MUSIC_INPUT_TRAIL};
static inline unsigned cc_music_input_strength(const CcMusicPrefs *p,unsigned kind,unsigned material,bool reduced,unsigned energy){
    if(!p||material!=5||reduced||!energy)return 0;
    unsigned enabled=0,level=0;
    switch(kind){
        case CC_MUSIC_INPUT_BUTTON:enabled=p->button_enabled;level=p->button_intensity;break;
        case CC_MUSIC_INPUT_POINTER:enabled=p->pointer_enabled;level=p->pointer_intensity;break;
        case CC_MUSIC_INPUT_TOUCH:enabled=p->touch_enabled;level=p->touch_intensity;break;
        case CC_MUSIC_INPUT_TRAIL:enabled=p->trail_enabled;level=p->trail_intensity;break;
        default:return 0;
    }
    if(!enabled)return 0;
    return cc_music_limit(energy,0,100)*cc_music_limit(level,0,100)/100u;
}
static inline unsigned cc_music_input_alpha(unsigned normal,unsigned strength){
    if(normal>=255)return 255;
    if(!normal||!strength)return normal;
    /* A modest bounded lift, never a flash and never invent opacity for
     * a disabled ordinary control effect. */
    return normal+(255-normal)*cc_music_limit(strength,0,100)/180u;
}
