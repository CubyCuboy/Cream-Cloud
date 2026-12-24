#pragma once
#include <stdbool.h>
#include <stdint.h>
#include <string.h>

/* Section order is the order of the eight menu entries, never the numeric
 * media/backend page ID. Positive means the old page travels upwards. */
enum { WS_SLIDE_MS = 220, WS_TOP = 49 };
typedef struct { int x,y,w,h; } WsRect;
typedef struct { WsRect old_src,old_dst,new_src,new_dst; } WsSlideFrame;
static inline int ws_direction(int from,int to,int old_page,int page)
{
    return (from>=0&&to>=0&&from!=to ? to>from : page>old_page)?1:-1;
}
static inline WsRect ws_zone(bool compact,int rail,int grip,int width,int height)
{
    int left=compact?(rail?rail+grip:48):162;
    return (WsRect){left,WS_TOP,width-left,height-WS_TOP};
}
static inline bool ws_same_zone(WsRect a,WsRect b)
{
    return a.x==b.x&&a.y==b.y&&a.w==b.w&&a.h==b.h;
}
static inline unsigned ws_elapsed(uint64_t now,uint64_t start,unsigned duration)
{
    const uint64_t elapsed=now>=start?now-start:0;
    return elapsed>=duration?duration:(unsigned)elapsed;
}
static inline WsSlideFrame ws_slide_frame(WsRect z,int direction,unsigned elapsed)
{
    const uint64_t d=WS_SLIDE_MS,t=elapsed>=d?d:elapsed;
    const int n=(int)((uint64_t)z.h*t*t*(3*d-2*t)/(d*d*d)),o=z.h-n;
    WsSlideFrame f={z,z,z,z};f.old_src.h=f.old_dst.h=o;f.new_src.h=f.new_dst.h=n;
    if(direction>0){f.old_src.y+=n;f.new_dst.y+=o;}
    else{f.old_dst.y+=n;f.new_src.y+=o;}
    return f;
}
/* Retarget from the last physical scan-out, not the previous logical
 * destination. The old source can be shifted in place. Full-screen stride
 * preserves a narrow fixed workspace while keeping rail chrome untouched. */
static inline void ws_freeze_slide(uint32_t *old,const uint32_t *fresh,int stride,WsRect z,int direction,unsigned elapsed)
{
    WsSlideFrame f=ws_slide_frame(z,direction,elapsed);
    for(int off=0;off<f.old_dst.h;++off){
        int i=direction>0?off:f.old_dst.h-1-off;
        memmove(old+(f.old_dst.y+i)*stride+z.x,old+(f.old_src.y+i)*stride+z.x,(size_t)z.w*4);
    }
    for(int i=0;i<f.new_dst.h;++i)
        memcpy(old+(f.new_dst.y+i)*stride+z.x,fresh+(f.new_src.y+i)*stride+z.x,(size_t)z.w*4);
}
static inline void ws_freeze_dissolve(uint32_t *old,const uint32_t *fresh,int stride,WsRect z,unsigned alpha)
{
    if(alpha>=255)return;
    for(int y=z.y;y<z.y+z.h;++y)for(int x=z.x;x<z.x+z.w;++x){
        size_t i=(size_t)y*stride+x;uint32_t a=old[i],b=fresh[i],mix=255;
        for(unsigned s=8;s<=24;s+=8)
            mix|=((((a>>s)&255)*alpha+((b>>s)&255)*(255-alpha)+127)/255)<<s;
        old[i]=mix;
    }
}
/* A model refresh repaints once at the endpoint. It cannot reclassify the
 * route, restart a transition, or upload an endpoint into a moving scene. */
static inline bool ws_repaint(bool active,bool same_route,bool compatible,unsigned elapsed,unsigned duration,bool redraw,bool *pending)
{
    if(active&&same_route&&compatible&&elapsed<duration){*pending|=redraw;return false;}
    bool result=redraw||*pending;*pending=false;return result;
}
