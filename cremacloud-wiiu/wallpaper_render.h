#pragma once
/*
 * Theme-adaptive wallpaper sampler. Wallpapers are original vector-style
 * patterns, not external images. One raster per preference key is cached by
 * the canvas; the same sampler fills the thumbnail previews. Positions are
 * normalized to the GamePad's native 854x480 drawing space.
 */
#include <stdint.h>
#include <stdbool.h>
#include <stdlib.h>
#include <math.h>
#include "appearance_theme.h"

typedef struct { uint32_t tone[256]; } WallpaperColors;
static inline int wallpaper_abs(int a){return a<0?-a:a;}
static inline int wallpaper_clamp(int a,int lo,int hi){return a<lo?lo:a>hi?hi:a;}
/* A smooth integer periodic waveform, period 256, in -128..128. */
static inline int wallpaper_wave(int x){
    unsigned u=(unsigned)x&255u;
    int d=(int)(u&127u);int n=(d*(128-d)+15)/32;
    return u<128?n:-n;
}
static inline uint32_t wallpaper_hash(unsigned x,unsigned y){
    uint32_t h=(uint32_t)x*0x9E3779B1u^(uint32_t)y*0x85EBCA77u;
    h^=h>>16;h*=0x7FEB352Du;h^=h>>15;return h;
}
/* Set coverage of a softly antialiased circle or elliptical outline using
   squared distance. No floating-point/pixel math or square roots. */
static inline int wallpaper_band(int dist2,int radius,int width){
    int radius2=radius*radius,d=wallpaper_abs(dist2-radius2);
    return 255-wallpaper_clamp((d*255)/(radius*width+1),0,255);
}
static inline int wallpaper_mod_distance(int x,int period){
    int d=x%period;if(d<0)d+=period;return d<period-d?d:period-d;
}
/* Positive modulo and floor cell number, including negative overscan. */
static inline int wallpaper_wrap(int n,int period){int u=n%period;return u<0?u+period:u;}
static inline int wallpaper_cell(int n,int period){return (n-wallpaper_wrap(n,period))/period;}
enum { DECO_PITCH_X=112,DECO_PITCH_Y=144,FOLD_PITCH_X=190,FOLD_PITCH_Y=126 };
/* Continuous Art Deco ogees: two mirrored periodic ribbons, with three
 * parallel strands each. Unlike cell-local semicircles, each strand exists
 * for EVERY y and passes through crossings without a row clipping boundary.
 * The periodic bend is interpolated in Q4 to keep the fine lines smooth. */
static inline int wallpaper_deco_bend(int y){
    const int ph=wallpaper_wrap(y,DECO_PITCH_Y)*256;
    const int i=ph/DECO_PITCH_Y,f=ph%DECO_PITCH_Y;
    const int w=wallpaper_wave(i)*(DECO_PITCH_Y-f)+wallpaper_wave(i+1)*f;
    return w*(32*16)/(128*DECO_PITCH_Y);
}
static inline int wallpaper_deco_ribbon(int x,int y,bool mirror){
    const int bend=wallpaper_deco_bend(y);
    /* The mirrored family has the same periodic anchor. */
    return wallpaper_mod_distance(x*16+(mirror?bend:-bend),DECO_PITCH_X*16);
}
static inline unsigned wallpaper_deco_lattice(int x,int y){
    int intensity=68;
    for(unsigned family=0;family<2;family++){
        const int d=wallpaper_deco_ribbon(x,y,family!=0);
        /* Main contour with a narrower inlaid parallel strand on either side.
         * Combine by maximum, never add intersection brightness twice. */
        int fine=wallpaper_clamp(255-wallpaper_abs(d-10*16)*12,0,255);
        int line=wallpaper_clamp(255-d*11,0,255);
        int candidate=68+(d<10*16?20:0);
        int hi=68+fine*111/255;if(hi>candidate)candidate=hi;
        hi=68+line*179/255;if(hi>candidate)candidate=hi;
        if(candidate>intensity)intensity=candidate;
    }
    return (unsigned)intensity;
}
/* Folded paper is a true diamond lattice. Rotated coordinates identify
 * alternating folded and flat diamonds; the crease splits each folded
 * diamond into two subtly different triangular faces. Every shared edge
 * has the same line on either side, including at negative coordinates. */
static inline unsigned wallpaper_folded_paper(int x,int y){
    const int period=FOLD_PITCH_X*FOLD_PITCH_Y;
    const int a=FOLD_PITCH_Y*x+FOLD_PITCH_X*y,b=FOLD_PITCH_Y*x-FOLD_PITCH_X*y;
    const int u=wallpaper_wrap(a,period),v=wallpaper_wrap(b,period);
    const int edge_u=u<period-u?u:period-u,edge_v=v<period-v?v:period-v;
    const int edge=edge_u<edge_v?edge_u:edge_v;
    const bool fold=((wallpaper_cell(a,period)+wallpaper_cell(b,period))%2)!=0;
    int value=97;
    if(fold){
        const int crease=u+v-period;
        value=crease<0?148:196;
        /* Slight light falloff gives the two paper faces a physical fold. */
        value+=(8*wallpaper_abs(crease))/period;
    }
    /* A soft one-pixel bevel joins the diamond faces along the same ridge. */
    if(edge<190)value=(186*(190-edge)+value*edge)/190;
    return (unsigned)value;
}
static inline unsigned wallpaper_pattern(unsigned id,int x,int y)
{
    int m=128;
    switch(id){
    case WALLPAPER_BEANS:{
        int row=y/94,xx=(x+(row%2)*59)%118-59,yy=y%94-47;
        int u=xx+yy,v=xx-yy;
        int d=u*u+2*v*v;
        if(d<1600) {
            m=wallpaper_clamp(238-(d*31)/1600,0,255);
            int crease=wallpaper_abs(v-wallpaper_wave(u*5)/25);
            if(crease<4)m=38+crease*32;
        }else if(d<1850)m=128+(1850-d)*75/250;
        else m=54+(x+y)%8;
        break;}

    case WALLPAPER_GRID:{
        const int gx=wallpaper_mod_distance(x,56),gy=wallpaper_mod_distance(y,56);
        const int majorx=wallpaper_mod_distance(x,168),majory=wallpaper_mod_distance(y,168);
        m=54;
        if(majorx<=1||majory<=1)m=237;
        else if(gx<=1||gy<=1)m=180;
        if(gx<5&&gy<5&&gx+gy<7)m=255;
        break;}
    case WALLPAPER_PAPER:{
        uint32_t h=wallpaper_hash((unsigned)x,(unsigned)y);
        int grain=(int)(h&31u)-15;
        /* Subtle broad handmade paper streaks and fibre flecks. */
        m=78+wallpaper_wave(x/3+y/2)/4+wallpaper_wave(x/7-y/3)/6+grain;
        if((h&2047u)==0)m=186;
        break;}
    case WALLPAPER_STARS:{
        int sx=x%73,sy=y%67;
        uint32_t seed=wallpaper_hash((unsigned)(x/73),(unsigned)(y/67));
        int dx=sx-(12+(int)(seed&47u)),dy=sy-(12+(int)((seed>>8)&39u));
        int d=dx*dx+dy*dy;
        m=113+wallpaper_wave(x/4+y/5)/6+wallpaper_wave(y/4)/8;
        if(d<6)m=5;
        else if(d<14)m=113*(d-6)/8;
        if((seed&3u)==0&&((wallpaper_abs(dx)<=1&&wallpaper_abs(dy)<7)||(wallpaper_abs(dy)<=1&&wallpaper_abs(dx)<7)))m=10;
        if((wallpaper_hash((unsigned)x,(unsigned)y)&1023u)==0)m=11;
        break;}


    case WALLPAPER_DECO:return wallpaper_deco_lattice(x,y);
    case WALLPAPER_FOLDED_PAPER:return wallpaper_folded_paper(x,y);
    case WALLPAPER_MOUNTAINS:{
        const int a=196+(wallpaper_wave(x/2+27)*60)/128+(wallpaper_wave(x+13)*20)/128;
        const int b=278+(wallpaper_wave(x*2/3+100)*67)/128+(wallpaper_wave(x*2)*15)/128;
        const int c=365+(wallpaper_wave(x/2+183)*53)/128+(wallpaper_wave(x)*16)/128;
        m=32+y/14;
        if(y>=a)m=126;
        if(y>=b)m=184;
        if(y>=c)m=237;
        /* Keep the sky quiet; the three overlapping hill silhouettes provide depth. */
        break;}

    case WALLPAPER_BUBBLES:{
        int row=y/130,dx=(x+(row&1)*75)%150-75,dy=y%130-65;
        uint32_t s=wallpaper_hash((unsigned)((x+(row&1)*75)/150),(unsigned)row);
        int r=30+(int)(s&19u);int d=dx*dx+dy*dy;
        m=65;
        int ring=wallpaper_band(d,r,6);
        if(d<r*r)m=103+(r*r-d)*31/(r*r);
        m=wallpaper_clamp(m+ring*2/3,0,255);
        int e=(dx-58)*(dx-58)+(dy+43)*(dy+43);
        m=wallpaper_clamp(m+wallpaper_band(e,12,5)/2,0,255);
        break;}
    case WALLPAPER_CONTOURS:{
        int a=x+wallpaper_wave(y/2)*3/4+wallpaper_wave(x/3+y)*2/5;
        int b=y+wallpaper_wave(x/2+67)*2/3;
        int d=wallpaper_mod_distance(a/2+b,44);
        m=73+(int)(b&31);
        if(d<4)m=238-d*35;
        break;}
    case WALLPAPER_CUPS:{
        /* Repeated hand-drawn cup line art: open top, rounded handle and saucer. */
        int row=y/160,dx=(x+(row&1)*112)%224-112,dy=y%160-80;
        int bowl=dx+7;
        m=62;
        if(dy>=-6&&dy<=25){
            int edge=31-(dy+6)*(dy+6)/128;
            if(wallpaper_abs(wallpaper_abs(bowl)-edge)<=2)m=218;
            if(dy>=23 && wallpaper_abs(bowl)<=edge)m=218;
        }
        if(dy>=-10&&dy<=-4&&wallpaper_abs(bowl)<=31){
            int top=bowl*bowl*16/(31*31)+(dy+8)*(dy+8);
            if(wallpaper_abs(top-16)<=9)m=207;
        }
        int handle=(dx-28)*(dx-28)+(dy-5)*(dy-5);
        if(dx>24)m=wallpaper_clamp(m+wallpaper_band(handle,12,5)*3/5,0,255);
        if(dy>=29&&dy<=31&&wallpaper_abs(dx+7)<42)m=190;
        if(dy<-13&&dy>-43&&wallpaper_abs(dx+15-wallpaper_wave(dy*8)/22)<=1)m=183;
        if(dy<-16&&dy>-37&&wallpaper_abs(dx+1-wallpaper_wave(dy*8+65)/26)<=1)m=183;
        break;}
    case WALLPAPER_LEAVES:{
        /* A graceful branch with paired tapering leaves and a single central vein. */
        int row=y/140,dx=(x+(row&1)*87)%174-87,dy=y%140-70;
        int u=(dx+dy)/2,v=(dx-dy)/2;
        m=60;
        if(wallpaper_abs(v)<2&&wallpaper_abs(u)<43)m=211;
        for(int k=-1;k<=1;k++){
            int shift=k*24,side=k&1?-1:1;
            /* The ellipse is slightly tilted away from the twig, with a tapered end. */
            int a=u-shift-v*side/2,b=v*side-15;
            int d=a*a*3+b*b*2;
            if(d<490 && v*side>1){
                m=146+(490-d)*39/490;
                if(wallpaper_abs(a)<2)m=235;
            }
            a=u-shift+2+v*side/2;b=-v*side-15;
            d=a*a*3+b*b*2;
            if(d<440 && v*side<-1){
                m=146+(440-d)*39/440;
                if(wallpaper_abs(a)<2)m=235;
            }
        }
        break;}
    default: m=(y*160)/479+40;break;
    }
    return (unsigned)wallpaper_clamp(m,0,255);
}
/* Calculate perceptual contrast only while building a 256-entry palette, not
   per pixel. Candidate highlight/accent tones are confined to the WCAG-safe
   range for all foreground colors used over the app's exposed wallpaper. */
static inline double wallpaper_luminance(uint32_t c){
    const double weights[3]={0.2126,0.7152,0.0722};double lum=0;
    for(unsigned i=0;i<3;i++){
        double x=(double)((c>>(24-i*8))&255u)/255.0;
        lum+=weights[i]*(x<=0.04045?x/12.92:pow((x+.055)/1.055,2.4));
    }
    return lum;
}
static inline double wallpaper_contrast(double a,double b){return a>b?(a+.05)/(b+.05):(b+.05)/(a+.05);}
static inline bool wallpaper_tone_safe(uint32_t color,const double foreground[4]){
    double v=wallpaper_luminance(color);
    for(unsigned i=0;i<4;i++)if(wallpaper_contrast(v,foreground[i])<4.5)return false;
    return true;
}
static inline void wallpaper_colors_level(WallpaperColors *colors,const Palette *p,bool dark,unsigned intensity){
    const double foreground[4]={wallpaper_luminance(p->text),wallpaper_luminance(p->secondary),wallpaper_luminance(p->primary),wallpaper_luminance(p->success)};
    uint32_t low=appearance_mix_tone(p->base,dark?appearance_shadow_cast(p->primary,true):p->surface,decor_scale(dark?86:165,intensity));
    if(!wallpaper_tone_safe(low,foreground))low=p->base;
    uint32_t high=p->base;
    /* Curve can use more chroma when the actual palette affords it. */
    for(int a=(int)decor_scale(72,intensity);a>0;a-=4){
        uint32_t c=appearance_mix_tone(p->base,p->primary,a);
        if(wallpaper_tone_safe(c,foreground)){high=c;break;}
    }
    for(unsigned i=0;i<256;i++){
        uint32_t c=i<128?appearance_mix_tone(low,p->base,i*255/127):appearance_mix_tone(p->base,high,(i-128)*255/127);
        colors->tone[i]=wallpaper_tone_safe(c,foreground)?c:p->base;
    }
}
static inline void wallpaper_colors(WallpaperColors *colors,const Palette *p,bool dark){wallpaper_colors_level(colors,p,dark,DECOR_NORMAL);}
static inline unsigned wallpaper_tone_at(unsigned id,int x,int y,bool dark){
    unsigned tone=wallpaper_pattern(id,x,y);
    return id==WALLPAPER_STARS && dark?255-tone:tone;
}
static inline void wallpaper_raster_level(uint32_t *out,int w,int h,unsigned id,const Palette *p,bool dark,unsigned intensity)
{
    if(!out||w<=0||h<=0)return;
    WallpaperColors colors;wallpaper_colors_level(&colors,p,dark,intensity);
    const bool thumb=w<200 && h<130;
    for(int y=0;y<h;y++)for(int x=0;x<w;x++){
        unsigned tone;
        if(thumb){
            /* Four subpixel samples prevent the thin line patterns vanishing at
               thumbnail scale. Only the cached thumbnail path supersamples. */
            int xa=(x*4+1)*854/(w*4),xb=(x*4+3)*854/(w*4);
            int ya=(y*4+1)*480/(h*4),yb=(y*4+3)*480/(h*4);
            tone=(wallpaper_tone_at(id,xa,ya,dark)+wallpaper_tone_at(id,xb,ya,dark)+
                  wallpaper_tone_at(id,xa,yb,dark)+wallpaper_tone_at(id,xb,yb,dark)+2)/4;
        }else tone=wallpaper_tone_at(id,x*854/w,y*480/h,dark);
        out[y*w+x]=colors.tone[tone];
    }
}

static inline void wallpaper_raster(uint32_t *out,int w,int h,unsigned id,const Palette *p,bool dark){wallpaper_raster_level(out,w,h,id,p,dark,DECOR_NORMAL);}
