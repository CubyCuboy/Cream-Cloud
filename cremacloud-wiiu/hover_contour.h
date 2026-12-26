#ifndef CREAM_HOVER_CONTOUR_H
#define CREAM_HOVER_CONTOUR_H
#include <stdint.h>
#include <stdbool.h>
/* Cache only painted outer geometry, in screen coordinates, not all widgets
 * or frame pixels. Bounded even for keyboards; no allocation or scene redraw. */
enum { HC_BUCKETS=256,HC_WAYS=3,HC_POINTS=65 };
typedef struct {Rect rect;unsigned generation;int radius;bool stepped;} HcSurface;
typedef struct {HcSurface slot[HC_BUCKETS][HC_WAYS];unsigned generation;} HcPaint;
typedef struct {int x,y;} HcPoint;
static inline unsigned hc_hash(Rect r){
 return ((unsigned)r.x*101u+(unsigned)r.y*73u+(unsigned)r.w*41u+(unsigned)r.h*13u)&(HC_BUCKETS-1);
}
static inline bool hc_same(Rect a,Rect b){return a.x==b.x&&a.y==b.y&&a.w==b.w&&a.h==b.h;}
static inline void hc_record_shape(HcPaint *p,Rect r,int rad,bool stepped){
 if(r.w<16||r.h<14||r.w>830||r.h>300||!p->generation)return;
 unsigned key=hc_hash(r),slot=0;
 for(unsigned i=0;i<HC_WAYS;i++){const HcSurface *s=&p->slot[key][i];slot=i;
  if(s->generation!=p->generation||hc_same(s->rect,r))break;}
 p->slot[key][slot]=(HcSurface){r,p->generation,rad,stepped};
}
static inline void hc_record(HcPaint *p,Rect r,int rad){hc_record_shape(p,r,rad,false);}
static inline bool hc_stepped(const HcPaint *p,Rect r,bool fallback){
 const HcSurface *bucket=p->slot[hc_hash(r)];
 for(unsigned i=0;i<HC_WAYS;i++)if(p->generation&&bucket[i].generation==p->generation&&hc_same(bucket[i].rect,r))return bucket[i].stepped;
 return fallback;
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
/* Step only surface geometry. No pixelation is applied to labels, icons
 * or the pointer itself. Mirrored quadrants give the exact same trim on
 * TV, GamePad and the software fallback. */
static inline HcPoint hc_corner_point(int k,int l,int t,int rr,int bb,int rad,int x,int y){
 return k==0?(HcPoint){rr-rad+x,t+y}:k==1?(HcPoint){rr-y,bb-rad+x}:
        k==2?(HcPoint){l+rad-x,bb-y}:(HcPoint){l+y,t+rad-x};
}
static inline int hc_step_contour(Rect box,int radius,int inset,HcPoint out[HC_POINTS]){
 int l=box.x+inset,t=box.y+inset,rr=box.x+box.w-1-inset,bb=box.y+box.h-1-inset;
 if(l>=rr||t>=bb)return 0;
 int rad=radius-inset;if(rad<0)rad=0;if(rad>(rr-l)/2)rad=(rr-l)/2;if(rad>(bb-t)/2)rad=(bb-t)/2;
 if(rad>18)rad=18; /* 6 stairs per corner fits the fixed contour buffer */
 int n=0;
 for(int k=0;k<4;k++){
    int x=0,y=0;out[n++]=hc_corner_point(k,l,t,rr,bb,rad,0,0);
    while(y<rad){
        int next=y+3<rad?y+3:rad;
        // advance down (or around) the contour, then across its hard step
        out[n++]=hc_corner_point(k,l,t,rr,bb,rad,x,next);
        x=next;out[n++]=hc_corner_point(k,l,t,rr,bb,rad,x,next);
        y=next;
    }
 }
 out[n]=out[0];return n+1;
}
static inline int hc_material_contour(Rect box,int radius,int inset,bool stepped,HcPoint out[HC_POINTS]){
 return stepped?hc_step_contour(box,radius,inset,out):hc_contour(box,radius,inset,out);
}
typedef struct {int inset;unsigned opacity;unsigned highlight;} HcStroke;
/* Material-specific highlight, shared by GPU and OSScreen. Aero has a
 * luminous inner glass glint; Solid is two confident smooth strokes;
 * Retro stays a crisp stepped accent with no fuzzy ripple. */
static inline int hc_strokes(unsigned style,unsigned strength,unsigned phase,HcStroke s[4]){
 bool soft=strength==1;
 if(style==6){s[0]=(HcStroke){0,soft?200:245,15};s[1]=(HcStroke){1,soft?100:170,155};return 2;}
 if(style==5){s[0]=(HcStroke){0,soft?200:255,0};s[1]=(HcStroke){1,soft?95:160,0};return 2;}
 if(style==4){s[0]=(HcStroke){0,soft?232:255,0};s[1]=(HcStroke){1,soft?100:192,96};return 2;}
 /* The painted graphite rim already has real irregular pressure. These
    overlays reinforce focus without covering that second traced pass. */
 if(style==3){s[0]=(HcStroke){0,soft?210:238,0};s[1]=(HcStroke){1,soft?120:150,0};return 2;}
 if(style==2){s[0]=(HcStroke){0,soft?220:255,0};s[1]=(HcStroke){1,soft?175:255,0};return 2;}
 if(style==1){s[0]=(HcStroke){0,soft?210:255,0};s[1]=(HcStroke){1,soft?128:190,0};
   if(phase)s[2]=(HcStroke){2+(int)(phase/3),(15-phase)*(soft?6u:10u),0};return phase?3:2;}
 s[0]=(HcStroke){0,soft?195:232,0};s[1]=(HcStroke){1,soft?148:215,120};
 s[2]=(HcStroke){2,soft?48:105,170};
 if(phase)s[3]=(HcStroke){3+(int)(phase/2),(15-phase)*(soft?7u:12u),95};
 return phase?4:3;
}
static inline unsigned hc_phase(uint64_t start,uint64_t now,bool reduce){
 if(reduce||!start||now<start||now-start>=784)return 0;
 return 1+(unsigned)((now-start)/56); /* bounded per-focus ripple, no idle repaint */
}

/* Pointer settings have three actual states. Keep the independent keyboard
 * focus outline available (hc_strokes above). Hover never animates geometry
 * for the Solid material: one short opacity settle, then no further redraw. */
static inline unsigned hc_effect_phase(unsigned style,unsigned strength,uint64_t start,uint64_t now,bool reduce){
 if(!strength||reduce||!start||now<start)return 0;
 unsigned duration=style==0?225:style==1?135:90;
 if(now-start>=duration)return 0;
 return 1+(unsigned)((now-start)/45);
}
static inline int hc_hover_strokes(unsigned style,unsigned strength,unsigned phase,HcStroke s[4]){
 if(!strength)return 0;
 const unsigned flash=phase?(6-phase):0;
 if(style==5){s[0]=(HcStroke){0,strength==1?200:255,0};if(strength==1)return 1;s[1]=(HcStroke){1,155,0};return 2;}
 if(style==4){s[0]=(HcStroke){0,strength==1?200:255,0};if(strength==1)return 1;s[1]=(HcStroke){1,158+flash*8,96};return 2;}
 if(style==3){
    s[0]=(HcStroke){0,strength==1?204:238,0};
    if(strength==1)return 1;
    s[1]=(HcStroke){1,136+flash*10,0};return 2;
 }
 if(style==2){
    s[0]=(HcStroke){0,strength==1?205:255,0};
    if(strength==1)return 1;
    s[1]=(HcStroke){1,160+flash*14,70};return 2;
 }
 if(style==1){
    s[0]=(HcStroke){0,strength==1?180:255,0};
    if(strength==1)return 1;
    s[1]=(HcStroke){1,140+flash*11,0};return 2;
 }
 s[0]=(HcStroke){0,strength==1?180:235,0};
 s[1]=(HcStroke){1,strength==1?115:180+flash*10,120};
 if(strength==1)return 2;
 s[2]=(HcStroke){2,58+flash*10,175};return 3;
}
/* Vector coverage feather for smooth material edges. Four nested bands of
 * vertices share the same analytic rounded contour: transparent outside,
 * opaque core, opaque core, transparent inside. 7.5-degree arcs remain
 * genuinely smooth when rendered at TV resolution. No texture allocation,
 * frame-sized repaint, round cap joins or per-pixel GPU calls. */
enum { HC_AA_POINTS=52, HC_AA_LANES=4, HC_AA_INDEXES=HC_AA_POINTS*18 };
typedef struct{float x,y;unsigned coverage;} HcAA;
static inline int hc_aa_mesh(Rect r,int radius,int inset,HcAA out[HC_AA_POINTS*HC_AA_LANES],int indices[HC_AA_INDEXES]){
 static const unsigned q[]={0,134,265,392,512,623,724,812,887,946,989,1015,1024};
 const float l=r.x+inset+.5f,t=r.y+inset+.5f,right=r.x+r.w-inset-.5f,bottom=r.y+r.h-inset-.5f;
 if(right<=l||bottom<=t)return 0;
 float rad=(float)(radius-inset);if(rad<0)rad=0;
 if(rad>(right-l)*.5f)rad=(right-l)*.5f;if(rad>(bottom-t)*.5f)rad=(bottom-t)*.5f;
 const float feather[]={.92f,.35f,-.35f,-.92f};
 unsigned i=0;
 for(unsigned k=0;k<4;k++)for(unsigned j=0;j<13;j++){
   const float a=(float)q[j]/1024.f,b=(float)q[12-j]/1024.f;
   float nx=k==0?a:k==1?b:k==2?-a:-b,ny=k==0?-b:k==1?a:k==2?b:-a;
   float cx=k<2?right-rad:l+rad,cy=k==0||k==3?t+rad:bottom-rad;
   for(unsigned lane=0;lane<4;lane++){
       float x=cx+(rad+feather[lane])*nx,y=cy+(rad+feather[lane])*ny;
       /* Keep the inner ring sensible when r is very small or radius zero. */
       if(lane>=2&&rad+feather[lane]<0){x=cx+feather[lane]*nx;y=cy+feather[lane]*ny;}
       out[i*4+lane]=(HcAA){x,y,lane==1||lane==2?255u:0u};
   }++i;
 }
 unsigned p=0;
 for(unsigned j=0;j<HC_AA_POINTS;j++){
    unsigned a=j*4,b=((j+1)%HC_AA_POINTS)*4;
    for(unsigned k=0;k<3;k++){indices[p++]=a+k;indices[p++]=b+k;indices[p++]=a+k+1;
        indices[p++]=a+k+1;indices[p++]=b+k;indices[p++]=b+k+1;}
 }
 return (int)p;
}
#endif
