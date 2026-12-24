#pragma once
#include "workspace_slide.h"

/* Stable horizontal companion to the workspace slide. Both endpoints are
 * native-size regions; disjoint slices cover exactly the viewer body. */
enum { GS_SLIDE_MS=WS_SLIDE_MS, GS_REVEAL_MS=150 };
static inline WsSlideFrame gs_slide_frame(WsRect z,int dir,unsigned elapsed)
{
    const uint64_t d=GS_SLIDE_MS,t=elapsed>=d?d:elapsed;
    const int n=(int)((uint64_t)z.w*t*t*(3*d-2*t)/(d*d*d)),o=z.w-n;
    WsSlideFrame f={z,z,z,z};f.old_src.w=f.old_dst.w=o;f.new_src.w=f.new_dst.w=n;
    if(dir>0){f.old_src.x+=n;f.new_dst.x+=o;}
    else{f.old_dst.x+=n;f.new_src.x+=o;}
    return f;
}
static inline void gs_freeze_slide(uint32_t *old,const uint32_t *fresh,int stride,WsRect z,int dir,unsigned elapsed)
{
    WsSlideFrame f=gs_slide_frame(z,dir,elapsed);
    for(int y=z.y;y<z.y+z.h;++y){
        uint32_t *line=old+(size_t)y*stride;
        memmove(line+f.old_dst.x,line+f.old_src.x,(size_t)f.old_dst.w*4);
        memcpy(line+f.new_dst.x,fresh+(size_t)y*stride+f.new_src.x,(size_t)f.new_dst.w*4);
    }
}
static inline unsigned gs_reveal_alpha(unsigned elapsed)
{
    const uint64_t d=GS_REVEAL_MS,t=elapsed>=d?d:elapsed;
    return 255u-(unsigned)(255u*t*t*(3*d-2*t)/(d*d*d));
}
