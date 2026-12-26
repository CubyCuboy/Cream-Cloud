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
/* Keep both original flame-shaped curls from the final Welcome frame.
 * Instead of growing and reversing the whole logo, bend and breathe the
 * curls continuously: the root at the cup rim is fixed and a wave moves
 * upwards, changing the taper/tip. 48 cached native-size masks at 30Hz,
 * and one unmodified source mask for reduced motion. */
enum { BRAND_FLAME_FRAMES=48, BRAND_FLAME_STILL=48, BRAND_FLAME_TOTAL=49,
       BRAND_FLAME_COLS=7, BRAND_FLAME_MS=1600 };
static inline int brand_flame_wave(unsigned phase)
{
    static const int16_t wave[BRAND_FLAME_FRAMES]={0,33,66,98,128,156,181,203,222,237,247,254,256,254,247,237,222,203,181,156,128,98,66,33,0,-33,-66,-98,-128,-156,-181,-203,-222,-237,-247,-254,-256,-254,-247,-237,-222,-203,-181,-156,-128,-98,-66,-33};
    return wave[phase%BRAND_FLAME_FRAMES];
}
static inline unsigned brand_steam_pose(uint64_t ms,bool reduce_motion)
{
    if(reduce_motion)return BRAND_FLAME_STILL;
    return (unsigned)(ms%BRAND_FLAME_MS)*BRAND_FLAME_FRAMES/BRAND_FLAME_MS;
}
static inline unsigned brand_steam_sample(const uint8_t *original,int x,int y)
{
    if(x<0||x>=BRAND_STEAM_W||y<0||y>=BRAND_STEAM_H)return 0;
    return original[(size_t)y*BRAND_STEAM_W+x];
}
static inline unsigned brand_steam_bilinear(const uint8_t *original,int xq,int yq)
{
    const int x=xq>=0?xq/256:(xq-255)/256,y=yq>=0?yq/256:(yq-255)/256;
    const unsigned fx=(unsigned)(xq-x*256),fy=(unsigned)(yq-y*256);
    const unsigned a=brand_steam_sample(original,x,y)*(256-fx)+brand_steam_sample(original,x+1,y)*fx;
    const unsigned b=brand_steam_sample(original,x,y+1)*(256-fx)+brand_steam_sample(original,x+1,y+1)*fx;
    return (a*(256-fy)+b*fy+32768u)/65536u;
}
static inline unsigned brand_flame_alpha(const uint8_t *original,unsigned frame,unsigned x,unsigned y)
{
    if(!original||x>=BRAND_STEAM_W||y>=BRAND_STEAM_H)return 0;
    if(frame==BRAND_FLAME_STILL)return original[(size_t)y*BRAND_STEAM_W+x];
    frame%=BRAND_FLAME_FRAMES;
    const int below=BRAND_STEAM_H-1-(int)y;
    const int z=below*256/(BRAND_STEAM_H-1);
    /* Anchor the rim. Each later row receives the same bend later,
       so the motion runs ONLY upwards, not a backtracking grow/shrink. */
    const unsigned lag=(unsigned)(z*20/256);
    const unsigned phase=(frame+BRAND_FLAME_FRAMES-lag)%BRAND_FLAME_FRAMES;
    const int wave=brand_flame_wave(phase),ripple=brand_flame_wave(phase*2u+9u);
    const int envelope=z*(128+z/2)/256;
    const int sway=envelope*(6*wave+2*ripple)/256;
    const int width=256+envelope*(18*wave+7*ripple)/65536;
    const int height=234+brand_flame_wave(frame+11)*13/256+brand_flame_wave(frame*2u+3u)*5/256;
    const int center=20*256;
    /* Inverse sample the two real curls together: preserve their shape
       and spacing while rolling their edges and tapering their tips. */
    const int sx=center+(((int)x*256-center-sway)*256)/width;
    const int sy=(BRAND_STEAM_H-1)*256-below*65536/height;
    return brand_steam_bilinear(original,sx,sy);
}
static inline unsigned brand_cup_fill(unsigned y,unsigned progress)
{
    if(y>=BRAND_CUP_H)return 0;
    if(progress>100)progress=100;
    const int level=(int)progress*BRAND_CUP_H-(int)(BRAND_CUP_H-1-y)*100;
    return level>=100?255:level<=0?0:(unsigned)level*255/100u;
}
