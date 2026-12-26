#pragma once
#include "value_material.h"

typedef enum { CC_LAN_SEARCH,CC_LAN_HOST,CC_LAN_PROBE,CC_LAN_REPLY,CC_LAN_SEND,CC_LAN_RECEIVE,CC_LAN_ERROR } CcLanFxRole;
static inline uint32_t cc_lan_fx_tone(CcLanFxRole role,uint32_t primary,uint32_t secondary,uint32_t success,uint32_t error){
    switch(role){
    case CC_LAN_HOST:return cc_scroll_mix(primary,success,165);
    case CC_LAN_PROBE:return cc_scroll_mix(primary,secondary,68);
    case CC_LAN_REPLY:return success;
    case CC_LAN_RECEIVE:return cc_scroll_mix(primary,success,185);
    case CC_LAN_ERROR:return error;
    default:return primary;
    }
}
static inline unsigned cc_lan_fx_shape(unsigned material){
    switch(cc_scroll_style(material,false)){
    case CC_SCROLL_RETRO:return CC_SCROLL_STEP;
    case CC_SCROLL_PENCIL:return CC_SCROLL_GRAIN;
    case CC_SCROLL_SOLID:case CC_SCROLL_PRINT:return CC_SCROLL_FLAT;
    default:return CC_SCROLL_ROUND;
    }
}
static inline void cc_lan_fx_mark(CcScrollPlan *p,unsigned material,Rect r,uint32_t tone,uint32_t paper){
    if(r.w<=0||r.h<=0)return;
    const unsigned style=cc_scroll_style(material,false);
    const unsigned shape=cc_lan_fx_shape(material);
    cc_scroll_add(p,r,tone,shape,shape==CC_SCROLL_FLAT?1:16);
    if(style==CC_SCROLL_PRINT)cc_scroll_add(p,r,cc_scroll_mix(tone,paper,115),CC_SCROLL_DOTS,0);
    else if(style==CC_SCROLL_MUSIC&&r.w>=4&&r.h>=4)
        cc_scroll_add(p,cc_value_inset(r,1),cc_scroll_mix(tone,0xffffffffu,128),CC_SCROLL_ROUND,16);
    else if((style==CC_SCROLL_AERO||style==CC_SCROLL_GLASS)&&r.w>=5&&r.h>=5)
        cc_scroll_add(p,cc_scroll_highlight(r,true,1,2),cc_scroll_mix(tone,0xffffffffu,105),CC_SCROLL_FLAT,1);
}
static inline CcScrollPlan cc_lan_fx_packet(unsigned material,int x,int y,int t,uint32_t tone,uint32_t paper,uint32_t text){
    CcScrollPlan p={0};if(t<0)t=0;if(t>1000)t=1000;
    const unsigned peak=(unsigned)(t<500?t:1000-t);
    const int halo=5+(int)(peak*10/500),core=3+(int)(peak*5/500);
    const unsigned shape=cc_lan_fx_shape(material);
    cc_scroll_add(&p,(Rect){x-halo,y-halo,2*halo,2*halo},(tone&0xffffff00u)|82u,shape,shape==CC_SCROLL_FLAT?2:16);
    cc_scroll_add(&p,(Rect){x-core-1,y-core-1,2*core+2,2*core+2},cc_scroll_mix(paper,text,52),shape,shape==CC_SCROLL_FLAT?2:16);
    cc_lan_fx_mark(&p,material,(Rect){x-core,y-core,2*core,2*core},tone,paper);
    return p;
}
/* Indeterminate motion is a bounded set of travelling packets, never a value
 * or a fabricated percentage. Measured callers clip this socket to the real
 * filled width. The same primitive runs in CPU/capture and retained GPU. */
static inline CcScrollPlan cc_lan_fx_activity(unsigned material,Rect area,unsigned ms,bool reverse,uint32_t tone,uint32_t paper){
    CcScrollPlan p={0};if(area.w<4||area.h<2)return p;
    int length=area.w/9;if(length<4)length=4;if(length>12)length=12;
    if(length>area.w)length=area.w;
    for(unsigned i=0;i<3;i++){
        unsigned phase=(ms+i*440u)%1320u;
        int at=(int)((uint64_t)phase*(area.w-length)/1319u);
        if(reverse)at=area.w-length-at;
        unsigned fade=phase<150?phase*255/150:phase>1169?(1319-phase)*255/150:255;
        uint32_t color=cc_scroll_mix(paper,tone,fade);
        cc_lan_fx_mark(&p,material,(Rect){area.x+at,area.y,length,area.h},color,paper);
    }
    return p;
}
/* A connection handshake keeps its original cadence; only glyph/material
 * changes. The two packets meet and separate, not a fake completed reply. */
static inline CcScrollPlan cc_lan_fx_handshake(unsigned material,Rect area,unsigned ms,uint32_t tone,uint32_t paper){
    CcScrollPlan p={0};if(area.w<12||area.h<3)return p;
    unsigned phase=ms%1350u,t=phase<=675?phase:1350-phase;
    uint64_t f=(uint64_t)t*t*(2025u-2*t)*1000u/(675u*675u*675u);
    int side=area.h>5?5:area.h,span=area.w/2-side;
    int dx=(int)(f*span/1000u),cy=area.y+(area.h-side)/2;
    cc_lan_fx_mark(&p,material,(Rect){area.x+dx,cy,side,side},tone,paper);
    cc_lan_fx_mark(&p,material,(Rect){area.x+area.w-side-dx,cy,side,side},tone,paper);
    if(f>850)cc_lan_fx_mark(&p,material,(Rect){area.x+area.w/2-1,area.y,3,area.h},tone,paper);
    return p;
}
/* Compact peer rows own a very narrow horizontal track. Never paint the
 * map-sized packet halo over labels, buttons or neighbouring scroll rows. */
static inline CcScrollPlan cc_lan_fx_row_packet(unsigned material,Rect track,int phase,uint32_t tone,uint32_t paper){
    CcScrollPlan p={0};if(track.w<3||track.h<1||phase<0)return p;
    if(phase>1000)phase=1000;int side=track.w<9?track.w:9;
    int x=track.x+(int)((uint64_t)phase*(track.w-side)/1000u);
    cc_lan_fx_mark(&p,material,(Rect){x,track.y,side,track.h},tone,paper);
    return p;
}
static inline CcScrollPlan cc_lan_fx_verify_packet(unsigned material,Rect area,unsigned ms,bool back,uint32_t tone,uint32_t paper){
    CcScrollPlan p={0};if(area.w<9||area.h<1)return p;
    unsigned phase=ms%1600u;
    if(back!=(phase>=800u))return p;
    phase%=800u;if(back)phase=799u-phase;
    unsigned f=(unsigned)((uint64_t)phase*phase*(2397u-2u*phase)*1000u/(799u*799u*799u));
    cc_lan_fx_mark(&p,material,(Rect){area.x+(int)((uint64_t)f*(area.w-9)/1000u),area.y,9,area.h},tone,paper);
    return p;
}
typedef struct {int x,y;} CcLanFxPoint;
static inline unsigned cc_lan_fx_outline(unsigned material,Rect area,int radius,CcLanFxPoint points[25]){
    if(area.w<=2||area.h<=2)return 0;
    unsigned style=cc_scroll_style(material,false);
    int x=area.x,y=area.y,w=area.w-1,h=area.h-1;
    if(style==CC_SCROLL_SOLID||style==CC_SCROLL_PRINT)radius=style==CC_SCROLL_SOLID?2:1;
    if(radius>w/2)radius=w/2;if(radius>h/2)radius=h/2;if(radius<1)radius=1;
    const int a=radius*3/10;
    if(style==CC_SCROLL_RETRO){
        const int r=radius>4?4:radius,b=r/2;
        const CcLanFxPoint p[]={{x+r,y},{x+w-r,y},{x+w-r,y+b},{x+w-b,y+b},{x+w-b,y+r},{x+w,y+r},
          {x+w,y+h-r},{x+w-b,y+h-r},{x+w-b,y+h-b},{x+w-r,y+h-b},{x+w-r,y+h},
          {x+r,y+h},{x+r,y+h-b},{x+b,y+h-b},{x+b,y+h-r},{x,y+h-r},
          {x,y+r},{x+b,y+r},{x+b,y+b},{x+r,y+b},{x+r,y}};
        for(unsigned i=0;i<sizeof(p)/sizeof(p[0]);i++)points[i]=p[i];return sizeof(p)/sizeof(p[0]);
    }
    const CcLanFxPoint p[]={{x+radius,y},{x+w-radius,y},{x+w-a,y+a},{x+w,y+radius},
        {x+w,y+h-radius},{x+w-a,y+h-a},{x+w-radius,y+h},{x+radius,y+h},{x+a,y+h-a},
        {x,y+h-radius},{x,y+radius},{x+a,y+a},{x+radius,y}};
    for(unsigned i=0;i<13;i++)points[i]=p[i];return 13;
}
