#pragma once
#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>

/* The shared 6×3 Welcome/Descanso atlas contains exactly the cup used in
 * the icon, including its handle, bean cutout and the two original curves
 * of steam. Read its dark strokes, not the pale cloud or app tile. */
enum { BRAND_ATLAS_SIDE=160,BRAND_ATLAS_COLS=6,BRAND_ATLAS_FRAMES=18,
       BRAND_CUP_X=40,BRAND_CUP_Y=68,BRAND_CUP_W=87,BRAND_CUP_H=49,
       BRAND_STEAM_X=52,BRAND_STEAM_Y=25,BRAND_STEAM_W=58,BRAND_STEAM_H=43 };
static inline const uint8_t *brand_atlas_pixel(const uint8_t *art,unsigned frame,unsigned x,unsigned y)
{
    return art+4*((size_t)(frame/BRAND_ATLAS_COLS*BRAND_ATLAS_SIDE+y)*BRAND_ATLAS_COLS*BRAND_ATLAS_SIDE+
        frame%BRAND_ATLAS_COLS*BRAND_ATLAS_SIDE+x);
}
static inline unsigned brand_luma(const uint8_t *p)
{
    return (p[0]*54u+p[1]*183u+p[2]*19u+128u)/256u;
}
static inline unsigned brand_stroke_alpha(const uint8_t *pixel,unsigned backdrop)
{
    /* Reject actual transparency, cream-colored backdrop and bean/rim
       highlights. The antialiased original contours retain fractional alpha. */
    const unsigned luma=brand_luma(pixel);
    if(pixel[3]<224 || backdrop<65 || luma+8>=backdrop)return 0;
    unsigned value=(backdrop-luma-8)*255/(backdrop-46);
    return value>255?255:value;
}
static inline unsigned brand_cup_alpha(const uint8_t *art,unsigned x,unsigned y)
{
    if(!art||x>=BRAND_CUP_W||y>=BRAND_CUP_H)return 0;
    /* First atlas frame has precisely the cup and no steam. The cloud is a
       pale horizontal gradient, so use its real row luminance as reference. */
    const unsigned iy=BRAND_CUP_Y+y;
    const uint8_t *ref=brand_atlas_pixel(art,0,34,iy);
    return brand_stroke_alpha(brand_atlas_pixel(art,0,BRAND_CUP_X+x,iy),brand_luma(ref));
}
static inline unsigned brand_steam_alpha(const uint8_t *art,unsigned frame,unsigned x,unsigned y)
{
    if(!art||frame>=BRAND_ATLAS_FRAMES||x>=BRAND_STEAM_W||y>=BRAND_STEAM_H)return 0;
    /* At the rim limit the crop to the steam roots: no second copy of the
       bobbing cup rim may appear underneath the two curls. */
    const unsigned ix=BRAND_STEAM_X+x,iy=BRAND_STEAM_Y+y;
    if(iy>=66 && (ix<59 || ix>92))return 0;
    return brand_stroke_alpha(brand_atlas_pixel(art,frame,ix,iy),237);
}
typedef struct {unsigned first,second,blend;} BrandSteamPose;
static inline BrandSteamPose brand_steam_pose(uint64_t ms,bool reduce_motion)
{
    if(reduce_motion)return (BrandSteamPose){17,17,0};
    /* Grow and relax using the original drawn frames, no generic wisps,
       no abrupt wrap to an empty first frame. */
    unsigned t=(unsigned)(ms%2200u);
    if(t>1100)t=2200-t;
    unsigned frame=6+t/100u;
    return (BrandSteamPose){frame,frame<17?frame+1:17,(t%100u)*255/100u};
}
static inline unsigned brand_cup_fill(unsigned y,unsigned progress)
{
    if(y>=BRAND_CUP_H)return 0;
    if(progress>100)progress=100;
    const int level=(int)progress*BRAND_CUP_H-(int)(BRAND_CUP_H-1-y)*100;
    return level>=100?255:level<=0?0:(unsigned)level*255/100u;
}
