#pragma once
#include <stdint.h>
#include <stdbool.h>

/* Shared scrollbar paint description. Rect is the unchanged viewport rail
 * geometry supplied by scroll_viewport.inc; no material can change its hits,
 * extent, axis or drag math. Each layer is bounded by the original box. */
enum { CC_SCROLL_AERO=0,CC_SCROLL_SOLID=1,CC_SCROLL_RETRO=2,CC_SCROLL_PENCIL=3,
       CC_SCROLL_PRINT=4,CC_SCROLL_MUSIC=5,CC_SCROLL_GLASS=6,CC_SCROLL_NEUTRAL=7 };
enum { CC_SCROLL_ROUND,CC_SCROLL_FLAT,CC_SCROLL_STEP,CC_SCROLL_GRAIN,CC_SCROLL_DOTS };
enum { CC_SCROLL_LAYERS=10 };
typedef struct { Rect box;uint32_t color;unsigned shape,radius; } CcScrollLayer;
typedef struct { CcScrollLayer layers[CC_SCROLL_LAYERS];unsigned count; } CcScrollPlan;
static inline unsigned cc_scroll_style(unsigned material,bool neutral_package){
    if(material==CC_SCROLL_PRINT||material==CC_SCROLL_MUSIC)
        return neutral_package?CC_SCROLL_NEUTRAL:material;
    return material==CC_SCROLL_GLASS||material<=CC_SCROLL_PENCIL?material:CC_SCROLL_NEUTRAL;
}
static inline uint32_t cc_scroll_mix(uint32_t a,uint32_t b,unsigned amount){
    uint32_t out=255;
    for(unsigned s=8;s<=24;s+=8)
        out|=((((a>>s&255u)*(255-amount)+(b>>s&255u)*amount+127)/255)&255u)<<s;
    return out;
}
static inline bool cc_scroll_dark(uint32_t c){
    return ((c>>24)*77+((c>>16)&255)*150+((c>>8)&255)*29)<128*256;
}
static inline void cc_scroll_add(CcScrollPlan *p,Rect r,uint32_t color,unsigned shape,unsigned radius){
    if(p->count<CC_SCROLL_LAYERS&&r.w>0&&r.h>0)
        p->layers[p->count++]=(CcScrollLayer){r,color,shape,radius};
}
static inline Rect cc_scroll_inset(Rect r,bool horizontal,int cross,int along){
    if(horizontal){r.x+=along;r.w-=2*along;r.y+=cross;r.h-=2*cross;}
    else{r.y+=along;r.h-=2*along;r.x+=cross;r.w-=2*cross;}
    return r;
}
static inline Rect cc_scroll_highlight(Rect r,bool horizontal,int offset,int length_pad){
    /* Thin, softly rounded line along the leading edge, fully inside body. */
    r=cc_scroll_inset(r,horizontal,0,length_pad);
    if(horizontal){r.y+=offset;r.h=1;}
    else{r.x+=offset;r.w=1;}
    return r;
}
static inline Rect cc_scroll_grip_mark(Rect r,bool horizontal,int shift){
    if(horizontal)return(Rect){r.x+r.w/2-1+shift,r.y+3,2,r.h-6};
    return(Rect){r.x+3,r.y+r.h/2-1+shift,r.w-6,2};
}
static inline bool cc_scroll_print_mark(int x,int y,int w,int h,bool horizontal){
    if(x<1||x>=w-1||y<1||y>=h-1)return false;
    const int along=horizontal?x:y,cross=horizontal?y:x;
    /* Screen-printed ink dots, alternating rows. Never random or animated. */
    return (along%5==1&&cross%3==1)||(along%5==3&&cross%3==2);
}
static inline CcScrollPlan cc_scroll_plan(unsigned material,bool neutral_package,
        uint32_t surface,uint32_t outline,uint32_t primary,uint32_t text,
        Rect track,Rect thumb,bool horizontal,bool hot){
    CcScrollPlan p={0};
    const unsigned style=cc_scroll_style(material,neutral_package);
    const bool dark=material==CC_SCROLL_MUSIC||cc_scroll_dark(surface);
    const uint32_t black=0x080b10ffu,white=0xffffffffu;
    const uint32_t rail=cc_scroll_mix(surface,outline,116);
    uint32_t grip_color=cc_scroll_dark(primary)?white:black;
    switch(style){
        case CC_SCROLL_AERO:
            cc_scroll_add(&p,track,cc_scroll_mix(surface,text,86),CC_SCROLL_ROUND,16);
            cc_scroll_add(&p,cc_scroll_inset(track,horizontal,1,2),cc_scroll_mix(surface,outline,56),CC_SCROLL_ROUND,16);
            cc_scroll_add(&p,thumb,primary,CC_SCROLL_ROUND,16);
            cc_scroll_add(&p,cc_scroll_highlight(thumb,horizontal,1,3),cc_scroll_mix(primary,white,108),CC_SCROLL_FLAT,1);
            break;
        case CC_SCROLL_SOLID:
            cc_scroll_add(&p,track,cc_scroll_mix(surface,outline,165),CC_SCROLL_FLAT,1);
            cc_scroll_add(&p,thumb,primary,CC_SCROLL_FLAT,1);
            break;
        case CC_SCROLL_RETRO:
            /* Stepped ends and hard inner ridge rather than rounded pills. */
            cc_scroll_add(&p,track,cc_scroll_mix(surface,text,134),CC_SCROLL_STEP,0);
            cc_scroll_add(&p,cc_scroll_inset(track,horizontal,1,1),cc_scroll_mix(surface,outline,66),CC_SCROLL_STEP,0);
            cc_scroll_add(&p,thumb,cc_scroll_mix(primary,text,86),CC_SCROLL_STEP,0);
            cc_scroll_add(&p,cc_scroll_inset(thumb,horizontal,1,1),primary,CC_SCROLL_STEP,0);
            break;
        case CC_SCROLL_PENCIL:
            cc_scroll_add(&p,track,rail,CC_SCROLL_GRAIN,16);
            cc_scroll_add(&p,thumb,primary,CC_SCROLL_GRAIN,16);
            break;
        case CC_SCROLL_PRINT:
            cc_scroll_add(&p,track,cc_scroll_mix(surface,outline,76),CC_SCROLL_FLAT,1);
            cc_scroll_add(&p,track,cc_scroll_mix(surface,text,136),CC_SCROLL_DOTS,0);
            cc_scroll_add(&p,thumb,primary,CC_SCROLL_FLAT,1);
            cc_scroll_add(&p,thumb,cc_scroll_mix(primary,grip_color,102),CC_SCROLL_DOTS,0);
            break;
        case CC_SCROLL_MUSIC:
            /* Dark neon channel and lit core. The selected package palette
             * supplies the genuine color; no fabricated spectrum or motion. */
            cc_scroll_add(&p,track,cc_scroll_mix(black,primary,82),CC_SCROLL_ROUND,16);
            cc_scroll_add(&p,cc_scroll_inset(track,horizontal,1,2),black,CC_SCROLL_ROUND,16);
            cc_scroll_add(&p,thumb,cc_scroll_mix(black,primary,178),CC_SCROLL_ROUND,16);
            cc_scroll_add(&p,cc_scroll_inset(thumb,horizontal,1,1),primary,CC_SCROLL_ROUND,16);
            cc_scroll_add(&p,cc_scroll_highlight(thumb,horizontal,2,4),cc_scroll_mix(primary,white,142),CC_SCROLL_FLAT,1);
            break;
        case CC_SCROLL_GLASS:
            /* Slim translucent-looking acrylic rail. The actual accent core
             * stays high-contrast even on a five-pixel idle track. */
            cc_scroll_add(&p,track,cc_scroll_mix(surface,outline,78),CC_SCROLL_ROUND,16);
            cc_scroll_add(&p,thumb,primary,CC_SCROLL_ROUND,16);
            cc_scroll_add(&p,cc_scroll_highlight(thumb,horizontal,0,3),cc_scroll_mix(primary,white,110),CC_SCROLL_FLAT,1);
            break;
        default:
            /* Opting out removes both special ink and package accent. Keep
             * the neutral rail legible against the effective light/dark UI. */
            cc_scroll_add(&p,track,dark?0x42464cffu:0xd1d5daffu,CC_SCROLL_ROUND,16);
            cc_scroll_add(&p,thumb,dark?0xbfc4caffu:0x59616bffu,CC_SCROLL_ROUND,16);
            grip_color=dark?black:white;
            break;
    }
    if(hot){
        const unsigned shape=style==CC_SCROLL_RETRO?CC_SCROLL_STEP:CC_SCROLL_FLAT;
        if(style==CC_SCROLL_PRINT||style==CC_SCROLL_MUSIC){
            cc_scroll_add(&p,cc_scroll_grip_mark(thumb,horizontal,-3),grip_color,shape,1);
            cc_scroll_add(&p,cc_scroll_grip_mark(thumb,horizontal,3),grip_color,shape,1);
        }else cc_scroll_add(&p,cc_scroll_grip_mark(thumb,horizontal,0),grip_color,shape,1);
    }
    return p;
}
/* A crisp, two-step capsule. Fill the same axis-aligned rectangles through
 * the CPU and GPU routes; exact bounds never exceed the original box. */
static inline unsigned cc_scroll_step(Rect r,bool horizontal,Rect out[3]){
    if((horizontal?r.w:r.h)<5||(horizontal?r.h:r.w)<3){out[0]=r;return 1;}
    if(horizontal){
        out[0]=(Rect){r.x+1,r.y,r.w-2,r.h};
        out[1]=(Rect){r.x,r.y+1,1,r.h-2};
        out[2]=(Rect){r.x+r.w-1,r.y+1,1,r.h-2};
    }else{
        out[0]=(Rect){r.x,r.y+1,r.w,r.h-2};
        out[1]=(Rect){r.x+1,r.y,r.w-2,1};
        out[2]=(Rect){r.x+1,r.y+r.h-1,r.w-2,1};
    }
    return 3;
}
