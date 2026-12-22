#pragma once
/* Convert directly into the UI renderer's known-good numeric RGBA8888
 * representation. Decoder output can be three planar Y/U/V channels or
 * native NV12, with padded pitch. Use coefficient lookup tables rather
 * than multiplies for each source sample. */
#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>
#include <libavutil/frame.h>
#include <libavutil/pixfmt.h>

static inline unsigned clip_clamp_rgb(int value)
{
    return value<0?0:value>255?255:(unsigned)value;
}
static bool clip_fast_rgba_stride(const AVFrame *f,uint32_t *dst,unsigned w,unsigned h,unsigned stride)
{
    if(!f || !dst || !w || !h || w>640 || h>360 || stride<w || stride>640 ||
       f->width<1 || f->height<1 || f->width>1920 || f->height>1280 ||
       (unsigned)f->width<w || (unsigned)f->height<h ||
       (f->format!=AV_PIX_FMT_YUV420P && f->format!=AV_PIX_FMT_YUVJ420P &&
        f->format!=AV_PIX_FMT_NV12) || !f->data[0] || !f->data[1] ||
       f->linesize[0]<f->width || (f->flags&AV_FRAME_FLAG_INTERLACED) ||
       (f->colorspace!=AVCOL_SPC_UNSPECIFIED && f->colorspace!=AVCOL_SPC_BT709 &&
        f->colorspace!=AVCOL_SPC_SMPTE170M && f->colorspace!=AVCOL_SPC_BT470BG))return false;
    const bool nv12=f->format==AV_PIX_FMT_NV12;
    const int chroma=(f->width+1)/2;
    if(f->linesize[1]<(nv12?2*chroma:chroma) ||
       (!nv12 && (!f->data[2] || f->linesize[2]<chroma)))return false;
    const bool full=f->format==AV_PIX_FMT_YUVJ420P || f->color_range==AVCOL_RANGE_JPEG;
    const bool bt709=f->colorspace==AVCOL_SPC_BT709;
    const int my=full?256:298,yo=full?0:16;
    const int rv=bt709?(full?403:459):(full?359:409);
    const int gu=bt709?(full?48:55):(full?88:100);
    const int gv=bt709?(full?120:136):(full?183:208);
    const int bu=bt709?(full?475:541):(full?454:516);
    int yl[256],rvl[256],gul[256],gvl[256],bul[256];
    for(int i=0;i<256;++i) {
        yl[i]=(i-yo)*my+128;rvl[i]=(i-128)*rv;
        gul[i]=(i-128)*gu;gvl[i]=(i-128)*gv;bul[i]=(i-128)*bu;
    }
    unsigned col[640],uvcol[640];
    for(unsigned x=0;x<w;++x){col[x]=x*(unsigned)f->width/w;uvcol[x]=(col[x]/2u)*(nv12?2u:1u);}
    for(unsigned y=0;y<h;++y) {
        const unsigned row=y*(unsigned)f->height/h;
        const uint8_t *ly=f->data[0]+(size_t)row*f->linesize[0];
        const uint8_t *lu=f->data[1]+(size_t)(row/2)*f->linesize[1];
        const uint8_t *lv=nv12?lu+1:f->data[2]+(size_t)(row/2)*f->linesize[2];
        uint32_t *out=dst+(size_t)y*stride;
        for(unsigned x=0;x<w;++x) {
            const int yy=yl[ly[col[x]]],u=lu[uvcol[x]],v=lv[uvcol[x]];
            unsigned r=clip_clamp_rgb((yy+rvl[v])>>8);
            unsigned g=clip_clamp_rgb((yy-gul[u]-gvl[v])>>8);
            unsigned b=clip_clamp_rgb((yy+bul[u])>>8);
            out[x]=(r<<24)|(g<<16)|(b<<8)|255u;
        }
        /* Edge extension avoids a texel from old padding at the crop edge. */
        for(unsigned x=w;x<stride;++x)out[x]=out[w-1];
    }
    return true;
}

/* Legacy compact consumer and host pattern tests. */
static bool clip_fast_rgba(const AVFrame *f,uint32_t *dst,unsigned w,unsigned h)
{
    return clip_fast_rgba_stride(f,dst,w,h,w);
}

/* Legacy 16-bit packing helpers retained only for reference tests. Do not
 * upload this format to GX2: the SDL Wii U ARGB1555 component map is unsafe. */
static inline uint16_t clip_argb1555_pack(unsigned r,unsigned g,unsigned b)
{
    return (uint16_t)(0x8000u|((r>>3)<<10)|((g>>3)<<5)|(b>>3));
}
static inline uint32_t clip_argb1555_rgba(uint16_t pixel)
{
    const unsigned r=(pixel>>10)&31u,g=(pixel>>5)&31u,b=pixel&31u;
    return (((r<<3)|(r>>2))<<24)|(((g<<3)|(g>>2))<<16)|(((b<<3)|(b>>2))<<8)|255u;
}
static bool clip_fast_argb1555(const AVFrame *f,uint16_t *dst,unsigned w,unsigned h)
{
    if(!f || !dst || !w || !h || w>434 || h>244 ||
       f->width<1 || f->height<1 || f->width>1280 || f->height>1280 ||
       (unsigned)f->width<w || (unsigned)f->height<h ||
       (f->format!=AV_PIX_FMT_YUV420P && f->format!=AV_PIX_FMT_YUVJ420P) ||
       !f->data[0] || !f->data[1] || !f->data[2] ||
       f->linesize[0]<f->width || f->linesize[1]<(f->width+1)/2 ||
       f->linesize[2]<(f->width+1)/2 || (f->flags&AV_FRAME_FLAG_INTERLACED) ||
       (f->colorspace!=AVCOL_SPC_UNSPECIFIED && f->colorspace!=AVCOL_SPC_BT709 &&
        f->colorspace!=AVCOL_SPC_SMPTE170M && f->colorspace!=AVCOL_SPC_BT470BG))return false;
    const bool full=f->format==AV_PIX_FMT_YUVJ420P || f->color_range==AVCOL_RANGE_JPEG;
    const bool bt709=f->colorspace==AVCOL_SPC_BT709;
    const int my=full?256:298,yo=full?0:16;
    const int rv=bt709?(full?403:459):(full?359:409);
    const int gu=bt709?(full?48:55):(full?88:100);
    const int gv=bt709?(full?120:136):(full?183:208);
    const int bu=bt709?(full?475:541):(full?454:516);
    int yl[256],rv_l[256],gu_l[256],gv_l[256],bu_l[256];
    for(int i=0;i<256;++i) {
        yl[i]=(i-yo)*my+128;rv_l[i]=(i-128)*rv;
        gu_l[i]=(i-128)*gu;gv_l[i]=(i-128)*gv;bu_l[i]=(i-128)*bu;
    }
    unsigned col[434],uvcol[434];
    for(unsigned x=0;x<w;++x){col[x]=x*(unsigned)f->width/w;uvcol[x]=col[x]/2;}
    for(unsigned y=0;y<h;++y) {
        const unsigned row=y*(unsigned)f->height/h;
        const uint8_t *ly=f->data[0]+(size_t)row*f->linesize[0];
        const uint8_t *lu=f->data[1]+(size_t)(row/2)*f->linesize[1];
        const uint8_t *lv=f->data[2]+(size_t)(row/2)*f->linesize[2];
        for(unsigned x=0;x<w;++x) {
            const int yy=yl[ly[col[x]]],u=lu[uvcol[x]],v=lv[uvcol[x]];
            const unsigned r=clip_clamp_rgb((yy+rv_l[v])>>8);
            const unsigned g=clip_clamp_rgb((yy-gu_l[u]-gv_l[v])>>8);
            const unsigned b=clip_clamp_rgb((yy+bu_l[u])>>8);
            *dst++=clip_argb1555_pack(r,g,b);
        }
    }
    return true;
}
