#pragma once
#include "wallpaper_options.h"
#include <stdlib.h>
#include <stdbool.h>
/* Shared native motif sampler for the approved new container designs.
 * Input is the decoration rectangle, not the card; zero coverage outside.
 * The renderer owns the theme pigments, fade and clip. No raster allocation,
 * floating point or texture work is needed for the panel decoration. */
static inline int panel_pattern_min(int a,int b){return a<b?a:b;}
static inline int panel_pattern_mod(int n,int period){int x=n%period;return x<0?x+period:x;}
static inline unsigned panel_pattern_band(int d,int limit){
    d=abs(d);return d>=limit?0u:(unsigned)((limit-d)*255/limit);
}
static inline unsigned panel_pattern_max(unsigned a,unsigned b){return a>b?a:b;}
/* Return nearest complete motif column; partial petals/feathers at a card
 * edge would look like a rendering defect, so suppress that column. */
static inline bool panel_pattern_column(int x,int w,int pitch,int shift,int extent,int *dx)
{
    *dx=panel_pattern_mod(x+pitch/2+shift,pitch)-pitch/2;
    const int center=x-*dx;
    return center-extent>=0 && center+extent<w;
}
static inline unsigned panel_new_pattern_coverage(unsigned id,int x,int y,int w,int h){
    if(id<PANEL_PATTERN_HERRINGBONE||id>=PANEL_PATTERN_COUNT||x<0||x>=w||y<0||y>=h||h<8)return 0;
    const int up=h-1-y;
    if(id==PANEL_PATTERN_HERRINGBONE){
        /* Delicate paired chevrons. Every neighbouring tooth joins its next
         * exactly; the bottom-most repeat is complete even on a small card. */
        const int dx=x%24,amp=panel_pattern_min(6,(h-3)/2);
        const int peak=(dx<12?dx:24-dx)*amp/12;
        const int step=16;
        int d=panel_pattern_mod(up-peak-1,step);
        if(d>step/2)d=step-d;
        unsigned line=panel_pattern_band(d*4,5);
        d=panel_pattern_mod(up-peak-4,step);if(d>step/2)d=step-d;
        return panel_pattern_max(line,panel_pattern_band(d*4,5)*144/255);
    }
    if(id==PANEL_PATTERN_MEANDER){
        const int dx=x%24,amp=panel_pattern_min(8,h-3),dy=up%18;
        /* A single continuous stepped path, drawn with shared corner pixels. */
        bool hline=dy==(dx<12?amp+1:1);
        bool vline=dx%12==0&&dy>=1&&dy<=amp+1;
        return hline||vline?255u:0;
    }
    if(id==PANEL_PATTERN_LINEN){
        /* Alternating woven stitches, deliberately not a dense grid. */
        const int col=x/7,row=up/5;
        bool warp=x%7==2&&panel_pattern_mod(up+(col%2)*4,10)<6;
        bool weft=up%5==1&&panel_pattern_mod(x+(row%2)*4,9)<6;
        return warp?255u:weft?138u:0u;
    }
    if(id==PANEL_PATTERN_ROSETTES){
        /* Four individually rounded petals and a small center. Scale the
         * whole flower to fit the available footer; complete circles only. */
        const int rad=panel_pattern_min(5,(h-3)/4);
        if(rad<2)return 0;
        const int petal=rad+1,ext=petal+rad;
        const int step=2*ext+6,row=up/step,center=ext+row*step;
        if(center+ext>=h)return 0;
        int dx;if(!panel_pattern_column(x,w,36,(row%2)*18,ext,&dx))return 0;
        const int dy=up-center;
        if(abs(dx)>ext||abs(dy)>ext)return 0;
        unsigned mark=0;
        const int ox[4]={petal,-petal,0,0},oy[4]={0,0,petal,-petal};
        for(unsigned i=0;i<4;i++){
            const int a=dx-ox[i],b=dy-oy[i];
            unsigned cov=panel_pattern_band(a*a+b*b-rad*rad,rad+1);
            mark=panel_pattern_max(mark,cov);
        }
        if(dx*dx+dy*dy<=2)mark=panel_pattern_max(mark,150u);
        return mark;
    }
    /* Paired feather arcs, light and fine as in the approved reference.
     * The motifs are based at the lower edge and have tapered arc ends. */
    const int ry=panel_pattern_min(8,h-3),rx=12,row=up/17,foot=2+row*17;
    if(foot+ry>=h||up<foot||up>foot+ry)return 0;
    int dx;if(!panel_pattern_column(x,w,34,0,rx,&dx))return 0;
    const int dy=up-foot;if(abs(dx)>rx)return 0;
    const int d=dx*dx*ry*ry+dy*dy*rx*rx-rx*rx*ry*ry;
    unsigned outer=panel_pattern_band(d,rx*ry*(rx+ry)*3/4);
    const int sx=rx-3,sy=ry-2;
    const int e=dx*dx*sy*sy+dy*dy*sx*sx-sx*sx*sy*sy;
    unsigned inner=panel_pattern_band(e,sx*sy*(sx+sy)*3/4)*150/255;
    const unsigned tip=(unsigned)(rx-abs(dx))*255u/(unsigned)rx;
    if(tip<80)outer=outer*tip/80;
    return panel_pattern_max(outer,inner);
}
