#ifndef CC_MUSIC_CUSTOMIZATION_H
#define CC_MUSIC_CUSTOMIZATION_H
#include <stdbool.h>
#include <stdio.h>
#include <limits.h>
#include <stdlib.h>
#include <string.h>
/* Stable append-only preferences for the Music visual package, independent
 * from the underlying theme/appearance and controller-response preferences. */
enum {
    CC_MUSIC_BAR_MIN=16, CC_MUSIC_BAR_MAX=64,
    CC_MUSIC_MICRO_MIN=4, CC_MUSIC_MICRO_MAX=24,
    CC_MUSIC_SPEED_SLOW=0, CC_MUSIC_SPEED_MEDIUM, CC_MUSIC_SPEED_FAST
};
typedef struct {
    unsigned bar_height,bar_count,glow,speed,microbars;
    unsigned transparency,reactive_color,reactive_intensity,border_glow,footer_intensity;
    unsigned button_enabled,button_intensity,pointer_enabled,pointer_intensity;
    unsigned touch_enabled,touch_intensity,trail_enabled,trail_intensity;
    unsigned rainbow;
} CcMusicPrefs;
static inline CcMusicPrefs cc_music_defaults(void){
    const CcMusicPrefs p={74,48,82,CC_MUSIC_SPEED_MEDIUM,10,67,1,70,76,50,1,83,1,68,1,74,1,57,0};
    return p;
}
static inline unsigned cc_music_limit(unsigned v,unsigned lo,unsigned hi){return v<lo?lo:v>hi?hi:v;}
static inline CcMusicPrefs cc_music_clamp(CcMusicPrefs p){
    p.bar_height=cc_music_limit(p.bar_height,0,100);
    p.bar_count=cc_music_limit(p.bar_count,CC_MUSIC_BAR_MIN,CC_MUSIC_BAR_MAX);
    p.glow=cc_music_limit(p.glow,0,100);
    p.speed=cc_music_limit(p.speed,CC_MUSIC_SPEED_SLOW,CC_MUSIC_SPEED_FAST);
    p.microbars=cc_music_limit(p.microbars,CC_MUSIC_MICRO_MIN,CC_MUSIC_MICRO_MAX);
    p.transparency=cc_music_limit(p.transparency,0,100);
    p.reactive_color=!!p.reactive_color;
    p.reactive_intensity=cc_music_limit(p.reactive_intensity,0,100);
    p.border_glow=cc_music_limit(p.border_glow,0,100);
    p.footer_intensity=cc_music_limit(p.footer_intensity,0,100);
    p.button_enabled=!!p.button_enabled;p.button_intensity=cc_music_limit(p.button_intensity,0,100);
    p.pointer_enabled=!!p.pointer_enabled;p.pointer_intensity=cc_music_limit(p.pointer_intensity,0,100);
    p.touch_enabled=!!p.touch_enabled;p.touch_intensity=cc_music_limit(p.touch_intensity,0,100);
    p.trail_enabled=!!p.trail_enabled;p.trail_intensity=cc_music_limit(p.trail_intensity,0,100);
    p.rainbow=!!p.rainbow;
    return p;
}
static inline CcMusicPrefs cc_music_read(FILE *file){
    const CcMusicPrefs defaults=cc_music_defaults();
    if(!file)return defaults;
    char line[256];
    if(!fgets(line,sizeof line,file)||strncmp(line,"CCMUSIC1 ",9))return defaults;
    unsigned v[19];char *at=line+9;
    for(unsigned i=0;i<19;i++){
        while(*at==' '||*at=='\t')at++;
        if(*at<'0'||*at>'9')return defaults;
        char *end;unsigned long n=strtoul(at,&end,10);
        if(end==at||n>UINT_MAX)return defaults;
        v[i]=(unsigned)n;at=end;
    }
    while(*at==' '||*at=='\t'||*at=='\r'||*at=='\n')at++;
    if(*at)return defaults;
    const CcMusicPrefs p={v[0],v[1],v[2],v[3],v[4],v[5],v[6],v[7],v[8],v[9],v[10],v[11],v[12],v[13],v[14],v[15],v[16],v[17],v[18]};
    return cc_music_clamp(p);
}
static inline bool cc_music_write(FILE *file,CcMusicPrefs p){
    if(!file)return false;
    p=cc_music_clamp(p);
    return fprintf(file,"CCMUSIC1 %u %u %u %u %u %u %u %u %u %u %u %u %u %u %u %u %u %u %u\n",
        p.bar_height,p.bar_count,p.glow,p.speed,p.microbars,p.transparency,p.reactive_color,p.reactive_intensity,p.border_glow,p.footer_intensity,
        p.button_enabled,p.button_intensity,p.pointer_enabled,p.pointer_intensity,p.touch_enabled,p.touch_intensity,p.trail_enabled,p.trail_intensity,p.rainbow)>0;
}
/* The live renderer consumes the active view's draft while customization is
 * open. Ordinary screens consume saved preferences. The UI owns persistence. */
#ifdef __cplusplus
extern "C" {
#endif
const CcMusicPrefs *cc_music_prefs(void);
#ifdef __cplusplus
}
#endif
#endif
