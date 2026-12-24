#pragma once
#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include <string.h>

enum { CLOUD_MII_SIDE=32,CLOUD_MII_BYTES=CLOUD_MII_SIDE*CLOUD_MII_SIDE*4,
       CLOUD_MII_BASE64=((CLOUD_MII_BYTES+2)/3)*4,
       CLOUD_MII_HIGH_SIDE=96,CLOUD_MII_HIGH_BYTES=CLOUD_MII_HIGH_SIDE*CLOUD_MII_HIGH_SIDE*4,
       CLOUD_MII_PACK_LIMIT=17700,CLOUD_MII_DESC_LIMIT=24576,
       CLOUD_MII_MIN_HIGH=33,CLOUD_MII_FULL_LIMIT=52000 };
#define CLOUD_MII_FORMAT "rgba32-v1"
#define CLOUD_MII_HIGH_FORMAT "rgba-zlib-v2"

typedef struct {
    unsigned side;
    uint8_t rgba[CLOUD_MII_HIGH_BYTES];
} CloudMiiRaster;
typedef struct {
    char id[160],profile[9];
    uint8_t rgba[CLOUD_MII_BYTES];
    uint8_t tile[40*40*4],detail[44*44*4],inspect[76*76*4];
    unsigned source_side;
    bool valid,all_with_saves;
} CloudMii;

static inline bool cloud_mii_profile(const char *id)
{
    return id && strlen(id)==8 && id[0]=='8' &&
        strspn(id,"0123456789abcdefABCDEF")==8;
}
static inline bool cloud_mii_visible(const uint8_t *rgba,size_t bytes)
{
    for(size_t i=3;i<bytes;i+=4)if(rgba[i])return true;
    return false;
}
static inline bool cloud_mii_opaque(const uint8_t *rgba)
{
    return cloud_mii_visible(rgba,CLOUD_MII_BYTES);
}
static inline size_t cloud_mii_encoded_size(size_t bytes){return ((bytes+2)/3)*4;}
static inline void cloud_mii_encode_bytes(const uint8_t *raw,size_t bytes,char *encoded)
{
    static const char chars[]="ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    size_t p=0;
    for(size_t i=0;i<bytes;i+=3) {
        const size_t remaining=bytes-i;
        const unsigned a=raw[i],b=remaining>1?raw[i+1]:0,c=remaining>2?raw[i+2]:0;
        encoded[p++]=chars[a>>2];encoded[p++]=chars[((a&3)<<4)|(b>>4)];
        encoded[p++]=remaining>1?chars[((b&15)<<2)|(c>>6)]:'=';
        encoded[p++]=remaining>2?chars[c&63]:'=';
    }
    encoded[p]=0;
}
static inline void cloud_mii_base64(const uint8_t *rgba,char encoded[CLOUD_MII_BASE64+1])
{
    cloud_mii_encode_bytes(rgba,CLOUD_MII_BYTES,encoded);
}
static inline int cloud_mii_digit(char c)
{
    if(c>='A'&&c<='Z')return c-'A';
    if(c>='a'&&c<='z')return c-'a'+26;
    if(c>='0'&&c<='9')return c-'0'+52;
    return c=='+'?62:c=='/'?63:-1;
}
static inline bool cloud_mii_decode_bytes(const char *encoded,uint8_t *out,size_t bytes)
{
    if(!encoded||!bytes||strlen(encoded)!=cloud_mii_encoded_size(bytes))return false;
    size_t p=0,length=cloud_mii_encoded_size(bytes);
    for(size_t i=0;i<length;i+=4) {
        const int a=cloud_mii_digit(encoded[i]),b=cloud_mii_digit(encoded[i+1]);
        if(a<0||b<0)return false;
        out[p++]=(uint8_t)((a<<2)|(b>>4));
        if(p==bytes)return i+4==length && !(b&15) && encoded[i+2]=='=' && encoded[i+3]=='=';
        int c=cloud_mii_digit(encoded[i+2]);
        if(c<0)return false;
        out[p++]=(uint8_t)((b<<4)|(c>>2));
        if(p==bytes)return i+4==length && !(c&3) && encoded[i+3]=='=';
        int d=cloud_mii_digit(encoded[i+3]);
        if(d<0)return false;
        out[p++]=(uint8_t)((c<<6)|d);
    }
    return p==bytes;
}
static inline bool cloud_mii_decode(const char *encoded,uint8_t *out)
{
    return cloud_mii_decode_bytes(encoded,out,CLOUD_MII_BYTES)&&cloud_mii_opaque(out);
}
typedef struct { unsigned start,end,lo,hi;bool area; } CloudMiiAxis;
/* Area coverage when reducing, center-aligned bilinear when enlarging. No
 * nearest-neighbor stairs and no dark fringe from transparent source texels. */
static inline CloudMiiAxis cloud_mii_axis(unsigned s,unsigned d,unsigned i)
{
    CloudMiiAxis a={0,0,0,0,s>d};
    if(a.area){
        a.start=i*s*256/d;a.end=(i+1)*s*256/d;
        a.lo=a.start>>8;a.hi=(a.end-1)>>8;
    }else{
        int fp=(int)((2*i+1)*s*128/d)-128;
        if(fp<0)fp=0;
        if((unsigned)fp>(s-1)*256)fp=(int)((s-1)*256);
        a.start=(unsigned)fp&255;a.lo=(unsigned)fp>>8;a.hi=a.lo+(a.lo+1<s&&a.start);
    }
    return a;
}
static inline unsigned cloud_mii_weight(CloudMiiAxis a,unsigned i)
{
    if(!a.area)return a.lo==a.hi?256:i==a.lo?256-a.start:a.start;
    unsigned start=i*256,end=start+256;
    return (a.end<end?a.end:end)-(a.start>start?a.start:start);
}
static inline void cloud_mii_sample(const uint8_t *src,unsigned sw,unsigned sh,
                                    unsigned dw,unsigned dh,unsigned x,unsigned y,uint8_t *dst)
{
    CloudMiiAxis ax=cloud_mii_axis(sw,dw,x),ay=cloud_mii_axis(sh,dh,y);
    uint64_t r=0,g=0,b=0,alpha=0,weight=0;
    for(unsigned yy=ay.lo;yy<=ay.hi;++yy)for(unsigned xx=ax.lo;xx<=ax.hi;++xx){
        unsigned w=cloud_mii_weight(ax,xx)*cloud_mii_weight(ay,yy);
        const uint8_t *p=src+((size_t)yy*sw+xx)*4;
        unsigned aw=w*p[3];
        weight+=w;alpha+=aw;r+=(uint64_t)aw*p[0];g+=(uint64_t)aw*p[1];b+=(uint64_t)aw*p[2];
    }
    dst[3]=weight?(uint8_t)((alpha+weight/2)/weight):0;
    if(alpha&&dst[3]){
        dst[0]=(uint8_t)((r+alpha/2)/alpha);dst[1]=(uint8_t)((g+alpha/2)/alpha);dst[2]=(uint8_t)((b+alpha/2)/alpha);
    }else dst[0]=dst[1]=dst[2]=0;
}
static inline void cloud_mii_resample(const uint8_t *src,unsigned sw,unsigned sh,uint8_t *dst,unsigned dw,unsigned dh)
{
    for(unsigned y=0;y<dh;++y)for(unsigned x=0;x<dw;++x)
        cloud_mii_sample(src,sw,sh,dw,dh,x,y,dst+((size_t)y*dw+x)*4);
}
static inline bool cloud_mii_make_square(const uint8_t *src,unsigned sw,unsigned sh,CloudMiiRaster *out)
{
    if(!src||!sw||!sh||sw>256||sh>256||!cloud_mii_visible(src,(size_t)sw*sh*4))return false;
    unsigned max=sw>sh?sw:sh,side=max>CLOUD_MII_HIGH_SIDE?CLOUD_MII_HIGH_SIDE:max;
    unsigned w=(sw*side+max/2)/max,h=(sh*side+max/2)/max;
    if(!w)w=1;if(!h)h=1;
    out->side=side;
    memset(out->rgba,0,(size_t)side*side*4);
    for(unsigned y=0;y<h;++y)for(unsigned x=0;x<w;++x)
        cloud_mii_sample(src,sw,sh,w,h,x,y,out->rgba+((size_t)(y+(side-h)/2)*side+x+(side-w)/2)*4);
    return cloud_mii_visible(out->rgba,(size_t)side*side*4);
}
/* Original v1 thumbnails on Wii U used a 96px icon then sampled every
 * third texel, truncating per interpolation pass. Desktop/Android used
 * endpoint-aligned bilinear on the original image with a single truncation.
 * Compare known local pixels against a validated legacy image, never infer a
 * portrait from a profile number or a similar-looking preview. */
static inline bool cloud_mii_old_preview_equals(const uint8_t *src,unsigned sw,unsigned sh,
                                                const uint8_t *expected,bool wii)
{
    unsigned side=wii?96:CLOUD_MII_SIDE,step=wii?3:1;
    for(unsigned y=0;y<CLOUD_MII_SIDE;++y)for(unsigned x=0;x<CLOUD_MII_SIDE;++x){
        unsigned fx=x*step*(sw-1)*256/(side-1),fy=y*step*(sh-1)*256/(side-1);
        unsigned sx=fx>>8,sy=fy>>8,nx=sx+(sx+1<sw),ny=sy+(sy+1<sh);
        unsigned tx=fx&255,ty=fy&255;
        const uint8_t *a=src+4*(sy*sw+sx),*b=src+4*(sy*sw+nx),
                      *c=src+4*(ny*sw+sx),*d=src+4*(ny*sw+nx);
        for(unsigned i=0;i<4;++i){
            unsigned top=a[i]*(256-tx)+b[i]*tx,bottom=c[i]*(256-tx)+d[i]*tx;
            unsigned value=wii?(((top>>8)*(256-ty)+(bottom>>8)*ty)>>8):
                               ((top*(256-ty)+bottom*ty)>>16);
            if(value!=*expected++)return false;
        }
    }
    return true;
}
static inline bool cloud_mii_source_matches(const uint8_t *src,unsigned sw,unsigned sh,
                                             const CloudMiiRaster *square,const uint8_t *legacy)
{
    uint8_t reduced[CLOUD_MII_BYTES];
    cloud_mii_resample(square->rgba,square->side,square->side,reduced,CLOUD_MII_SIDE,CLOUD_MII_SIDE);
    return !memcmp(reduced,legacy,sizeof(reduced))||cloud_mii_old_preview_equals(src,sw,sh,legacy,true)||
           cloud_mii_old_preview_equals(src,sw,sh,legacy,false);
}
static inline void cloud_mii_fitted(const uint8_t *src,unsigned side,uint8_t *dst,unsigned box)
{
    /* Never stretch a 32px-only backup into a 76px face. Keep its whole-image
     * footprint at native logical size, centered in the unchanged UI slot. */
    if(side>=box){cloud_mii_resample(src,side,side,dst,box,box);return;}
    unsigned pad=(box-side)/2;
    memset(dst,0,(size_t)box*box*4);
    for(unsigned y=0;y<side;++y)
        memcpy(dst+((size_t)(pad+y)*box+pad)*4,src+(size_t)y*side*4,(size_t)side*4);
}
static inline void cloud_mii_prepare(CloudMii *out,const uint8_t *src,unsigned side)
{
    out->source_side=side;
    cloud_mii_fitted(src,side,out->tile,40);
    cloud_mii_fitted(src,side,out->detail,44);
    cloud_mii_fitted(src,side,out->inspect,76);
}
static inline const uint8_t *cloud_mii_picture(const CloudMii *out,unsigned side)
{
    if(!out||!out->valid)return NULL;
    switch(side){case 40:return out->tile;case 44:return out->detail;case 76:return out->inspect;default:return NULL;}
}
