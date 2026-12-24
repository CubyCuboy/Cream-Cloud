#pragma once
#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>
#include "music_customization.h"

/* Exact near-opaque tag pixels survive ordinary CPU caches. Text, icons and
 * images remain opaque. Only the native GPU upload decodes these tags;
 * screenshots/software rendering retain identical black RGB. */
enum { CC_MUSIC_STYLE=5, CC_MUSIC_WIDTH=854, CC_MUSIC_HEIGHT=480,
       CC_MUSIC_FOOT_MAX=32, CC_MUSIC_BARS=CC_MUSIC_BAR_MAX,
       CC_MUSIC_FOOT_BARS=CC_MUSIC_MICRO_MAX, CC_MUSIC_TONES=7,
       CC_MUSIC_MAX_BARS=CC_MUSIC_BARS+CC_MUSIC_FOOT_MAX*CC_MUSIC_FOOT_BARS,
       CC_MUSIC_ROW_RUNS=32 };
#define CC_MUSIC_BLACK UINT32_C(0x000000ff)
#define CC_MUSIC_BG_MARK UINT32_C(0x000000fe)
#define CC_MUSIC_FOOT_MARK UINT32_C(0x000000fd)
#define CC_MUSIC_PANEL_MARK UINT32_C(0x000000fc)
#define CC_MUSIC_EDGE_MARK UINT32_C(0x000000fb)
#define CC_MUSIC_DIM_BG_MARK UINT32_C(0x000000fa)
#define CC_MUSIC_DIM_FOOT_MARK UINT32_C(0x000000f9)
static inline unsigned cc_music_marker_class(uint32_t pixel){
    if(pixel==CC_MUSIC_BG_MARK||pixel==CC_MUSIC_PANEL_MARK||pixel==CC_MUSIC_EDGE_MARK||pixel==CC_MUSIC_DIM_BG_MARK)return 1;
    if(pixel==CC_MUSIC_FOOT_MARK||pixel==CC_MUSIC_DIM_FOOT_MARK)return 2;
    return 0;
}
static inline uint32_t cc_music_dim_retain(unsigned kind,uint32_t blurred){
    if(kind&&((blurred>>24)+(blurred>>16&255u)+(blurred>>8&255u))<=15u)
        return kind==2?CC_MUSIC_DIM_FOOT_MARK:CC_MUSIC_DIM_BG_MARK;
    return blurred|255u;
}
typedef struct {int x,y,w,h;} CcMusicBox;
typedef struct {CcMusicBox foot[CC_MUSIC_FOOT_MAX];unsigned count,background_pixels,footer_pixels,panel_pixels;} CcMusicMask;
typedef struct {CcMusicBox box,clip;unsigned tone;bool footer;} CcMusicBar;
typedef struct {uint16_t left,right;} CcMusicRun;
typedef struct {
    CcMusicRun runs[CC_MUSIC_ROW_RUNS];
    uint16_t count,bg,panel,footer;
} CcMusicRow;

static inline CcMusicBox cc_music_footer(CcMusicBox r){
    if(r.w<145||r.h<72)return(CcMusicBox){0};
    const int h=r.h*18/100;
    return(CcMusicBox){r.x+12,r.y+r.h-h,r.w-24,h-5};
}
static inline bool cc_music_intersection(CcMusicBox a,CcMusicBox b,CcMusicBox *out){
    int l=a.x>b.x?a.x:b.x,t=a.y>b.y?a.y:b.y;
    int r=a.x+a.w<b.x+b.w?a.x+a.w:b.x+b.w,d=a.y+a.h<b.y+b.h?a.y+a.h:b.y+b.h;
    if(r<=l||d<=t)return false;*out=(CcMusicBox){l,t,r-l,d-t};return true;
}
/* Dark glass stays black and legible even at maximum requested transparency.
 * The maximum 44% light transmission is bounded by the dark bar luminance. */
static inline unsigned cc_music_glass_alpha(const CcMusicPrefs *p){
    return 255u-cc_music_limit(p->transparency,0,100)*112u/100u;
}
static inline unsigned cc_music_marker_alpha(uint32_t pixel,const CcMusicPrefs *p){
    unsigned glass=cc_music_glass_alpha(p);
    if(pixel==CC_MUSIC_BG_MARK)return 0;
    if(pixel==CC_MUSIC_DIM_BG_MARK)return 206u;
    if(pixel==CC_MUSIC_DIM_FOOT_MARK)return 218u;
    if(pixel==CC_MUSIC_PANEL_MARK)return glass;
    if(pixel==CC_MUSIC_EDGE_MARK)return glass+((255u-glass)/4u);
    if(pixel==CC_MUSIC_FOOT_MARK)return glass-(glass>118u?(glass-118u)*p->footer_intensity/100u:0u);
    return 255;
}
/* Transform only the band actually uploaded by the raster engine. Existing
 * ordinary scene texture carries the alpha; no duplicate full scene upload.
 * Cached per-row marker runs let scrolling recompute the geometry of only the
 * changed rows, and the optional tint mask is exact (no bounding-box leaks).
 */
static inline void cc_music_decode_row(const uint32_t *src,uint32_t *dst,uint32_t *tint,
                                       unsigned width,CcMusicRow *row,const CcMusicPrefs *p){
    *row=(CcMusicRow){0};int start=-1;
    const unsigned glass=cc_music_glass_alpha(p),edge=cc_music_marker_alpha(CC_MUSIC_EDGE_MARK,p),
        foot=cc_music_marker_alpha(CC_MUSIC_FOOT_MARK,p),border=p->border_glow*255u/100u,
        luminous=p->reactive_color?p->reactive_intensity*142u/100u:0u;
    for(unsigned x=0;x<width;++x){
        uint32_t v=src[x];unsigned a=255,mask=0;
        switch(v){case CC_MUSIC_BG_MARK:a=0;break;case CC_MUSIC_PANEL_MARK:a=glass;break;
            case CC_MUSIC_EDGE_MARK:a=edge;break;case CC_MUSIC_FOOT_MARK:a=foot;break;
            case CC_MUSIC_DIM_BG_MARK:a=206;break;case CC_MUSIC_DIM_FOOT_MARK:a=218;break;default:break;}
        dst[x]=(v&UINT32_C(0xffffff00))|a;
        if(v==CC_MUSIC_BG_MARK||v==CC_MUSIC_DIM_BG_MARK)++row->bg;
        else if(v==CC_MUSIC_PANEL_MARK||v==CC_MUSIC_EDGE_MARK||v==CC_MUSIC_FOOT_MARK||v==CC_MUSIC_DIM_FOOT_MARK){
            ++row->panel;
            if(v==CC_MUSIC_FOOT_MARK||v==CC_MUSIC_DIM_FOOT_MARK){++row->footer;if(start<0)start=(int)x;}
            mask=v==CC_MUSIC_DIM_FOOT_MARK?0u:v==CC_MUSIC_EDGE_MARK?border:luminous;
        }
        if(tint)tint[x]=UINT32_C(0xffffff00)|mask;
        if(v!=CC_MUSIC_FOOT_MARK&&v!=CC_MUSIC_DIM_FOOT_MARK&&start>=0){
            if(row->count<CC_MUSIC_ROW_RUNS)row->runs[row->count++]=(CcMusicRun){(uint16_t)start,(uint16_t)x};
            start=-1;
        }
    }
    if(start>=0&&row->count<CC_MUSIC_ROW_RUNS)row->runs[row->count++]=(CcMusicRun){(uint16_t)start,(uint16_t)width};
}
static inline void cc_music_lane(CcMusicMask *m,int x,int right,int y){
    int found=-1;
    for(unsigned i=0;i<m->count;++i){
        CcMusicBox b=m->foot[i];
        if(y<b.y||y>b.y+b.h||right<=b.x||x>=b.x+b.w)continue;
        if(found<0){
            found=(int)i;
            int l=x<b.x?x:b.x,r=right>b.x+b.w?right:b.x+b.w;
            m->foot[i]=(CcMusicBox){l,b.y,r-l,y-b.y+1};
        }else{
            CcMusicBox a=m->foot[found];
            int l=a.x<b.x?a.x:b.x,r=a.x+a.w>b.x+b.w?a.x+a.w:b.x+b.w;
            int t=a.y<b.y?a.y:b.y;
            m->foot[found]=(CcMusicBox){l,t,r-l,y-t+1};
            m->foot[i]=m->foot[--m->count];--i;
        }
    }
    if(found<0&&m->count<CC_MUSIC_FOOT_MAX)m->foot[m->count++]=(CcMusicBox){x,y,right-x,1};
}
static inline CcMusicMask cc_music_model(const CcMusicRow *rows,int height){
    CcMusicMask m={0};
    for(int y=0;y<height;++y){
        m.background_pixels+=rows[y].bg;m.panel_pixels+=rows[y].panel;m.footer_pixels+=rows[y].footer;
        for(unsigned i=0;i<rows[y].count;++i)cc_music_lane(&m,rows[y].runs[i].left,rows[y].runs[i].right,y);
    }
    unsigned out=0;
    for(unsigned i=0;i<m.count;++i)if(m.foot[i].w>=18&&m.foot[i].h>=3)m.foot[out++]=m.foot[i];
    m.count=out;return m;
}
/* All animation follows measured levels. Smoothing is a bounded display
 * envelope, not an oscillator. Real silence/mute bypasses it immediately. */
static inline unsigned cc_music_level(const unsigned *level,unsigned bands,unsigned slot,unsigned count){
    if(!level||!bands||!count)return 0;
    if(bands==1)return level[0]>100?100:level[0];
    unsigned phase=count>1?slot*(bands-1)*256/(count-1):0,index=phase/256,mix=phase%256;
    if(index>=bands-1){unsigned v=level[bands-1];return v>100?100:v;}
    unsigned a=level[index]>100?100:level[index],b=level[index+1]>100?100:level[index+1];
    return (a*(256-mix)+b*mix+128u)/256u;
}
static inline unsigned cc_music_height(unsigned value,unsigned ceiling){
    if(value>100)value=100;
    return value&&ceiling?(ceiling*value*(200u-value)+9999u)/10000u:0u;
}
static inline unsigned cc_music_smooth(unsigned old,unsigned now,unsigned speed){
    if(now>100)now=100;
    if(old==now)return now;
    unsigned step=now>old?now-old:old-now;
    unsigned divisor=speed==CC_MUSIC_SPEED_FAST?1u:speed==CC_MUSIC_SPEED_SLOW?5u:3u;
    step=(step+divisor-1)/divisor;
    return now>old?old+step:old-step;
}
/* One shared interpolation table per frame, independent of card count. */
typedef struct {unsigned wallpaper[CC_MUSIC_BAR_MAX],micro[CC_MUSIC_MICRO_MAX+1][CC_MUSIC_MICRO_MAX];} CcMusicLevels;
static inline void cc_music_levels(CcMusicLevels *out,const unsigned *samples,unsigned bands,const CcMusicPrefs *p){
    unsigned count=p->bar_count,half=(count+1u)/2u;
    for(unsigned i=0;i<count;++i){unsigned j=i<half?i:count-1-i;out->wallpaper[i]=cc_music_level(samples,bands,j,half);}
    for(unsigned n=1;n<=p->microbars;++n)
        for(unsigned i=0;i<n;++i)out->micro[n][i]=cc_music_level(samples,bands,i,n);
}
static inline unsigned cc_music_background_bars(const CcMusicLevels *levels,const CcMusicPrefs *p,CcMusicBar *out){
    unsigned n=0,count=p->bar_count;
    unsigned ceiling=(CC_MUSIC_HEIGHT-42)*p->bar_height/100u;
    for(unsigned i=0;i<count;++i){
        unsigned h=cc_music_height(levels->wallpaper[i],ceiling);
        int l=(int)(i*CC_MUSIC_WIDTH/count),r=(int)((i+1u)*CC_MUSIC_WIDTH/count),inset=(r-l)/5;
        if(inset<2)inset=2;
        if(h&&r-l>2*inset)out[n++]=(CcMusicBar){{l+inset,CC_MUSIC_HEIGHT-4-(int)h,r-l-2*inset,(int)h},{0,0,CC_MUSIC_WIDTH,CC_MUSIC_HEIGHT},i%CC_MUSIC_TONES,false};
    }
    return n;
}
static inline unsigned cc_music_footer_bars(const CcMusicMask *mask,const CcMusicLevels *levels,const CcMusicPrefs *p,CcMusicBar *out){
    unsigned n=0;if(!p->footer_intensity)return 0;
    for(unsigned i=0;i<mask->count&&i<CC_MUSIC_FOOT_MAX;++i){
        CcMusicBox b=mask->foot[i];unsigned count=(unsigned)(b.w/8);
        if(count>p->microbars)count=p->microbars;if(!count)continue;
        for(unsigned j=0;j<count;++j){
            unsigned h=cc_music_height(levels->micro[count][j],(unsigned)b.h);
            int l=b.x+(int)(j*b.w/count),r=b.x+(int)((j+1)*b.w/count),inset=(r-l)>12?3:1;
            int w=r-l-2*inset;if(w>18)w=18;int x=l+(r-l-w)/2;
            if(h&&w>0)out[n++]=(CcMusicBar){{x,b.y+b.h-(int)h,w,(int)h},b,j%CC_MUSIC_TONES,true};
        }
    }
    return n;
}
static inline CcMusicBox cc_music_glow(CcMusicBar bar,unsigned layer,unsigned glow){
    int spread=layer==0?(bar.footer?3:7):layer==1?(bar.footer?1:3):0;
    spread=(spread*(int)glow+99)/100;
    CcMusicBox r={bar.box.x-spread,bar.box.y-spread,bar.box.w+2*spread,
        layer==3?(bar.box.h<2?bar.box.h:2):bar.box.h+spread};
    CcMusicBox q={0},frame={0};
    if(cc_music_intersection(r,bar.clip,&q))cc_music_intersection(q,(CcMusicBox){0,0,CC_MUSIC_WIDTH,CC_MUSIC_HEIGHT},&frame);
    return frame;
}
/* Native compositor crop/scale: geometry follows the actual source slice,
 * never the logical cursor. Background geometry intentionally does not use
 * this mapping: it remains at the physical screen origin. */
static inline bool cc_music_transform(CcMusicBox box,CcMusicBox src,CcMusicBox dst,CcMusicBox *out){
    CcMusicBox q={0};
    if(src.w<=0||src.h<=0||!cc_music_intersection(box,src,&q))return false;
    int x=dst.x+(q.x-src.x)*dst.w/src.w,y=dst.y+(q.y-src.y)*dst.h/src.h;
    int r=dst.x+(q.x+q.w-src.x)*dst.w/src.w,d=dst.y+(q.y+q.h-src.y)*dst.h/src.h;
    if(r<=x||d<=y)return false;
    *out=(CcMusicBox){x,y,r-x,d-y};return true;
}
