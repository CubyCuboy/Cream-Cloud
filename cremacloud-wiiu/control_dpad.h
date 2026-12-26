#pragma once
#include <stdint.h>
#include "input_preferences.h"

/* Independently authored controller glyphs. Sample at 4x per axis instead
 * of rotating a small bitmap; every direction has the identical geometry
 * and anti-alias coverage. Coordinates use 8 subunits per logical pixel. */
enum { DPAD_SIDE=22, DPAD_SS=4, DPAD_SAMPLE_HALF=DPAD_SIDE*DPAD_SS-1 };
typedef enum {
    DPAD_CLEAR, DPAD_RIM, DPAD_FACE, DPAD_BEVEL, DPAD_ACTIVE, DPAD_ARROW,
    DPAD_PART_COUNT
} DpadPart;
static inline int dpad_abs(int n){return n<0?-n:n;}
static inline int dpad_min(int a,int b){return a<b?a:b;}

static inline bool dpad_box(int x,int y,int rx,int ry,int corner)
{
    x=dpad_abs(x);y=dpad_abs(y);
    if(x>rx || y>ry)return false;
    int a=x>rx-corner?x-(rx-corner):0,b=y>ry-corner?y-(ry-corner):0;
    return a*a+b*b<=corner*corner;
}

/* Canonical down-facing arm. No floating point and exact quarter turns on
 * a centered even-size sample grid. */
static inline void dpad_to_down(PadButton direction,int x,int y,int *u,int *v)
{
    switch(direction) {
        case PAD_LEFT:*u=y;*v=-x;break;
        case PAD_RIGHT:*u=-y;*v=x;break;
        case PAD_UP:*u=-x;*v=-y;break;
        default:*u=x;*v=y;break;
    }
}
static inline bool dpad_down_triangle(int u,int v,int center)
{
    /* A short, broad engraved triangle (pointing out toward the edge). */
    v-=center;
    return v>=-16 && v<=16 && dpad_abs(u)<=(17-v)/2+2;
}
static inline DpadPart dpad_nintendo_part(PadButton direction,int x,int y)
{
    /* Same familiar joined cross from the existing down glyph. Only the
     * highlighted arm and its triangle rotate. */
    if(!dpad_box(x,y,32,80,13) && !dpad_box(x,y,80,32,13))return DPAD_CLEAR;
    if(!dpad_box(x,y,24,72,8) && !dpad_box(x,y,72,24,8))return DPAD_RIM;
    int u,v;dpad_to_down(direction,x,y,&u,&v);
    if(dpad_box(u,v-48,24,24,7)) {
        return dpad_down_triangle(u,v,48)?DPAD_ARROW:DPAD_ACTIVE;
    }
    if(dpad_box(x,y,23,23,8))return DPAD_BEVEL;
    return DPAD_FACE;
}

/* The four independent Sony direction keys are pentagonal, with their
 * narrow tips pointing toward the empty center. Do not join them with a
 * fake central key or a surrounding square. */
static inline bool dpad_sony_piece(int u,int v,int inset)
{
    if(v<11+inset || v>78-inset)return false;
    int half=dpad_min(28-inset,(v-(11+inset))*3/4+1);
    const int chamfer=v-(69-inset);
    if(chamfer>0)half-=chamfer/2;
    return half>=0 && dpad_abs(u)<=half;
}
static inline DpadPart dpad_sony_part(PadButton selected,int x,int y)
{
    for(PadButton direction=PAD_LEFT;direction<=PAD_DOWN;++direction) {
        int u,v;dpad_to_down(direction,x,y,&u,&v);
        if(!dpad_sony_piece(u,v,0))continue;
        if(!dpad_sony_piece(u,v,7))return DPAD_RIM;
        if(direction==selected)
            return dpad_down_triangle(u,v,51)?DPAD_ARROW:DPAD_ACTIVE;
        /* Outer bevel has its own muted color and preserves the gap. */
        return v>=68?DPAD_BEVEL:DPAD_FACE;
    }
    return DPAD_CLEAR;
}

static inline bool dpad_xbox_octagon(int x,int y,int inset)
{
    x=dpad_abs(x);y=dpad_abs(y);
    return x<=80-inset && y<=80-inset && x+y<=117-inset*2;
}
static inline DpadPart dpad_xbox_part(PadButton selected,int x,int y)
{
    /* Series hybrid silhouette: faceted/octagonal disc with a shallow
     * cross, diagonals visibly recessed rather than four Sony pieces. */
    if(!dpad_xbox_octagon(x,y,0))return DPAD_CLEAR;
    if(!dpad_xbox_octagon(x,y,6))return DPAD_RIM;
    int u,v;dpad_to_down(selected,x,y,&u,&v);
    if(v>=19 && v<=74 && dpad_abs(u)<=dpad_min(29,v-10)) {
        return dpad_down_triangle(u,v,52)?DPAD_ARROW:DPAD_ACTIVE;
    }
    x=dpad_abs(x);y=dpad_abs(y);
    if(x<=26 || y<=26)return (x<=26 && y<=26)?DPAD_BEVEL:DPAD_FACE;
    return DPAD_BEVEL;
}
static inline DpadPart dpad_part(ControllerStyle style,PadButton direction,int x,int y)
{
    if(direction<PAD_LEFT || direction>PAD_DOWN)return DPAD_CLEAR;
    if(style==CONTROL_PS4)return dpad_sony_part(direction,x,y);
    if(style==CONTROL_XBOX)return dpad_xbox_part(direction,x,y);
    return dpad_nintendo_part(direction,x,y);
}

/* Theme owns every role. RGBA8888 with an antialiased straight-alpha edge;
 * average color only across covered samples, avoiding dark edge fringes. */
static inline uint32_t dpad_pixel(ControllerStyle style,PadButton direction,
                                  unsigned x,unsigned y,const uint32_t colors[DPAD_PART_COUNT])
{
    if(x>=DPAD_SIDE || y>=DPAD_SIDE)return 0;
    unsigned a=0,r=0,g=0,b=0;
    for(unsigned sy=0;sy<DPAD_SS;++sy)for(unsigned sx=0;sx<DPAD_SS;++sx) {
        const int xx=(int)((x*DPAD_SS+sx)*2)-DPAD_SAMPLE_HALF;
        const int yy=(int)((y*DPAD_SS+sy)*2)-DPAD_SAMPLE_HALF;
        const DpadPart part=dpad_part(style,direction,xx,yy);
        if(part==DPAD_CLEAR)continue;
        const uint32_t c=colors[part];
        ++a;r+=c>>24;g+=(c>>16)&255u;b+=(c>>8)&255u;
    }
    return a?((r/a)<<24)|((g/a)<<16)|((b/a)<<8)|(a*255/(DPAD_SS*DPAD_SS)):0;
}

/* 1.8s smooth alternating emphasis. Arrowheads remain visible at all times. */
static inline unsigned cc_axis_glow(unsigned ms,unsigned lower){
    unsigned t=(ms%1800u+(lower?900u:0u))%1800u;
    unsigned d=t>900?1800-t:t,u=d*255u/900u;
    return 24u+((u*u*(765u-2u*u))/255u)*174u/(255u*255u);
}
static inline unsigned cc_axis_mask(ControllerStyle style,unsigned x,unsigned y){
    if(x>=DPAD_SIDE || y>=DPAD_SIDE)return 0;
    unsigned n=0;
    for(unsigned sy=0;sy<DPAD_SS;sy++)for(unsigned sx=0;sx<DPAD_SS;sx++){
        int xx=(int)((x*DPAD_SS+sx)*2)-DPAD_SAMPLE_HALF;
        int yy=(int)((y*DPAD_SS+sy)*2)-DPAD_SAMPLE_HALF;
        n+=dpad_part(style,y<DPAD_SIDE/2?PAD_UP:PAD_DOWN,xx,yy)==DPAD_ACTIVE;
    }
    return n*255/(DPAD_SS*DPAD_SS);
}
