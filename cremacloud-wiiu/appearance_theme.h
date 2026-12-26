#pragma once
#define CC_APPEARANCE_HAS_LIQUID_GLASS 1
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
       APPEARANCE_WALLPAPER_INTENSITY=APPEARANCE_PATTERN_FIRST+PANEL_PATTERN_COUNT, APPEARANCE_PATTERN_INTENSITY, APPEARANCE_GRAFITO, APPEARANCE_SERIGRAFIA, APPEARANCE_MUSICA, APPEARANCE_PACKAGE_SCROLL, APPEARANCE_MUSIC_CUSTOM, APPEARANCE_LIQUID_GLASS, APPEARANCE_GLASS_TRANSPARENCY, APPEARANCE_PROFILES, APPEARANCE_END };
enum { CLOCK_24H, CLOCK_12H, CLOCK_HIDDEN, CLOCK_MODE_COUNT };
_Static_assert(sizeof(themes_dark)==sizeof(themes),"both modes must carry the same palettes");

/* Keep the existing on-disk style slot compatible: 0 Aero, 1 Solid; 2 is Retro (legacy Enamel slot).
 * Palette and light/dark remain independent. */
enum { MATERIAL_AERO, MATERIAL_SOLID, MATERIAL_ENAMEL, MATERIAL_GRAFITO, MATERIAL_SERIGRAFIA, MATERIAL_MUSICA, MATERIAL_LIQUID_GLASS, MATERIAL_COUNT };
typedef struct { unsigned theme, notch, solid; bool dark, save_grid; unsigned clock; bool drawer; unsigned wallpaper, pattern, wallpaper_intensity, pattern_intensity, music_theme; bool neutral_package_scroll; unsigned glass_transparency; } AppearancePrefs;
/* Legacy preferences have no level field: 0 is balanced. Keep IDs stable. */
enum { GLASS_BALANCED,GLASS_CLEAR,GLASS_FROSTED,GLASS_TRANSPARENCY_COUNT };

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

/* Grafito brings the same seven accents onto matte tinted paper. The
 * monochrome texture is a material, not a filter over text/media. */
static const Palette themes_grafito[]={
    {CC_TX_COFFEE_0243,0xF1E7D5FF,0x30251DFF,0x514239FF,0x603D29FF,0xFFF5E5FF,0xF0E1CBFF,0x978676FF,0x245037FF},
    {CC_TX_GREEN_1054,0xE5E9DAFF,0x293327FF,0x3C4739FF,0x2B4F3AFF,0xF8F9EDFF,0xE4EAD8FF,0x929B89FF,0x2A521EFF},
    {CC_TX_BLUE_0198,0xE3E8E8FF,0x293641FF,0x3C4B55FF,0x2A4E64FF,0xF7F9F6FF,0xE1E9E9FF,0x8E9BA3FF,0x075657FF},
    {CC_TX_NEON_0627,0xE9E5E9FF,0x332C40FF,0x4A4258FF,0x4F3469FF,0xFBF8F6FF,0xE8E0ECFF,0x9B90A6FF,0x1E524AFF},
    {CC_TX_PASTEL_1289,0xF1E6E4FF,0x3B2931FF,0x54404BFF,0x62394EFF,0xFFF7F2FF,0xF0E1DFFF,0xA68D97FF,0x295139FF},
    {CC_TX_AMBER_1266,0xF1E7D6FF,0x34261BFF,0x544237FF,0x6E3B14FF,0xFFF7E6FF,0xF2E4CCFF,0xA08C75FF,0x2E4E38FF},
    {CC_TX_SLATE_1267,0xE5E6E2FF,0x292F33FF,0x3C4750FF,0x314959FF,0xF8F8F2FF,0xE2E6E3FF,0x929BA0FF,0x23503DFF}
};
static const Palette themes_grafito_dark[]={
    {CC_TX_COFFEE_0243,0x201C18FF,0xFCF0E2FF,0xDCC2ABFF,0xE8AD82FF,0x2B2620FF,0x362D25FF,0xA19584FF,0xA5D7AAFF},
    {CC_TX_GREEN_1054,0x1B201AFF,0xF0F5E9FF,0xBDD2B8FF,0xA3CEA4FF,0x262D24FF,0x30382CFF,0x94A08BFF,0xACDA98FF},
    {CC_TX_BLUE_0198,0x1A2022FF,0xF0F6F9FF,0xBCD1DBFF,0xA2CEE9FF,0x242C30FF,0x2D373CFF,0x909FA8FF,0x97DFD2FF},
    {CC_TX_NEON_0627,0x201C24FF,0xF5EEF9FF,0xD1C1DEFF,0xD5B5E9FF,0x2C2732FF,0x37303EFF,0xA396AEFF,0xA8DBC6FF},
    {CC_TX_PASTEL_1289,0x241F20FF,0xFBEEF1FF,0xE2C4CFFF,0xEBB3CEFF,0x30282AFF,0x3C3035FF,0xAC95A0FF,0xA4DFB7FF},
    {CC_TX_AMBER_1266,0x211D17FF,0xFFF2DEFF,0xE1C7A7FF,0xF7BE82FF,0x2D271EFF,0x392F24FF,0xAD9C80FF,0xB4DBADFF},
    {CC_TX_SLATE_1267,0x1E2120FF,0xF0F3F2FF,0xC5CFD4FF,0xABC9D9FF,0x282E2EFF,0x323939FF,0x97A1A1FF,0xA8D6B8FF}
};
_Static_assert(sizeof(themes_grafito)==sizeof(themes),"Grafito keeps palette choices");
_Static_assert(sizeof(themes_grafito_dark)==sizeof(themes),"Grafito keeps dark palette choices");

/* Serigraphy: two chromatic spot inks on warm uncoated stock, with a
 * strong neutral keyline. Each hue changes the inks, not the user's assets. */
static const Palette themes_serigrafia[]={
 {CC_TX_COFFEE_0243,0xF3E0BCFF,0x2D1D15FF,0x1D6258FF,0x963619FF,0xFFF1D3FF,0xF3DBACFF,0x563B28FF,0x275E38FF},
 {CC_TX_GREEN_1054,0xE9E5C1FF,0x263126FF,0x8D351FFF,0x255D46FF,0xFFF2D7FF,0xE3DFB0FF,0x4A5135FF,0x315B28FF},
 {CC_TX_BLUE_0198,0xE9E1CAFF,0x26303BFF,0x8A3D18FF,0x295771FF,0xFFF3D8FF,0xE4DFC1FF,0x43505AFF,0x1F624DFF},
 {CC_TX_NEON_0627,0xEEE0CBFF,0x312539FF,0x885116FF,0x654079FF,0xFFF2D8FF,0xEADABBFF,0x58415CFF,0x26604FFF},
 {CC_TX_PASTEL_1289,0xF2DFCAFF,0x37252DFF,0x226359FF,0x833B52FF,0xFFF1D7FF,0xF0DBBDFF,0x63414AFF,0x2D613FFF},
 {CC_TX_AMBER_1266,0xF4DDB2FF,0x352518FF,0x235F54FF,0x894312FF,0xFFF0CCFF,0xF2D5A0FF,0x644829FF,0x305B39FF},
 {CC_TX_SLATE_1267,0xEAE2CFFF,0x29313AFF,0x8B3E23FF,0x3D5868FF,0xFFF2DBFF,0xE7DEC1FF,0x48535AFF,0x306147FF}
};
static const Palette themes_serigrafia_dark[]={
 {CC_TX_COFFEE_0243,0x21160FFF,0xFFF0D3FF,0xA7DDC8FF,0xF1A06BFF,0x35241AFF,0x423020FF,0xD1B480FF,0xA9D6A3FF},
 {CC_TX_GREEN_1054,0x1B2118FF,0xFFF0D8FF,0xF1AF86FF,0xA9D5A3FF,0x282D21FF,0x34392AFF,0xBEBF8CFF,0xBCE097FF},
 {CC_TX_BLUE_0198,0x1C2426FF,0xFFF1DBFF,0xF5B57DFF,0xAAD3E6FF,0x29343AFF,0x333F43FF,0xC5C2A2FF,0x9ED8B8FF},
 {CC_TX_NEON_0627,0x251D29FF,0xFFF1DAFF,0xF2BD82FF,0xDEC4E8FF,0x352A3AFF,0x443344FF,0xD3BBABFF,0xA9D9BCFF},
 {CC_TX_PASTEL_1289,0x271B20FF,0xFFF1D8FF,0xAEDCCEFF,0xF1AFC3FF,0x39272DFF,0x473135FF,0xD3B5A1FF,0xB4DCACFF},
 {CC_TX_AMBER_1266,0x261B10FF,0xFFF0C9FF,0xAEDBC1FF,0xF4B260FF,0x3A2A18FF,0x4A351EFF,0xD4B67EFF,0xB7D9A4FF},
 {CC_TX_SLATE_1267,0x22282AFF,0xFFF0DAFF,0xEAB193FF,0xBCD5E2FF,0x30393BFF,0x3B4444FF,0xC8C2AAFF,0xA8D8B5FF}
};
_Static_assert(sizeof(themes_serigrafia)==sizeof(themes),"Serigraphy keeps every hue");
_Static_assert(sizeof(themes_serigrafia_dark)==sizeof(themes),"Serigraphy keeps dark hues");
/* Music is an independent package, not another writable color-mode flag.
 * Its black surface roles are identical for every accent; all foreground
 * roles remain readable. The normal palette preference is stored separately. */
static const Palette themes_musica[]={
 {CC_TX_COFFEE_0243,0x000000FF,0xF9F6F1FF,0xCDB5A3FF,0xF1A56CFF,0x000000FF,0x000000FF,0xB97846FF,0x92DDB0FF},
 {CC_TX_GREEN_1054,0x000000FF,0xF1FAF3FF,0xAAD2B3FF,0x67E69CFF,0x000000FF,0x000000FF,0x459960FF,0xB5EF99FF},
 {CC_TX_BLUE_0198,0x000000FF,0xF0F7FFFF,0xA8CADFFF,0x68D4FFFF,0x000000FF,0x000000FF,0x399BC4FF,0x8EE2C7FF},
 {CC_TX_NEON_0627,0x000000FF,0xF8F1FFFF,0xD0BAE5FF,0xD59AFFFF,0x000000FF,0x000000FF,0x9564CDFF,0x8BE6C7FF},
 {CC_TX_PASTEL_1289,0x000000FF,0xFFF2F7FF,0xDDBBCFFF,0xFF99CEFF,0x000000FF,0x000000FF,0xB76D95FF,0x9FE6B3FF},
 {CC_TX_AMBER_1266,0x000000FF,0xFFF7EBFF,0xE2C89FFF,0xFFC96BFF,0x000000FF,0x000000FF,0xB68D43FF,0xB9E7A5FF},
 {CC_TX_SLATE_1267,0x000000FF,0xF2F6FAFF,0xBCCDD8FF,0xADDAEFFF,0x000000FF,0x000000FF,0x749BACFF,0xA7DFB9FF}
};
_Static_assert(sizeof(themes_musica)==sizeof(themes),"Music keeps every accent palette");
/* Liquid Glass puts the seven accents on calm, almost neutral glass. Using
 * bounded precomposited colors keeps opaque cache interiors and the full
 * wallpaper free of a per-card readback, refraction shader or blur pass. */
static const Palette themes_glass[]={
 {CC_TX_COFFEE_0243,0xEDE4DEFF,0x30231DFF,0x55443BFF,0x663E27FF,0xFEF9F6FF,0xE3D4C8FF,0xC6ACA0FF,0x255438FF},
 {CC_TX_GREEN_1054,0xE4EBE6FF,0x243427FF,0x38493EFF,0x294F3BFF,0xF8FDF9FF,0xD4E4D9FF,0xB2C8B9FF,0x2A5221FF},
 {CC_TX_BLUE_0198,0xE0E9EFFF,0x243440FF,0x394C59FF,0x294E66FF,0xF7FBFFFF,0xD4E2EEFF,0xA9BDD0FF,0x075856FF},
 {CC_TX_NEON_0627,0xEAE5F0FF,0x312745FF,0x4E445BFF,0x493266FF,0xFCF9FFFF,0xE1D9EDFF,0xC1B2D1FF,0x215449FF},
 {CC_TX_PASTEL_1289,0xF0E4EBFF,0x402934FF,0x584551FF,0x62374DFF,0xFFF9FCFF,0xEDDCE5FF,0xC8A9BAFF,0x29513BFF},
 {CC_TX_AMBER_1266,0xF1E7DAFF,0x362314FF,0x513E2FFF,0x6D3A11FF,0xFFFAF2FF,0xEEE0C9FF,0xCBB291FF,0x2E5239FF},
 {CC_TX_SLATE_1267,0xE4EAEDFF,0x262E36FF,0x3B4954FF,0x324958FF,0xFAFCFEFF,0xD5E0E7FF,0xA5B9C8FF,0x224F3CFF}
};
static const Palette themes_glass_dark[]={
 {CC_TX_COFFEE_0243,0x171619FF,0xF7EDE2FF,0xD5BEB0FF,0xF0B68CFF,0x282529FF,0x30292AFF,0x89766DFF,0xA4D8B0FF},
 {CC_TX_GREEN_1054,0x121A18FF,0xECF5EAFF,0xBBD1BFFF,0xA7D5B1FF,0x1E2A27FF,0x27342FFF,0x80988AFF,0xB1DAA1FF},
 {CC_TX_BLUE_0198,0x121B25FF,0xEAF5FCFF,0xBFD2E2FF,0xA6D3F4FF,0x202C39FF,0x293845FF,0x7C93A7FF,0xA0DFCFFF},
 {CC_TX_NEON_0627,0x1A1724FF,0xF3EBFAFF,0xD2C1E2FF,0xDEBDF2FF,0x292437FF,0x362D45FF,0x91839FFF,0xA5E0C9FF},
 {CC_TX_PASTEL_1289,0x211820FF,0xFAEDF2FF,0xE3C7D6FF,0xF3B8D5FF,0x2E2531FF,0x3B2E3BFF,0xA4879AFF,0xA8DEBAFF},
 {CC_TX_AMBER_1266,0x20180FFF,0xFFF1DEFF,0xE7CDB1FF,0xF6C089FF,0x2B241EFF,0x382D25FF,0xA38B74FF,0xB8DDB3FF},
 {CC_TX_SLATE_1267,0x151B22FF,0xECF3F8FF,0xC7D5E0FF,0xAFCDE5FF,0x252D38FF,0x303C49FF,0x8397A9FF,0xA8D9BEFF}
};
_Static_assert(sizeof(themes_glass)==sizeof(themes),"Glass keeps every palette");
_Static_assert(sizeof(themes_glass_dark)==sizeof(themes),"Glass keeps both color modes");
static inline bool appearance_music(unsigned material){return material==MATERIAL_MUSICA;}
static inline bool appearance_patterns_locked(unsigned material){return material==MATERIAL_SERIGRAFIA||appearance_music(material);}
static inline bool appearance_wallpaper_locked(unsigned material){return appearance_music(material);}
typedef enum {PACKAGE_DECOR_EXTERNAL,PACKAGE_DECOR_PRINT_FOOT,PACKAGE_DECOR_MUSIC_WALL,PACKAGE_DECOR_MUSIC_FOOT} PackageDecoration;
enum {PACKAGE_DECOR_ACTIVE_H=116};
static inline PackageDecoration appearance_package_decoration(unsigned material,bool pattern){
    if(appearance_music(material))return pattern?PACKAGE_DECOR_MUSIC_FOOT:PACKAGE_DECOR_MUSIC_WALL;
    if(pattern&&material==MATERIAL_SERIGRAFIA)return PACKAGE_DECOR_PRINT_FOOT;
    return PACKAGE_DECOR_EXTERNAL;
}
/* The current package decoration is a selected display-only option, not a
 * raw wallpaper/pattern preference. No incompatible choice becomes enabled. */
static inline int appearance_package_decor_delta(unsigned material,bool pattern,int normal){
    return appearance_package_decoration(material,pattern)!=PACKAGE_DECOR_EXTERNAL?PACKAGE_DECOR_ACTIVE_H-normal:0;
}
static inline unsigned appearance_effective_wallpaper(unsigned material,unsigned preferred){return appearance_wallpaper_locked(material)?WALLPAPER_ORIGINAL:preferred;}
static inline unsigned appearance_effective_pattern(unsigned material,unsigned preferred){return appearance_patterns_locked(material)?PANEL_PATTERN_NONE:preferred;}
static inline bool appearance_effective_dark(unsigned material,bool preferred){return appearance_music(material)||preferred;}
/* music_theme is one-based: zero means inherit the normal palette initially. */
static inline unsigned appearance_effective_theme(unsigned material,unsigned theme,unsigned music_theme){
    if(appearance_music(material)&&music_theme>0&&music_theme<=THEME_COUNT)return music_theme-1;
    return theme<THEME_COUNT?theme:0;
}
static inline bool appearance_choice_enabled(unsigned material,size_t id){
    if(id==APPEARANCE_MUSIC_CUSTOM)return appearance_music(material);
    if(id==APPEARANCE_GLASS_TRANSPARENCY)return material==MATERIAL_LIQUID_GLASS;
    if(id==APPEARANCE_LIGHT&&appearance_music(material))return false;
    if(appearance_wallpaper_locked(material)&&(id==APPEARANCE_WALLPAPER_INTENSITY||(id>=APPEARANCE_WALLPAPER_FIRST&&id<APPEARANCE_PATTERN_FIRST)))return false;
    if(appearance_patterns_locked(material)&&(id==APPEARANCE_PATTERN_INTENSITY||(id>=APPEARANCE_PATTERN_FIRST&&id<APPEARANCE_WALLPAPER_INTENSITY)))return false;
    return id<APPEARANCE_END;
}
/* Package-owned decorations still appear in the document. They must be
 * reachable with a controller even when selecting them cannot change a
 * saved preference. Keep edit permission separate from navigation. */
static inline bool appearance_choice_focusable(unsigned material,size_t id){
    return appearance_choice_enabled(material,id)||
        (id>=APPEARANCE_WALLPAPER_FIRST&&id<=APPEARANCE_PATTERN_INTENSITY);
}
static inline CcTextId appearance_material_name(unsigned material){
    static const CcTextId ids[]={CC_TX_FRUTIGER_AERO_1240,CC_TX_SOLID_1008,CC_TX_STYLE_ENAMEL,CC_TX_STYLE_GRAFITO,CC_TX_STYLE_SERIGRAFIA,CC_TX_MUSIC_0621,CC_TX_STYLE_LIQUID_GLASS};
    return ids[material<MATERIAL_COUNT?material:MATERIAL_AERO];
}
static inline const Palette *appearance_material_palette(unsigned index,bool dark,unsigned material)
{
    if(index>=THEME_COUNT)index=0;
    if(material==MATERIAL_MUSICA)return &themes_musica[index];
    if(material==MATERIAL_LIQUID_GLASS)return dark?&themes_glass_dark[index]:&themes_glass[index];
    if(material==MATERIAL_SERIGRAFIA)return dark?&themes_serigrafia_dark[index]:&themes_serigrafia[index];
    if(material==MATERIAL_GRAFITO)return dark?&themes_grafito_dark[index]:&themes_grafito[index];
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
/* A thin static transmission tint. The result is opaque so independent
 * scroll tiles can reuse the face at another coordinate without carrying
 * pixels of the former wallpaper. Never dilute a semantic accent fill. */
typedef struct {uint32_t top,middle,bottom;} GlassFaceTones;
static inline GlassFaceTones appearance_glass_face(uint32_t fill,uint32_t transmission,bool dark,unsigned glass){
    if(glass>=GLASS_TRANSPARENCY_COUNT)glass=GLASS_BALANCED;
    const unsigned tint[]={95,155,32};
    const unsigned light=((fill>>24)*77u+((fill>>16)&255u)*150u+((fill>>8)&255u)*29u)/256u;
    const bool inverse=dark?light>130u:light<140u;
    uint32_t middle=inverse?fill:appearance_mix_tone(fill,transmission,tint[glass]);
    uint32_t top=appearance_mix_tone(middle,0xffffffffu,dark||inverse?10:70);
    uint32_t bottom=appearance_mix_tone(middle,inverse?0x000000ffu:transmission,inverse?12:18);
    return (GlassFaceTones){top,middle,bottom};
}
/* Section names sit on a quieter tinted band while the same panel's interior
 * stays lighter. This is a flat internal fill, not another raised card. */
static inline uint32_t appearance_section_fill(const Palette *p,uint32_t body)
{
    if(p->base==0x000000FF&&p->surface==0x000000FF)return 0x000000FF;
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
    unsigned long value[14]={0};
    for(unsigned i=0;i<14;++i) {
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
    prefs.music_theme=value[11]<=THEME_COUNT?(unsigned)value[11]:0;
    prefs.clock=value[5]<CLOCK_MODE_COUNT?(unsigned)value[5]:CLOCK_24H;
    /* Missing/invalid opt-out fields leave package scrollbar style enabled. */
    prefs.neutral_package_scroll=value[12]==1;
    prefs.glass_transparency=value[13]<GLASS_TRANSPARENCY_COUNT?(unsigned)value[13]:GLASS_BALANCED;
    return prefs;
}
static inline bool appearance_write(FILE *file,AppearancePrefs prefs)
{
    return file && fprintf(file,"%u %u %u %u %u %u %u %u %u %u %u %u %u %u\n",prefs.theme,prefs.solid<MATERIAL_COUNT?prefs.solid:MATERIAL_AERO,
        prefs.notch&127u,(unsigned)prefs.dark,(unsigned)prefs.save_grid,
        prefs.clock<CLOCK_MODE_COUNT?prefs.clock:CLOCK_24H,(unsigned)prefs.drawer,prefs.wallpaper<WALLPAPER_COUNT?prefs.wallpaper:WALLPAPER_ORIGINAL,
        prefs.pattern<PANEL_PATTERN_COUNT?prefs.pattern:PANEL_PATTERN_NONE,
        prefs.wallpaper_intensity<DECOR_INTENSITY_COUNT?prefs.wallpaper_intensity:DECOR_NORMAL,
        prefs.pattern_intensity<DECOR_INTENSITY_COUNT?prefs.pattern_intensity:DECOR_NORMAL,prefs.music_theme<=THEME_COUNT?prefs.music_theme:0,
        (unsigned)prefs.neutral_package_scroll,prefs.glass_transparency<GLASS_TRANSPARENCY_COUNT?prefs.glass_transparency:GLASS_BALANCED)>0;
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
