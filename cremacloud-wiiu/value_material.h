#pragma once
#include "scroll_material.h"

/* Value rails and scrollbars share the exact material paint vocabulary. The
 * centre of the thumb is always the real value coordinate (including both
 * endpoints); material decorations never change the interactive range. */
typedef struct {CcScrollPlan rail,value;Rect thumb;int at;} CcValuePlan;
static inline int cc_value_at(Rect track,uint64_t value,uint64_t maximum){
    if(track.w<=0||!maximum)return 0;
    if(value>=maximum)return track.w;
    /* Playback duration/value are 32-bit, and the viewport width is bounded. */
    return (int)(value*(uint64_t)track.w/maximum);
}
static inline Rect cc_value_inset(Rect r,int n){return(Rect){r.x+n,r.y+n,r.w-2*n,r.h-2*n};}
static inline CcValuePlan cc_value_plan(unsigned material,uint32_t surface,uint32_t outline,
        uint32_t tone,uint32_t text,Rect track,int at,bool focus,bool compact,bool knob){
    CcValuePlan p={0};
    if(track.w<=0||track.h<=0)return p;
    if(at<0)at=0;if(at>track.w)at=track.w;p.at=at;
    const int cy=track.y+track.h/2,h=compact?4:focus?9:6;
    const int side=compact?8:focus?18:13;
    Rect rail={track.x,cy-h/2,track.w,h},fill={rail.x,rail.y,at,rail.h};
    p.thumb=(Rect){track.x+at-side/2,cy-side/2,side,side};
    Rect th=p.thumb;const uint32_t white=0xffffffffu,black=0x080b10ffu;
    const uint32_t ridge=cc_scroll_mix(surface,text,112),lip=cc_scroll_mix(tone,white,100);
    const unsigned style=cc_scroll_style(material,false);
    CcScrollPlan *r=&p.rail,*v=&p.value;
    switch(style){
    case CC_SCROLL_AERO:
        cc_scroll_add(r,rail,ridge,CC_SCROLL_ROUND,16);
        cc_scroll_add(r,cc_scroll_inset(rail,true,1,1),cc_scroll_mix(surface,outline,66),CC_SCROLL_ROUND,16);
        cc_scroll_add(v,fill,tone,CC_SCROLL_ROUND,16);
        cc_scroll_add(v,cc_scroll_highlight(fill,true,1,2),lip,CC_SCROLL_FLAT,1);
        if(knob){cc_scroll_add(v,th,cc_scroll_mix(tone,text,60),CC_SCROLL_ROUND,16);
            cc_scroll_add(v,cc_value_inset(th,1),cc_scroll_mix(tone,surface,34),CC_SCROLL_ROUND,16);
            cc_scroll_add(v,cc_scroll_highlight(th,true,2,3),lip,CC_SCROLL_FLAT,1);}
        break;
    case CC_SCROLL_SOLID:
        cc_scroll_add(r,rail,cc_scroll_mix(surface,outline,180),CC_SCROLL_FLAT,1);
        cc_scroll_add(v,fill,tone,CC_SCROLL_FLAT,1);
        if(knob){cc_scroll_add(v,th,cc_scroll_mix(tone,text,76),CC_SCROLL_FLAT,2);
            cc_scroll_add(v,cc_value_inset(th,1),tone,CC_SCROLL_FLAT,1);}
        break;
    case CC_SCROLL_RETRO:
        cc_scroll_add(r,rail,ridge,CC_SCROLL_STEP,0);
        cc_scroll_add(r,cc_value_inset(rail,1),surface,CC_SCROLL_STEP,0);
        cc_scroll_add(v,fill,tone,CC_SCROLL_STEP,0);
        if(knob){
            /* Hard stepped bottom/left cast lives inside the centered hit
             * silhouette, rather than changing its endpoint or travel. */
            cc_scroll_add(v,th,cc_scroll_mix(tone,text,145),CC_SCROLL_STEP,0);
            Rect face={th.x+2,th.y+1,th.w-3,th.h-3};
            cc_scroll_add(v,face,tone,CC_SCROLL_STEP,0);
            cc_scroll_add(v,cc_scroll_highlight(face,true,1,2),lip,CC_SCROLL_FLAT,0);
        }
        break;
    case CC_SCROLL_PENCIL:
        cc_scroll_add(r,rail,cc_scroll_mix(surface,outline,140),CC_SCROLL_GRAIN,16);
        cc_scroll_add(v,fill,tone,CC_SCROLL_GRAIN,16);
        if(knob){cc_scroll_add(v,th,cc_scroll_mix(tone,text,88),CC_SCROLL_GRAIN,16);
            cc_scroll_add(v,cc_value_inset(th,1),cc_scroll_mix(tone,surface,40),CC_SCROLL_GRAIN,16);}
        break;
    case CC_SCROLL_PRINT:
        cc_scroll_add(r,rail,cc_scroll_mix(surface,outline,95),CC_SCROLL_FLAT,1);
        cc_scroll_add(r,rail,text,CC_SCROLL_DOTS,0);
        cc_scroll_add(v,fill,tone,CC_SCROLL_FLAT,1);
        cc_scroll_add(v,fill,cc_scroll_mix(tone,surface,85),CC_SCROLL_DOTS,0);
        if(knob){cc_scroll_add(v,th,text,CC_SCROLL_FLAT,1);
            cc_scroll_add(v,cc_value_inset(th,1),tone,CC_SCROLL_FLAT,1);
            cc_scroll_add(v,cc_value_inset(th,1),lip,CC_SCROLL_DOTS,0);}
        break;
    case CC_SCROLL_MUSIC:
        cc_scroll_add(r,rail,cc_scroll_mix(black,tone,95),CC_SCROLL_ROUND,16);
        cc_scroll_add(r,cc_value_inset(rail,1),black,CC_SCROLL_ROUND,16);
        cc_scroll_add(v,fill,cc_scroll_mix(black,tone,170),CC_SCROLL_ROUND,16);
        cc_scroll_add(v,cc_scroll_inset(fill,true,1,1),tone,CC_SCROLL_ROUND,16);
        if(knob){cc_scroll_add(v,th,cc_scroll_mix(black,tone,175),CC_SCROLL_ROUND,16);
            cc_scroll_add(v,cc_value_inset(th,1),tone,CC_SCROLL_ROUND,16);
            cc_scroll_add(v,cc_value_inset(th,compact?2:3),cc_scroll_mix(tone,white,155),CC_SCROLL_ROUND,16);}
        break;
    case CC_SCROLL_GLASS:
        cc_scroll_add(r,rail,cc_scroll_mix(surface,outline,78),CC_SCROLL_ROUND,16);
        cc_scroll_add(v,fill,tone,CC_SCROLL_ROUND,16);
        cc_scroll_add(v,cc_scroll_highlight(fill,true,0,3),cc_scroll_mix(tone,white,110),CC_SCROLL_FLAT,1);
        if(knob){cc_scroll_add(v,th,cc_scroll_mix(tone,text,52),CC_SCROLL_ROUND,16);
            cc_scroll_add(v,cc_value_inset(th,1),tone,CC_SCROLL_ROUND,16);
            cc_scroll_add(v,cc_scroll_highlight(th,true,1,3),cc_scroll_mix(tone,white,140),CC_SCROLL_FLAT,1);}
        break;
    default:
        cc_scroll_add(r,rail,outline,CC_SCROLL_ROUND,16);
        cc_scroll_add(v,fill,tone,CC_SCROLL_ROUND,16);
        if(knob)cc_scroll_add(v,th,tone,CC_SCROLL_ROUND,16);
        break;
    }
    return p;
}
