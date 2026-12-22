#pragma once
/* Ring of composited list pixels; stores one bounded viewport, never a list
 * or a screenshot history. Input position and hit tests remain authoritative. */
#include <string.h>
#include <stdint.h>
#include <stdbool.h>
typedef struct { int x,y,w,h; } CcStripe;
static inline CcStripe cc_scroll_exposed(int w,int h,bool horiz,int oldpos,int pos){
    const int d=pos-oldpos,extent=horiz?w:h;
    if(d>=extent || d<=-extent)return (CcStripe){0,0,w,h};
    if(!d)return (CcStripe){0,0,0,0};
    return horiz?(CcStripe){d>0?w-d:0,0,d>0?d:-d,h}:
                 (CcStripe){0,d>0?h-d:0,w,d>0?d:-d};
}
static inline CcStripe cc_scroll_kept(int w,int h,bool horiz,int oldpos,int pos){
    CcStripe edge=cc_scroll_exposed(w,h,horiz,oldpos,pos);
    if(horiz)return (CcStripe){pos<oldpos?edge.w:0,0,w-edge.w,h};
    return (CcStripe){0,pos<oldpos?edge.h:0,w,h-edge.h};
}
static inline void cc_scroll_blit(uint32_t *ring,uint32_t *frame,int pitch,int w,int h,
                                 int pos,bool horiz,CcStripe r,bool save){
    if(r.w<=0||r.h<=0)return;
    int rx=(r.x+(horiz?pos%w:0))%w, ry=(r.y+(horiz?0:pos%h))%h;
    int a=w-rx;if(a>r.w)a=r.w;
    for(int y=0;y<r.h;++y){
        uint32_t *scan=frame+(r.y+y)*pitch+r.x, *row=ring+ry*w;
        if(save){memcpy(row+rx,scan,a*4u);if(r.w>a)memcpy(row,scan+a,(r.w-a)*4u);}
        else {memcpy(scan,row+rx,a*4u);if(r.w>a)memcpy(scan+a,row,(r.w-a)*4u);}
        if(++ry==h)ry=0;
    }
}
