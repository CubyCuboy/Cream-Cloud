#ifndef CREAM_HOVER_CONTOUR_H
#define CREAM_HOVER_CONTOUR_H
#include <stdint.h>
#include <stdbool.h>
/* Cache only painted outer geometry, in screen coordinates, not all widgets
 * or frame pixels. Bounded even for keyboards; no allocation or scene redraw. */
enum { HC_BUCKETS=256,HC_WAYS=3,HC_POINTS=29 };
typedef struct {Rect rect;unsigned generation;int radius;} HcSurface;
typedef struct {HcSurface slot[HC_BUCKETS][HC_WAYS];unsigned generation;} HcPaint;
typedef struct {int x,y;} HcPoint;
static inline unsigned hc_hash(Rect r){
 return ((unsigned)r.x*101u+(unsigned)r.y*73u+(unsigned)r.w*41u+(unsigned)r.h*13u)&(HC_BUCKETS-1);
}
static inline bool hc_same(Rect a,Rect b){return a.x==b.x&&a.y==b.y&&a.w==b.w&&a.h==b.h;}
static inline void hc_record(HcPaint *p,Rect r,int rad){
 if(r.w<16||r.h<14||r.w>830||r.h>300||!p->generation)return;
 unsigned key=hc_hash(r),slot=0;
 for(unsigned i=0;i<HC_WAYS;i++){const HcSurface *s=&p->slot[key][i];slot=i;
  if(s->generation!=p->generation||hc_same(s->rect,r))break;}
 p->slot[key][slot]=(HcSurface){r,p->generation,rad};
}
static inline int hc_radius(const HcPaint *p,Rect r,int fallback){
 const HcSurface *bucket=p->slot[hc_hash(r)];
 for(unsigned i=0;i<HC_WAYS;i++)if(p->generation&&bucket[i].generation==p->generation&&hc_same(bucket[i].rect,r))return bucket[i].radius;
 return fallback;
}
static inline int hc_contour(Rect box,int radius,int inset,HcPoint out[HC_POINTS]){
 int l=box.x+inset,t=box.y+inset,rr=box.x+box.w-1-inset,bb=box.y+box.h-1-inset;
 if(l>=rr||t>=bb)return 0;
 int rad=radius-inset;if(rad<0)rad=0;if(rad>(rr-l)/2)rad=(rr-l)/2;if(rad>(bb-t)/2)rad=(bb-t)/2;
 /* 15-degree arc per segment; cardinal endpoints are integral/identical on GX2 and OSScreen. */
 static const unsigned q[]={0,265,512,724,887,989,1024};
 int n=0;for(unsigned k=0;k<4;k++)for(unsigned j=0;j<7;j++){
  int a=(rad*(int)q[j]+512)/1024,b=(rad*(int)q[6-j]+512)/1024;
  HcPoint v=k==0?(HcPoint){rr-rad+a,t+rad-b}:k==1?(HcPoint){rr-rad+b,bb-rad+a}:
            k==2?(HcPoint){l+rad-a,bb-rad+b}:(HcPoint){l+rad-b,t+rad-a};
  if(!n||v.x!=out[n-1].x||v.y!=out[n-1].y)out[n++]=v;
 }
 out[n]=out[0];return n+1;
}
static inline unsigned hc_phase(uint64_t start,uint64_t now,bool reduce){
 if(reduce||!start||now<start||now-start>=784)return 0;
 return 1+(unsigned)((now-start)/56); /* bounded per-focus ripple, no idle repaint */
}
#endif
