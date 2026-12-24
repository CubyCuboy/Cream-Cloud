#pragma once
#include <ctype.h>
#include <errno.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include "localization.h"
#include "wallpaper_options.h"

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
       APPEARANCE_SOLID=THEME_COUNT+1, APPEARANCE_AERO, APPEARANCE_LIGHT, APPEARANCE_DARK, APPEARANCE_SAVE_GRID, APPEARANCE_CLOCK, APPEARANCE_ENAMEL, APPEARANCE_DRAWER,
       APPEARANCE_WALLPAPER_FIRST, APPEARANCE_PATTERN_FIRST=APPEARANCE_WALLPAPER_FIRST+WALLPAPER_COUNT,
       APPEARANCE_WALLPAPER_INTENSITY=APPEARANCE_PATTERN_FIRST+PANEL_PATTERN_COUNT, APPEARANCE_PATTERN_INTENSITY, APPEARANCE_END };
enum { CLOCK_24H, CLOCK_12H, CLOCK_HIDDEN, CLOCK_MODE_COUNT };
_Static_assert(sizeof(themes_dark)==sizeof(themes),"both modes must carry the same palettes");

/* Keep the existing on-disk style slot compatible: 0 Aero, 1 Solid; 2 is Retro (legacy Enamel slot).
 * Palette and light/dark remain independent. */
enum { MATERIAL_AERO, MATERIAL_SOLID, MATERIAL_ENAMEL, MATERIAL_COUNT };
typedef struct { unsigned theme, notch, solid; bool dark, save_grid; unsigned clock; bool drawer; unsigned wallpaper, pattern, wallpaper_intensity, pattern_intensity; } AppearancePrefs;

static inline const Palette *appearance_palette(unsigned index,bool dark)
{
    if(index>=THEME_COUNT)index=0;
    return dark?&themes_dark[index]:&themes[index];
}

/* Solid is flat and architectural: quiet neutral background, crisp card
 * surface and restrained borders. Accent, status and lettering retain the
 * palette choice. Aero keeps the more chromatic original family. */
static const Palette themes_solid[]={
    {CC_TX_COFFEE_0243,0xEFECE8FF,0x30231DFF,0x6F5A50FF,0x805436FF,0xFEFBF7FF,0xEDE3DBFF,0xCCBFB3FF,0x326B4AFF},
    {CC_TX_GREEN_1054,0xEAEEEAFF,0x243427FF,0x4F6454FF,0x38684EFF,0xFAFEF8FF,0xE2EBE3FF,0xB6C5BCFF,0x376E29FF},
    {CC_TX_BLUE_0198,0xEAEDF0FF,0x243440FF,0x506878FF,0x386582FF,0xFAFCFEFF,0xE3EBF1FF,0xB9C6CFFF,0x08716FFF},
    {CC_TX_NEON_0627,0xECEBF1FF,0x312745FF,0x685D78FF,0x64468AFF,0xFEFCFEFF,0xEAE5F2FF,0xC3BBD0FF,0x286A5FFF},
    {CC_TX_PASTEL_1289,0xF0EBEEFF,0x402934FF,0x765B68FF,0x83526AFF,0xFEFAFCFF,0xEFE5EBFF,0xCEBDC6FF,0x35674CFF},
    {CC_TX_AMBER_1266,0xF0ECE9FF,0x362314FF,0x695241FF,0x93501EFF,0xFEFAF3FF,0xF2E7D9FF,0xC8B7A4FF,0x3E6E4AFF},
    {CC_TX_SLATE_1267,0xEAECEEFF,0x262E36FF,0x50616CFF,0x426073FF,0xFAFCFCFF,0xE3E8EBFF,0xAFBBC4FF,0x2E674EFF}
};
static const Palette themes_solid_dark[]={
    {CC_TX_COFFEE_0243,0x151517FF,0xF7EDE2FF,0xD0B7A8FF,0xE2A779FF,0x232021FF,0x302A29FF,0x83756EFF,0xA0D3ACFF},
    {CC_TX_GREEN_1054,0x131718FF,0xECF5EAFF,0xB2CCB6FF,0x98C6A2FF,0x1D2523FF,0x293230FF,0x6F827BFF,0xA4D394FF},
    {CC_TX_BLUE_0198,0x12171CFF,0xEAF5FCFF,0xB2CAD9FF,0x9BC9EAFF,0x1C252DFF,0x28333DFF,0x728291FF,0x8DD9CCFF},
    {CC_TX_NEON_0627,0x16151FFF,0xF3EBFAFF,0xCCBCDAFF,0xD1AFE9FF,0x24222FFF,0x312C3FFF,0x7E7891FF,0x9ED9C3FF},
    {CC_TX_PASTEL_1289,0x19161CFF,0xFAEDF2FF,0xDFC0CFFF,0xE5ACC8FF,0x29232AFF,0x352E36FF,0x887989FF,0x9CDBB3FF},
    {CC_TX_AMBER_1266,0x181616FF,0xFFF1DEFF,0xDEC3A6FF,0xF4B778FF,0x282320FF,0x362F29FF,0x8C7D6FFF,0xB0DAA8FF},
    {CC_TX_SLATE_1267,0x14171CFF,0xECF3F8FF,0xBBC8D2FF,0xA3BFD0FF,0x21282EFF,0x2D363DFF,0x72808EFF,0xA1D3B7FF}
};
_Static_assert(sizeof(themes_solid)==sizeof(themes),"Solid retains every palette");
_Static_assert(sizeof(themes_solid_dark)==sizeof(themes),"Solid retains dark palettes");

/* Retro is a material, not another hue: muted ivory/graphite base, raised
 * matte plastic surfaces and recessed panels. Preserve each palette's hue
 * and semantic accent/success families. Light foreground shades are adjusted
 * for >=4.5:1 on every resulting surface (see appearance_check.py). */
static const Palette themes_retro[]={
    {CC_TX_COFFEE_0243,0xD8D3C5FF,0x30231DFF,0x5F4D45FF,0x6E482EFF,0xECE9DEFF,0xD5CBBAFF,0xB3A997FF,0x2B5C40FF},
    {CC_TX_GREEN_1054,0xD2D6C7FF,0x243427FF,0x445648FF,0x305943FF,0xEAEBDFFF,0xCAD4C2FF,0xA2AF9EFF,0x2F5F23FF},
    {CC_TX_BLUE_0198,0xD2D5CFFF,0x243440FF,0x455967FF,0x305770FF,0xE9EAE2FF,0xCAD3D2FF,0xA4AFAEFF,0x07615FFF},
    {CC_TX_NEON_0627,0xD5D2CFFF,0x312745FF,0x595067FF,0x563C77FF,0xECEAE2FF,0xD2CCD2FF,0xACA7AFFF,0x225B52FF},
    {CC_TX_PASTEL_1289,0xD9D3CCFF,0x402934FF,0x654E59FF,0x71475BFF,0xECE9E1FF,0xD7CDCCFF,0xB5A8A7FF,0x2E5941FF},
    {CC_TX_AMBER_1266,0xDAD4C5FF,0x362314FF,0x5A4738FF,0x7E451AFF,0xECE9DCFF,0xDACEB7FF,0xB1A38BFF,0x355F40FF},
    {CC_TX_SLATE_1267,0xD2D3CCFF,0x262E36FF,0x45535DFF,0x395363FF,0xE9EAE1FF,0xCAD0CCFF,0x9CA6A5FF,0x285943FF}
};
static const Palette themes_retro_dark[]={
    {CC_TX_COFFEE_0243,0x262928FF,0xF7EDE2FF,0xD0B7A8FF,0xE2A779FF,0x3A3D3AFF,0x33322FFF,0x747268FF,0xA0D3ACFF},
    {CC_TX_GREEN_1054,0x242B29FF,0xECF5EAFF,0xB2CCB6FF,0x98C6A2FF,0x363F3BFF,0x2E3733FF,0x687A71FF,0xA4D394FF},
    {CC_TX_BLUE_0198,0x232B2DFF,0xEAF5FCFF,0xB2CAD9FF,0x9BC9EAFF,0x364040FF,0x2E383BFF,0x697A7EFF,0x8DD9CCFF},
    {CC_TX_NEON_0627,0x262A2FFF,0xF3EBFAFF,0xCCBCDAFF,0xD1AFE9FF,0x3A3E42FF,0x33333CFF,0x71747EFF,0x9ED9C3FF},
    {CC_TX_PASTEL_1289,0x292A2DFF,0xFAEDF2FF,0xDFC0CFFF,0xE5ACC8FF,0x3D3E3FFF,0x363437FF,0x777579FF,0x9CDBB3FF},
    {CC_TX_AMBER_1266,0x282A28FF,0xFFF1DEFF,0xDEC3A6FF,0xF4B778FF,0x3C3E39FF,0x36352FFF,0x797769FF,0xB0DAA8FF},
    {CC_TX_SLATE_1267,0x252B2DFF,0xECF3F8FF,0xBBC8D2FF,0xA3BFD0FF,0x384141FF,0x31393BFF,0x6A797CFF,0xA1D3B7FF}
};
_Static_assert(sizeof(themes_retro)==sizeof(themes),"Retro retains every palette");
_Static_assert(sizeof(themes_retro_dark)==sizeof(themes),"Retro retains dark palettes");

static inline const Palette *appearance_material_palette(unsigned index,bool dark,unsigned material)
{
    if(index>=THEME_COUNT)index=0;
    if(material==MATERIAL_ENAMEL)return dark?&themes_retro_dark[index]:&themes_retro[index];
    if(material==MATERIAL_SOLID)return dark?&themes_solid_dark[index]:&themes_solid[index];
    return appearance_palette(index,dark);
}

/* Accent-relative cast: the HSV hue complement is reflected between the
 * maximum/minimum RGB channels (180 degrees), compressed into a neutral,
 * low-value shadow range. It stays a subtle complementary cast, never a
 * saturated neon shadow, in either light or dark palettes. */
static inline uint32_t appearance_shadow_cast(uint32_t primary,bool dark)
{
    unsigned rgb[]={primary>>24,primary>>16&255u,primary>>8&255u};
    unsigned hi=rgb[0],lo=rgb[0];
    for(unsigned i=1;i<3;++i){if(rgb[i]>hi)hi=rgb[i];if(rgb[i]<lo)lo=rgb[i];}
    const unsigned chroma=hi-lo;
    if(chroma<3)return dark?0x050505FF:0x292929FF;
    unsigned span=dark?3+chroma/20:8+chroma/3;
    if(span>(dark?10u:34u))span=dark?10:34;
    const unsigned floor=dark?2:28;
    uint32_t cast=255;
    for(unsigned i=0;i<3;++i)cast|=(floor+((hi-rgb[i])*span+chroma/2)/chroma)<<(24-8*i);
    return cast;
}
static inline uint32_t appearance_mix_tone(uint32_t a,uint32_t b,unsigned amount)
{
    uint32_t value=255;
    for(unsigned shift=8;shift<=24;shift+=8)
        value|=(((((a>>shift)&255u)*(255-amount)+((b>>shift)&255u)*amount)+127)/255)<<shift;
    return value;
}
/* Section names sit on a quieter tinted band while the same panel's interior
 * stays lighter. This is a flat internal fill, not another raised card. */
static inline uint32_t appearance_section_fill(const Palette *p,uint32_t body)
{
    const bool dark=(p->base>>24)<128;
    return appearance_mix_tone(body,dark?appearance_shadow_cast(p->primary,true):p->primary,dark?76:35);
}

/* Only append fields so older files still load. Missing values mean Claro and the original carousel. */
static inline AppearancePrefs appearance_read(FILE *file)
{
    AppearancePrefs prefs={0};
    if(!file)return prefs;
    char line[128];
    if(!fgets(line,sizeof(line),file))return prefs;
    char *pos=line;
    unsigned long value[11]={0};
    for(unsigned i=0;i<11;++i) {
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
    prefs.wallpaper=value[7]<WALLPAPER_COUNT?(unsigned)value[7]:WALLPAPER_ORIGINAL;
    prefs.pattern=value[8]<PANEL_PATTERN_COUNT?(unsigned)value[8]:PANEL_PATTERN_NONE;
    prefs.wallpaper_intensity=value[9]<DECOR_INTENSITY_COUNT?(unsigned)value[9]:DECOR_NORMAL;
    prefs.pattern_intensity=value[10]<DECOR_INTENSITY_COUNT?(unsigned)value[10]:DECOR_NORMAL;
    prefs.clock=value[5]<CLOCK_MODE_COUNT?(unsigned)value[5]:CLOCK_24H;
    return prefs;
}
static inline bool appearance_write(FILE *file,AppearancePrefs prefs)
{
    return file && fprintf(file,"%u %u %u %u %u %u %u %u %u %u %u\n",prefs.theme,prefs.solid<MATERIAL_COUNT?prefs.solid:MATERIAL_AERO,
        prefs.notch&127u,(unsigned)prefs.dark,(unsigned)prefs.save_grid,
        prefs.clock<CLOCK_MODE_COUNT?prefs.clock:CLOCK_24H,(unsigned)prefs.drawer,prefs.wallpaper<WALLPAPER_COUNT?prefs.wallpaper:WALLPAPER_ORIGINAL,
        prefs.pattern<PANEL_PATTERN_COUNT?prefs.pattern:PANEL_PATTERN_NONE,
        prefs.wallpaper_intensity<DECOR_INTENSITY_COUNT?prefs.wallpaper_intensity:DECOR_NORMAL,
        prefs.pattern_intensity<DECOR_INTENSITY_COUNT?prefs.pattern_intensity:DECOR_NORMAL)>0;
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
