#pragma once
#include <stdbool.h>
/* True row-wise clip to the inside of a material rim. The clip owns only
 * content drawn after the surface, never its exterior shadow or stroke. */
enum { CC_CLIP_DEPTH=8 };
typedef struct { Rect box; int radius; bool stepped; } CcContentMask;
typedef struct { CcContentMask masks[CC_CLIP_DEPTH]; unsigned count; } CcContentClip;
static inline CcContentMask cc_content_mask(Rect r,int radius,int rim,int padding,bool stepped){
    const int n=rim+padding;
    CcContentMask m={{r.x+n,r.y+n,r.w-2*n,r.h-2*n},radius>n?radius-n:0,stepped};
    if(m.radius>m.box.w/2)m.radius=m.box.w/2;
    if(m.radius>m.box.h/2)m.radius=m.box.h/2;
    if(m.radius<0)m.radius=0;
    return m;
}
static inline unsigned cc_content_begin(CcContentClip *c,CcContentMask m){
    unsigned old=c->count;
    if(old<CC_CLIP_DEPTH)c->masks[c->count++]=m;
    return old;
}
static inline void cc_content_end(CcContentClip *c,unsigned old){if(old<=c->count)c->count=old;}
static inline int cc_content_inset(int radius,int edge,bool stepped){
    if(edge>=radius||radius<=0)return 0;
    if(stepped)return radius-(edge/3)*3;
    /* Test all four pixel corners inside the rounded inner face, not just
       center points on an antialiased border. Conservative whole pixels. */
    const int dy=radius-edge,rr=radius*radius;
    int x=0;while(x<radius && (radius-x)*(radius-x)+dy*dy>rr)++x;
    return x;
}
static inline bool cc_content_span(const CcContentClip *c,int y,int *lo,int *hi){
    for(unsigned i=0;i<c->count;++i){
        const CcContentMask *m=&c->masks[i];Rect r=m->box;
        if(r.w<=0||r.h<=0||y<r.y||y>=r.y+r.h)return false;
        int dy=y-r.y,edge=dy<r.h-1-dy?dy:r.h-1-dy;
        int inset=cc_content_inset(m->radius,edge,m->stepped);
        if(*lo<r.x+inset)*lo=r.x+inset;
        if(*hi>r.x+r.w-inset)*hi=r.x+r.w-inset;
        if(*lo>=*hi)return false;
    }
    return *lo<*hi;
}
