#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* Optional private PNG: use the visible bounding box and infer the fingertip
 * from the uppermost solid pixels. The caller bounds the image to 192x192. */
typedef struct { unsigned left,top,width,height,tip_x,tip_y; } PointerArtBounds;
static inline bool pointer_art_bounds(const uint8_t *rgba,unsigned width,unsigned height,PointerArtBounds *out)
{
    if(!rgba || !out || width<8 || height<8 || width>192 || height>192)return false;
    unsigned l=width,t=height,r=0,b=0,count=0;
    for(unsigned y=0;y<height;++y)for(unsigned x=0;x<width;++x) {
        if(rgba[((size_t)y*width+x)*4+3]<16)continue;
        if(x<l)l=x; if(y<t)t=y; if(x>r)r=x; if(y>b)b=y;
        ++count;
    }
    if(!count || r-l<4 || b-t<7 || count==(size_t)width*height)return false;
    unsigned tip_x=(l+r)/2,tip_y=t;
    for(unsigned y=t;y<=b;++y) {
        unsigned n=0,sum=0;
        for(unsigned x=l;x<=r;++x)if(rgba[((size_t)y*width+x)*4+3]>=148){sum+=x;++n;}
        if(n){tip_x=sum/n;tip_y=y;break;}
    }
    *out=(PointerArtBounds){l,t,r-l+1,b-t+1,tip_x-l,tip_y-t};
    return true;
}

/* Neutral glove shading stays as authored; only saturated pixels get the
 * chosen theme. Mix by chroma, preserving highlights/shadows by luminance. */
static inline unsigned pointer_art_luma(unsigned r,unsigned g,unsigned b)
{
    return (77*r+150*g+29*b+128)>>8;
}
static inline unsigned pointer_art_shade(unsigned base,unsigned source_luma,unsigned tint_luma)
{
    if(source_luma>=tint_luma) {
        unsigned delta=source_luma-tint_luma,range=255-tint_luma;
        return range?base+(255-base)*delta/range:base;
    }
    return tint_luma?base*source_luma/tint_luma:base;
}
static inline uint32_t pointer_art_tint(const uint8_t *p,uint32_t accent)
{
    const unsigned r=p[0],g=p[1],b=p[2],a=p[3];
    if(!a)return 0;
    unsigned max=r>g?r:g;if(b>max)max=b;
    unsigned min=r<g?r:g;if(b<min)min=b;
    unsigned chroma=max-min;
    /* Gray fingers and antialiased neutral edge must never be painted flat. */
    if(chroma<=18)return (r<<24)|(g<<16)|(b<<8)|a;
    const unsigned luma=pointer_art_luma(r,g,b);
    const unsigned ar=accent>>24,ag=(accent>>16)&255u,ab=(accent>>8)&255u;
    const unsigned al=pointer_art_luma(ar,ag,ab);
    /* Use full recolor for saturated source pixels; transition smoothly. */
    unsigned mix=(chroma-18)*255u/54u;if(mix>255)mix=255;
    const unsigned rr=(r*(255-mix)+pointer_art_shade(ar,luma,al)*mix+127)/255;
    const unsigned gg=(g*(255-mix)+pointer_art_shade(ag,luma,al)*mix+127)/255;
    const unsigned bb=(b*(255-mix)+pointer_art_shade(ab,luma,al)*mix+127)/255;
    return (rr<<24)|(gg<<16)|(bb<<8)|a;
}

/* The local, pointed pose sometimes has a tinted contour and P1 numeral
 * (the bundled grab originally has a black contour). Sample only color
 * ramps from that actual reference; never replace or rescale the grip's
 * silhouette, alpha, numeral geometry or IR hotspot. */
typedef struct {
    uint32_t edge[4],mark[2];
    bool colored,numbered;
} PointerArtLook;
typedef struct {unsigned red,green,blue,count;} PointerArtSample;
static inline unsigned pointer_art_chroma(const uint8_t *p){
    unsigned hi=p[0],lo=p[0];if(p[1]>hi)hi=p[1];if(p[2]>hi)hi=p[2];
    if(p[1]<lo)lo=p[1];if(p[2]<lo)lo=p[2];return hi-lo;
}
static inline bool pointer_art_deep_color(const uint8_t *p){
    return p[3]>=128&&pointer_art_chroma(p)>=55&&pointer_art_luma(p[0],p[1],p[2])<150;
}
static inline void pointer_art_sample(PointerArtSample *s,const uint8_t *p){
    s->red+=p[0];s->green+=p[1];s->blue+=p[2];++s->count;
}
static inline uint32_t pointer_art_average(PointerArtSample s){
    return s.count?((s.red/s.count)<<24)|((s.green/s.count)<<16)|((s.blue/s.count)<<8)|255u:0;
}
static inline unsigned pointer_art_clip(unsigned a,unsigned b){return a<b?a:b;}
static inline PointerArtLook pointer_art_reference_look(const uint8_t *rgba,unsigned stride,PointerArtBounds box){
    PointerArtLook result={0};
    if(!rgba||!box.width||!box.height||box.left+box.width>stride||stride>192||
       box.top+box.height>192)return result;
    PointerArtSample contour[4]={{0}},mark[2]={{0}};
    unsigned sampled_rows=0;
    for(unsigned y=0;y<box.height;++y){
        const uint8_t *row=rgba+((size_t)(box.top+y)*stride+box.left)*4;
        unsigned l=0,r=box.width-1;
        while(l<r&&row[4*l+3]<128)++l;
        while(r>l&&row[4*r+3]<128)--r;
        if(l==r)continue;
        unsigned bin=pointer_art_clip(y*4/box.height,3);
        bool found=false;
        for(unsigned side=0;side<2;++side){
            const uint8_t *best=NULL;unsigned saturation=0;
            for(unsigned d=0;d<3&&d<=r-l;++d){
                const uint8_t *p=row+4*(side?r-d:l+d);
                if(pointer_art_deep_color(p)&&pointer_art_chroma(p)>saturation){best=p;saturation=pointer_art_chroma(p);}
            }
            if(best){pointer_art_sample(&contour[bin],best);found=true;}
        }
        sampled_rows+=found;
        /* The existing P1 lies in the inner palm, never along the edge. */
        if(y*100>=52*box.height&&y*100<88*box.height)
            for(unsigned x=box.width*3/10;x<box.width*7/10;++x)
                if(x>=l+3&&x+3<=r&&pointer_art_deep_color(row+4*x))
                    pointer_art_sample(&mark[y*100<72*box.height?0:1],row+4*x);
    }
    /* Only adapt a true colored contour, not random colored fill pixels or
     * an ordinary black-outline glove. This keeps unknown PNGs compatible. */
    if(sampled_rows*2<box.height)return result;
    for(unsigned i=0;i<4;++i){
        unsigned closest=i;
        for(unsigned d=1;!contour[closest].count&&d<4;++d){
            if(i>=d&&contour[i-d].count)closest=i-d;
            else if(i+d<4&&contour[i+d].count)closest=i+d;
        }
        result.edge[i]=pointer_art_average(contour[closest]);
    }
    if(!result.edge[0]||!result.edge[3])return (PointerArtLook){0};
    result.colored=true;
    if(mark[0].count+mark[1].count>=3){
        result.numbered=true;
        result.mark[0]=pointer_art_average(mark[0].count?mark[0]:mark[1]);
        result.mark[1]=pointer_art_average(mark[1].count?mark[1]:mark[0]);
    }
    return result;
}
static inline uint32_t pointer_art_blend(uint32_t a,uint32_t b,unsigned weight){
    if(weight>255)weight=255;
    uint32_t out=255;
    for(unsigned s=8;s<=24;s+=8)
        out|=(((((a>>s)&255u)*(255-weight)+((b>>s)&255u)*weight+127)/255)&255u)<<s;
    return out;
}
/* A smooth source-color ramp; the final theme recolor is precisely the same
 * pointer_art_tint used on the pointing pose. */
static inline uint32_t pointer_art_ramp(const uint32_t *colors,unsigned count,unsigned y,unsigned h){
    if(h<=1||count<=1)return colors[0];
    unsigned q=y*(count-1)*255/(h-1),i=q/255;
    if(i>=count-1)return colors[count-1];
    return pointer_art_blend(colors[i],colors[i+1],q%255);
}
static inline uint32_t pointer_art_grip_match(const PointerArtLook *look,const uint8_t *p,uint32_t accent,
        unsigned x,unsigned y,unsigned w,unsigned h){
    if(!look||!look->colored||!w||!h||!p[3])return pointer_art_tint(p,accent);
    const unsigned luma=pointer_art_luma(p[0],p[1],p[2]);
    const unsigned chroma=pointer_art_chroma(p);
    uint32_t neutral=(luma<<24)|(luma<<16)|(luma<<8)|255u;
    uint32_t color=neutral;
    if(x*100>=28*w&&x*100<72*w&&y*100>=36*h&&y*100<86*h&&chroma>18&&luma<180){
        /* Retain the exact real P1 and its anti-aliased strokes: recolor
         * their existing coverage rather than drawing a new character. */
        if(!look->numbered)return pointer_art_tint(p,accent);
        unsigned start=h*36/100,end=h*86/100;
        uint32_t marker=pointer_art_ramp(look->mark,2,y-start,end-start);
        unsigned weight=luma<=118?255:(180-luma)*255/62;
        color=pointer_art_blend(neutral,marker,weight);
    }else if(luma<125){
        /* Pure black and dark neutral seams adopt the pointed outline.
         * Fade into the original hand shading without touching its alpha. */
        uint32_t edge=pointer_art_ramp(look->edge,4,y,h);
        unsigned weight=luma<=65?255:(125-luma)*255/60;
        color=pointer_art_blend(neutral,edge,weight);
    }
    const uint8_t rebased[]={(uint8_t)(color>>24),(uint8_t)(color>>16),(uint8_t)(color>>8),p[3]};
    return pointer_art_tint(rebased,accent);
}

/* Reconstruct the existing local pose at 3x using bounded cubic sampling
 * of its own premultiplied RGBA. Nothing is drawn, dilated, or invented.
 * Sample centers align to the original pixels; the caller scales its exact
 * crop and hotspot instead of detecting a new silhouette after filtering. */
static inline int pointer_art_clamp_index(int n,int length){return n<0?0:n>=length?length-1:n;}
static inline int pointer_art_cubic(int a,int b,int c,int d,unsigned t){
    /* Catmull-Rom, limited to the two bracketing samples. Clamping prevents
     * alpha ringing or colored fringes on the transparent hand contour. */
    int64_t q=t,q2=q*q,q3=q2*q;
    int64_t num=2*(int64_t)b*256*256*256+
        ((int64_t)c-a)*q*256*256+
        (2*(int64_t)a-5*(int64_t)b+4*(int64_t)c-d)*q2*256+
        (-(int64_t)a+3*(int64_t)b-3*(int64_t)c+d)*q3;
    int value=(int)((num+(num>=0?16777216:-16777216))/33554432);
    const int lo=b<c?b:c,hi=b>c?b:c;
    return value<lo?lo:value>hi?hi:value;
}
static inline void pointer_art_axis(unsigned x,unsigned factor,int *origin,unsigned *phase){
    const int pos=(int)(((2*x+1)*128u)/factor)-128;
    const int i=pos>=0?pos/256:(pos-255)/256;
    *origin=i;*phase=(unsigned)(pos-i*256);
}
static inline bool pointer_art_upscale(const uint8_t *rgba,unsigned stride,PointerArtBounds b,
    unsigned factor,uint8_t *target){
    if(!rgba||!target||factor<2||factor>4||!b.width||!b.height||b.left+b.width>stride||
       stride>192||b.top+b.height>192||b.width*factor>192||b.height*factor>192)return false;
    const unsigned w=b.width*factor,h=b.height*factor;
    for(unsigned y=0;y<h;++y)for(unsigned x=0;x<w;++x){
        int ix,iy;unsigned fx,fy;pointer_art_axis(x,factor,&ix,&fx);pointer_art_axis(y,factor,&iy,&fy);
        int color[4];
        for(unsigned k=0;k<4;k++){
            int rows[4];
            for(int dy=-1;dy<=2;dy++){
                const unsigned sy=(unsigned)pointer_art_clamp_index(iy+dy,(int)b.height);
                int p[4];
                for(int dx=-1;dx<=2;dx++){
                    const unsigned sx=(unsigned)pointer_art_clamp_index(ix+dx,(int)b.width);
                    const uint8_t *src=rgba+((size_t)(b.top+sy)*stride+b.left+sx)*4;
                    p[dx+1]=k==3?src[3]:(int)src[k]*src[3];
                }
                rows[dy+1]=pointer_art_cubic(p[0],p[1],p[2],p[3],fx);
            }
            color[k]=pointer_art_cubic(rows[0],rows[1],rows[2],rows[3],fy);
        }
        uint8_t *dst=target+4*((size_t)y*w+x);const int alpha=color[3];dst[3]=(uint8_t)alpha;
        for(unsigned k=0;k<3;k++){
            const int p=color[k]>alpha*255?alpha*255:color[k];
            dst[k]=(uint8_t)(alpha?(p+alpha/2)/alpha:0);
        }
    }
    return true;
}
