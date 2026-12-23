#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* Optional private PNG: use the visible bounding box and infer the fingertip
 * from the uppermost solid pixels. The caller bounds the image to 192x192. */
typedef struct { unsigned left,top,width,height,tip_x,tip_y; } PointerArtBounds;
static inline bool pointer_art_bounds(const uint8_t *rgba,unsigned width,unsigned height,PointerArtBounds *out)
{
    if(!rgba || !out || width<8 || height<8 || width>192 || height>192)return false;
    unsigned l=width,t=height,r=0,b=0,count=0;
    for(unsigned y=0;y<height;++y)for(unsigned x=0;x<width;++x) {
        if(rgba[((size_t)y*width+x)*4+3]<16)continue;
        if(x<l)l=x; if(y<t)t=y; if(x>r)r=x; if(y>b)b=y;
        ++count;
    }
    if(!count || r-l<4 || b-t<7 || count==(size_t)width*height)return false;
    unsigned tip_x=(l+r)/2,tip_y=t;
    for(unsigned y=t;y<=b;++y) {
        unsigned n=0,sum=0;
        for(unsigned x=l;x<=r;++x)if(rgba[((size_t)y*width+x)*4+3]>=148){sum+=x;++n;}
        if(n){tip_x=sum/n;tip_y=y;break;}
    }
    *out=(PointerArtBounds){l,t,r-l+1,b-t+1,tip_x-l,tip_y-t};
    return true;
}

/* Reference material for a private open-hand PNG: sample its actual ink, light
 * and shaded colors once when loaded. Indexed by luminance, not by blue hue
 * or position: the drmr pose retains its sculpted detail but not another
 * glove color. Interpolate missing tones. Alpha is taken from the target. */
static inline bool pointer_art_material(uint8_t ramp[256][4],const uint8_t *rgba,unsigned stride,PointerArtBounds b)
{
    uint32_t bins[256][4]={{0}};
    for(unsigned y=0;y<b.height;y++)for(unsigned x=0;x<b.width;x++){
        const uint8_t *p=rgba+4*((size_t)(y+b.top)*stride+x+b.left);
        const unsigned a=p[3];if(a<16)continue;
        const unsigned l=(77u*p[0]+150u*p[1]+29u*p[2]+128)>>8;
        for(unsigned j=0;j<3;j++)bins[l][j]+=(unsigned)p[j]*a;
        bins[l][3]+=a;
    }
    unsigned prev=256;
    for(unsigned i=0;i<256;i++){
        const unsigned wt=bins[i][3];if(!wt)continue;
        for(unsigned j=0;j<3;j++)ramp[i][j]=(uint8_t)((bins[i][j]+wt/2)/wt);
        ramp[i][3]=255;
        for(unsigned k=prev==256?0:prev+1;k<i;k++){
            for(unsigned j=0;j<3;j++)ramp[k][j]=prev==256?ramp[i][j]:
                (uint8_t)((ramp[prev][j]*(i-k)+ramp[i][j]*(k-prev)+(i-prev)/2)/(i-prev));
            ramp[k][3]=255;
        }
        prev=i;
    }
    if(prev==256)return false;
    for(unsigned i=prev+1;i<256;i++)for(unsigned j=0;j<4;j++)ramp[i][j]=ramp[prev][j];
    return true;
}

/* Neutral glove shading stays as authored; only saturated pixels get the
 * chosen theme. Mix by chroma, preserving highlights/shadows by luminance. */
static inline unsigned pointer_art_luma(unsigned r,unsigned g,unsigned b)
{
    return (77*r+150*g+29*b+128)>>8;
}
static inline unsigned pointer_art_shade(unsigned base,unsigned source_luma,unsigned tint_luma)
{
    if(source_luma>=tint_luma) {
        unsigned delta=source_luma-tint_luma,range=255-tint_luma;
        return range?base+(255-base)*delta/range:base;
    }
    return tint_luma?base*source_luma/tint_luma:base;
}
static inline uint32_t pointer_art_tint(const uint8_t *p,uint32_t accent)
{
    const unsigned r=p[0],g=p[1],b=p[2],a=p[3];
    if(!a)return 0;
    unsigned max=r>g?r:g;if(b>max)max=b;
    unsigned min=r<g?r:g;if(b<min)min=b;
    unsigned chroma=max-min;
    /* Gray fingers and antialiased neutral edge must never be painted flat. */
    if(chroma<=18)return (r<<24)|(g<<16)|(b<<8)|a;
    const unsigned luma=pointer_art_luma(r,g,b);
    const unsigned ar=accent>>24,ag=(accent>>16)&255u,ab=(accent>>8)&255u;
    const unsigned al=pointer_art_luma(ar,ag,ab);
    /* Use full recolor for saturated source pixels; transition smoothly. */
    unsigned mix=(chroma-18)*255u/54u;if(mix>255)mix=255;
    const unsigned rr=(r*(255-mix)+pointer_art_shade(ar,luma,al)*mix+127)/255;
    const unsigned gg=(g*(255-mix)+pointer_art_shade(ag,luma,al)*mix+127)/255;
    const unsigned bb=(b*(255-mix)+pointer_art_shade(ab,luma,al)*mix+127)/255;
    return (rr<<24)|(gg<<16)|(bb<<8)|a;
}
