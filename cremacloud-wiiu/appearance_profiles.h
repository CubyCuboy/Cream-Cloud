#pragma once
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <ctype.h>
#include <errno.h>
#include <stdint.h>
#include <string.h>
#include "appearance_theme.h"

/* Deliberately exclude notch, clock, TV mode, input, navigation and setup
 * from theme profiles. Loading one must never toggle unrelated features. */
enum { AP_PROFILE_COUNT=3, AP_PROFILE_FIELDS=10 };
#ifdef CC_APPEARANCE_HAS_LIQUID_GLASS
enum { AP_PROFILE_GLASS_COUNT=GLASS_TRANSPARENCY_COUNT };
#else
/* The field is already part of the fixed profile schema; old builds
 * understand its range but do not change a nonexistent native control. */
enum { AP_PROFILE_GLASS_COUNT=3 };
#endif
typedef struct {
    unsigned theme,material,dark,wallpaper,pattern,wallpaper_intensity,pattern_intensity,
        music_theme,neutral_scroll,glass;
} AppearanceProfile;
typedef enum { AP_PROFILE_EMPTY, AP_PROFILE_READY, AP_PROFILE_INVALID } AppearanceProfileStatus;
typedef struct { AppearanceProfileStatus status; AppearanceProfile prefs; } AppearanceProfileSlot;

static inline bool appearance_profile_valid(AppearanceProfile p)
{
    return p.theme<THEME_COUNT && p.material<MATERIAL_COUNT && p.dark<=1 &&
        p.wallpaper<WALLPAPER_COUNT && p.pattern<PANEL_PATTERN_COUNT &&
        p.wallpaper_intensity<DECOR_INTENSITY_COUNT && p.pattern_intensity<DECOR_INTENSITY_COUNT &&
        p.music_theme<=THEME_COUNT && p.neutral_scroll<=1 && p.glass<AP_PROFILE_GLASS_COUNT;
}
static inline bool appearance_profile_read(FILE *f,AppearanceProfile *out)
{
    if(!f||!out)return false;
    char line[128];if(!fgets(line,sizeof(line),f))return false;
    /* Strict version-tagged single-line input; unlike settings migration, a
     * corrupt named preset must not silently apply the default appearance. */
    if(strncmp(line,"CCAP1 ",6))return false;
    char *p=line+6;
    unsigned fields[AP_PROFILE_FIELDS];
    for(unsigned i=0;i<AP_PROFILE_FIELDS;++i){
        while(isspace((unsigned char)*p))++p;
        if(!isdigit((unsigned char)*p))return false;
        char *end;errno=0;unsigned long n=strtoul(p,&end,10);
        if(errno||n>UINT32_MAX||end==p||(*end&&!isspace((unsigned char)*end)))return false;
        fields[i]=(unsigned)n;p=end;
    }
    while(isspace((unsigned char)*p))++p;
    if(*p||fgetc(f)!=EOF||ferror(f))return false;
    AppearanceProfile q={fields[0],fields[1],fields[2],fields[3],fields[4],fields[5],fields[6],fields[7],fields[8],fields[9]};
    if(!appearance_profile_valid(q))return false;
    *out=q;return true;
}
static inline bool appearance_profile_write(FILE *f,AppearanceProfile p)
{
    return f&&appearance_profile_valid(p)&&fprintf(f,"CCAP1 %u %u %u %u %u %u %u %u %u %u\n",
        p.theme,p.material,p.dark,p.wallpaper,p.pattern,p.wallpaper_intensity,p.pattern_intensity,
        p.music_theme,p.neutral_scroll,p.glass)>0;
}
/* Display positions/focus are paired buttons for each of the three slots. */
static inline unsigned appearance_profile_move(unsigned focus,int dx,int dy)
{
    if(focus>=2*AP_PROFILE_COUNT)focus=0;
    if(dy<0&&focus>=2)return focus-2;
    if(dy>0&&focus+2<2*AP_PROFILE_COUNT)return focus+2;
    if(dx<0)return focus&~1u;
    if(dx>0)return focus|1u;
    return focus;
}
static inline bool appearance_profile_needs_confirm(AppearanceProfileStatus status)
{
    return status!=AP_PROFILE_EMPTY;
}
