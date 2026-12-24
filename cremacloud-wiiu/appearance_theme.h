#pragma once
#include <ctype.h>
#include <errno.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include "localization.h"

typedef struct {
    CcTextId name;
    uint32_t base, text, secondary, primary, surface, panel, outline, success;
} Palette;
static const Palette themes[]={
    {CC_TX_COFFEE_0243,0xF4E9DAFF,0x30231DFF,0x6F5A50FF,0x805436FF,0xFFFAF3FF,0xECD7C3FF,0xDCC1A8FF,0x326B4AFF},
    {CC_TX_GREEN_1054,0xE4EFDFFF,0x243427FF,0x4F6454FF,0x38684EFF,0xF9FFF5FF,0xD5E8D4FF,0xB5CDB8FF,0x376E29FF},
    {CC_TX_BLUE_0198,0xE4ECF2FF,0x243440FF,0x506878FF,0x386582FF,0xF8FCFFFF,0xD6E7F3FF,0xB9CEDCFF,0x08716FFF},
    {CC_TX_NEON_0627,0xEBE6F4FF,0x312745FF,0x685D78FF,0x64468AFF,0xFFFBFFFF,0xE5DAF4FF,0xCCBBDDFF,0x286A5FFF},
    {CC_TX_PASTEL_1289,0xF5E8ECFF,0x402934FF,0x765B68FF,0x83526AFF,0xFFF9FBFF,0xF0DBE6FF,0xE0BDCBFF,0x35674CFF},
    {CC_TX_AMBER_1266,0xF7EADBFF,0x362314FF,0x695241FF,0x93501EFF,0xFFF9EEFF,0xF6DEBDFF,0xD6B38DFF,0x3E6E4AFF},
    {CC_TX_SLATE_1267,0xE5E9EBFF,0x262E36FF,0x50616CFF,0x426073FF,0xF8FBFCFF,0xD6E0E6FF,0xA8BAC8FF,0x2E674EFF}
};
static const Palette themes_dark[]={
    {CC_TX_COFFEE_0243,0x1A1412FF,0xF7EDE2FF,0xD0B7A8FF,0xE2A779FF,0x241C18FF,0x30221DFF,0x957762FF,0xA0D3ACFF},
    {CC_TX_GREEN_1054,0x121A15FF,0xECF5EAFF,0xB2CCB6FF,0x98C6A2FF,0x19241DFF,0x243129FF,0x728E79FF,0xA4D394FF},
    {CC_TX_BLUE_0198,0x101A21FF,0xEAF5FCFF,0xB2CAD9FF,0x9BC9EAFF,0x18252FFF,0x223340FF,0x778E9EFF,0x8DD9CCFF},
    {CC_TX_NEON_0627,0x1C1627FF,0xF3EBFAFF,0xCCBCDAFF,0xD1AFE9FF,0x261E33FF,0x322742FF,0x8D7C9FFF,0x9ED9C3FF},
    {CC_TX_PASTEL_1289,0x231820FF,0xFAEDF2FF,0xDFC0CFFF,0xE5ACC8FF,0x2E2029FF,0x392933FF,0x9D7E91FF,0x9CDBB3FF},
    {CC_TX_AMBER_1266,0x21170FFF,0xFFF1DEFF,0xDEC3A6FF,0xF4B778FF,0x2C2117FF,0x3A2B1DFF,0xA48564FF,0xB0DAA8FF},
    {CC_TX_SLATE_1267,0x161C21FF,0xECF3F8FF,0xBBC8D2FF,0xA3BFD0FF,0x202931FF,0x2B3740FF,0x788B9AFF,0xA1D3B7FF}
};
enum { THEME_COUNT=sizeof(themes)/sizeof(themes[0]),
       APPEARANCE_SOLID=THEME_COUNT+1, APPEARANCE_AERO, APPEARANCE_LIGHT, APPEARANCE_DARK, APPEARANCE_SAVE_GRID, APPEARANCE_CLOCK, APPEARANCE_ENAMEL, APPEARANCE_DRAWER };
enum { CLOCK_24H, CLOCK_12H, CLOCK_HIDDEN, CLOCK_MODE_COUNT };
_Static_assert(sizeof(themes_dark)==sizeof(themes),"both modes must carry the same palettes");

/* Keep the existing on-disk style slot compatible: 0 Aero, 1 Solid; 2 is Retro (legacy Enamel slot).
 * Palette and light/dark remain independent. */
enum { MATERIAL_AERO, MATERIAL_SOLID, MATERIAL_ENAMEL, MATERIAL_COUNT };
typedef struct { unsigned theme, notch, solid; bool dark, save_grid; unsigned clock; bool drawer; } AppearancePrefs;

static inline const Palette *appearance_palette(unsigned index,bool dark)
{
    if(index>=THEME_COUNT)index=0;
    return dark?&themes_dark[index]:&themes[index];
}

/* Only append fields so older files still load. Missing values mean Claro and the original carousel. */
static inline AppearancePrefs appearance_read(FILE *file)
{
    AppearancePrefs prefs={0};
    if(!file)return prefs;
    char line[128];
    if(!fgets(line,sizeof(line),file))return prefs;
    char *pos=line;
    unsigned long value[7]={0};
    for(unsigned i=0;i<7;++i) {
        while(isspace((unsigned char)*pos))++pos;
        if(!isdigit((unsigned char)*pos))break;
        char *end;
        errno=0;
        const unsigned long n=strtoul(pos,&end,10);
        if(*end && !isspace((unsigned char)*end))break;
        if(errno==0)value[i]=n;
        pos=end;
    }
    prefs.theme=value[0]<THEME_COUNT?(unsigned)value[0]:0;
    prefs.solid=value[1]<MATERIAL_COUNT?(unsigned)value[1]:MATERIAL_AERO;
    prefs.notch=(unsigned)(value[2]&127u);
    prefs.dark=value[3]==1;
    prefs.save_grid=value[4]==1;
    prefs.drawer=value[6]==1;
    prefs.clock=value[5]<CLOCK_MODE_COUNT?(unsigned)value[5]:CLOCK_24H;
    return prefs;
}
static inline bool appearance_write(FILE *file,AppearancePrefs prefs)
{
    return file && fprintf(file,"%u %u %u %u %u %u %u\n",prefs.theme,prefs.solid<MATERIAL_COUNT?prefs.solid:MATERIAL_AERO,
        prefs.notch&127u,(unsigned)prefs.dark,(unsigned)prefs.save_grid,
        prefs.clock<CLOCK_MODE_COUNT?prefs.clock:CLOCK_24H,(unsigned)prefs.drawer)>0;
}

/* Palette-relative placeholder tint, used by both the software canvas and
 * the GPU animation. Seed with a visible but subdued tint in either mode. */
static inline uint32_t appearance_skeleton(const Palette *palette,unsigned phase_ms)
{
    const unsigned phase=phase_ms%1000u;
    const unsigned blend=32+(phase<500?phase:1000-phase)*35/500;
    uint32_t out=255;
    for(unsigned shift=8;shift<=24;shift+=8) {
        const unsigned from=(palette->surface>>shift)&255u,to=(palette->primary>>shift)&255u;
        out|=((from*(255-blend)+to*blend+127)/255)<<shift;
    }
    return out;
}
