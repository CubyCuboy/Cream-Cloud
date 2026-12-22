#pragma once
/* Direct WUT H.264 runtime integration, original CreamCloud adapter. Uses the
 * public WUT h264/decode.h API; no CoffeeFlix/uFlow/FFmpeg-wiiu code is copied.
 * AVIO, demux and software fallback stay in libavformat/libavcodec 8.1. */
#if defined(__WIIU__)
#include <h264/decode.h>
#include <coreinit/cache.h>
#include <malloc.h>
#include <math.h>
#include "video_annexb.h"

/* WUT immediate output can follow decode (not presentation) order. Each
 * submitted access unit owns a distinct destination until its callback is
 * consumed. Sort by actual PTS and release using demux DTS, or the bounded
 * stream reorder depth when DTS is absent. No surface copies. */
enum { CLIP_NATIVE_SLOTS=18, CLIP_NATIVE_POOL_BYTES=40*1024*1024 };
enum { CLIP_SURFACE_FREE, CLIP_SURFACE_DECODING, CLIP_SURFACE_READY, CLIP_SURFACE_READING };
typedef struct {
    uint8_t *pixels;
    unsigned state,stride;
    size_t uv;
    int64_t input_pts,pts;
    enum AVColorRange range;
    enum AVColorSpace space;
} ClipSurface;
typedef struct {
    ClipSurface slots[CLIP_NATIVE_SLOTS];
    unsigned reorder_depth,allocated,callbacks,backward_inputs;
    int64_t watermark,last_pts,callback_pts;
    void *workspace;
    uint8_t *pixels,*packet,*headers;
    size_t bytes,packet_cap,headers_size;
    unsigned nal_bytes,width,height,pitch,padded_height;
    AVFrame *frame;
    bool opened,begun,failed,eof;
    unsigned no_frame;
    enum AVColorSpace colorspace;
    enum AVColorRange color_range;
} ClipNative;

static void clip_native_close(ClipNative *hw)
{
    if(!hw)return;
    /* Ignore callbacks during cancellation/end. Buffers outlive Close. */
    hw->frame=NULL;
    if(hw->begun)H264DECEnd(hw->workspace);
    if(hw->opened)H264DECClose(hw->workspace);
    for(unsigned i=0;i<CLIP_NATIVE_SLOTS;++i)free(hw->slots[i].pixels);
    free(hw->workspace);free(hw->packet);free(hw->headers);
    *hw=(ClipNative){0};
}
static void *clip_native_mem(size_t n)
{
    if(!n || n>48u*1024*1024)return NULL;
    void *p=memalign(1024,n);
    if(!p)return NULL;
    if(H264DECCheckMemSegmentation(p,(uint32_t)n)==H264_ERROR_OK)return p;
    free(p);
    /* The hardware workspace may not cross an address segment. Retry with
     * a larger power-of-two alignment, checking the actual allocation. */
    size_t align=1024;
    while(align<=n)align*=2;
    p=memalign(align,n);
    if(p && H264DECCheckMemSegmentation(p,(uint32_t)n)==H264_ERROR_OK)return p;
    free(p);return NULL;
}
static void clip_native_output(H264DecodeOutput *output)
{
    if(!output || !output->userMemory)return;
    ClipNative *hw=output->userMemory;
    if(!hw->frame || hw->failed)return;
    if(output->frameCount==0)return;
    if(output->frameCount<0 || output->frameCount>CLIP_NATIVE_SLOTS || !output->decodeResults) {
        hw->failed=true;return;
    }
    for(int i=0;i<output->frameCount;++i) {
        const H264DecodeResult *r=output->decodeResults[i];
        size_t uv=0;
        ClipSurface *slot=NULL;
        if(r && r->framebuffer)for(unsigned k=0;k<hw->allocated;++k)
            if(hw->slots[k].state==CLIP_SURFACE_DECODING && hw->slots[k].pixels==r->framebuffer) {
                slot=&hw->slots[k];break;
            }
        if(!slot || r->width<=0 || r->height<=0 || r->nextLine<=0 || !isfinite(r->timestamp) ||
           r->timestamp<-9007199254740991.0 || r->timestamp>9007199254740991.0 ||
           (r->cropEnableFlag && (r->cropLeft || r->cropTop)) ||
           !h264_nv12_layout((unsigned)r->width,(unsigned)r->height,(unsigned)r->nextLine,
                             hw->width,hw->height,hw->pitch,hw->padded_height,hw->bytes,&uv)) {
            hw->failed=true;return;
        }
        slot->uv=uv;slot->stride=(unsigned)r->nextLine;slot->pts=(int64_t)r->timestamp;
        if(hw->callbacks && slot->pts<hw->callback_pts)++hw->backward_inputs;
        hw->callback_pts=slot->pts;
        slot->range=hw->color_range;slot->space=hw->colorspace;
        if(r->vui_parameters_present_flag && r->vui_parameters) {
            if(r->vui_parameters->video_signal_type_present_flag)
                slot->range=r->vui_parameters->video_full_range_flag?AVCOL_RANGE_JPEG:AVCOL_RANGE_MPEG;
            if(r->vui_parameters->colour_description_present_flag)
                slot->space=(enum AVColorSpace)r->vui_parameters->matrix_coefficients;
        }
        slot->state=CLIP_SURFACE_READY;++hw->callbacks;hw->no_frame=0;
    }
}
static bool clip_native_open(ClipNative *hw,const AVCodecParameters *p,AVFrame *frame)
{
    if(!p || !p->extradata || p->extradata_size<7 ||
       p->extradata_size>CLIP_H264_MAX_HEADER || p->extradata[0]!=1)return false;
    const int profile=p->profile<0?p->extradata[1]:p->profile & ~AV_PROFILE_H264_CONSTRAINED;
    const int level=p->level<0?p->extradata[3]:p->level;
    if(p->codec_id!=AV_CODEC_ID_H264 || !frame || p->width<1 || p->height<1 ||
       p->width>1920 || p->height>1088 || (int64_t)p->width*p->height>1920*1088 ||
       (profile!=66 && profile!=77 && profile!=100) || level<10 || level>42 ||
       profile!=p->extradata[1] || p->extradata[3]>42 ||
       (p->format!=AV_PIX_FMT_YUV420P && p->format!=AV_PIX_FMT_YUVJ420P && p->format!=AV_PIX_FMT_NONE) ||
       (p->field_order!=AV_FIELD_UNKNOWN && p->field_order!=AV_FIELD_PROGRESSIVE))return false;
    uint32_t bytes=0;
    hw->headers=malloc(CLIP_H264_MAX_HEADER);
    if(!hw->headers || !h264_avcc_headers(p->extradata,(size_t)p->extradata_size,hw->headers,
        CLIP_H264_MAX_HEADER,&hw->headers_size,&hw->nal_bytes))goto failed;
    if(H264DECMemoryRequirement(profile,level,p->width,p->height,&bytes)!=H264_ERROR_OK ||
       !bytes || bytes>48u*1024*1024)goto failed;
    hw->width=p->width;hw->height=p->height;
    hw->pitch=(hw->width+255u)&~255u;
    hw->padded_height=(hw->height+15u)&~15u;
    hw->bytes=(size_t)hw->pitch*hw->padded_height*3u/2u;
    hw->workspace=clip_native_mem((bytes+31u)&~31u);
    if(!hw->workspace)goto failed;
    hw->watermark=hw->last_pts=AV_NOPTS_VALUE;
    if(p->video_delay>16)goto failed;
    hw->reorder_depth=p->video_delay>0?(unsigned)p->video_delay:(profile==66?0u:2u);
    hw->frame=frame;
    hw->colorspace=p->color_space;hw->color_range=p->color_range;
    if(H264DECInitParam((int32_t)bytes,hw->workspace)!=H264_ERROR_OK ||
       H264DECSetParam_FPTR_OUTPUT(hw->workspace,clip_native_output)!=H264_ERROR_OK ||
       H264DECSetParam_OUTPUT_PER_FRAME(hw->workspace,1)!=H264_ERROR_OK)goto failed;
    void *user=hw;
    if(H264DECSetParam_USER_MEMORY(hw->workspace,&user)!=H264_ERROR_OK ||
       H264DECOpen(hw->workspace)!=H264_ERROR_OK)goto failed;
    hw->opened=true;
    if(H264DECBegin(hw->workspace)!=H264_ERROR_OK)goto failed;
    hw->begun=true;
    return true;
failed:
    clip_native_close(hw);
    return false;
}

static int clip_native_send(ClipNative *hw,const AVPacket *packet)
{
    if(!hw->begun || hw->failed)return AVERROR_EXTERNAL;
    /* All reads/conversion on the worker finish before the next submit. */
    hw->pixels=NULL;
    for(unsigned i=0;i<hw->allocated;++i)
        if(hw->slots[i].state==CLIP_SURFACE_READING)hw->slots[i].state=CLIP_SURFACE_FREE;
    av_frame_unref(hw->frame);
    if(!packet) {
        hw->eof=true;
        /* Capture every flush callback before draining all held PTS in order. */
        int rc=H264DECFlush(hw->workspace);
        if(hw->failed || (rc!=H264_ERROR_OK && rc!=0xe4))return AVERROR_EXTERNAL;
        return 0;
    }
    if(packet->size<=0 || packet->size>CLIP_H264_MAX_ACCESS_UNIT ||
       packet->pts==AV_NOPTS_VALUE || packet->pts>INT64_C(9007199254740991) ||
       packet->pts<-INT64_C(9007199254740991))return AVERROR_INVALIDDATA;
    /* Worst case NALs are one-byte + length, expansion <=2.5x.
     * Keep fixed upper bound to reject malicious or extreme access units. */
    size_t cap=(size_t)packet->size*3u+hw->headers_size+32u;
    if(cap>CLIP_H264_MAX_ACCESS_UNIT+CLIP_H264_MAX_HEADER)cap=CLIP_H264_MAX_ACCESS_UNIT+CLIP_H264_MAX_HEADER;
    cap=(cap+31u)&~31u;
    if(hw->packet_cap<cap) {
        uint8_t *p=memalign(32,cap);
        if(!p)return AVERROR(ENOMEM);
        free(hw->packet);hw->packet=p;hw->packet_cap=cap;
    }
    size_t used=0;
    bool sps=false,picture=false;
    if(!h264_avcc_access_unit(packet->data,(size_t)packet->size,hw->nal_bytes,hw->headers,
       hw->headers_size,(packet->flags&AV_PKT_FLAG_KEY)!=0,hw->packet,hw->packet_cap,
       &used,&sps,&picture))return AVERROR_INVALIDDATA;
    if(packet->dts!=AV_NOPTS_VALUE && hw->watermark!=AV_NOPTS_VALUE && packet->dts<hw->watermark)
        return AVERROR_INVALIDDATA;
    hw->watermark=packet->dts;
    if(!picture)return 0;
    if(sps) {
        int32_t w=0,h=0;
        if(H264DECGetImageSize(hw->packet,(int32_t)used,0,&w,&h)!=H264_ERROR_OK ||
           w<(int)hw->width || h<(int)hw->height || w>(int)hw->pitch || h>(int)hw->padded_height)
            return AVERROR_INVALIDDATA;
    }
    DCFlushRange(hw->packet,(uint32_t)used);
    /* The output allocation is flushed once at creation. Thereafter the CPU
     * only reads it, so another whole-frame writeback before each execute is
     * redundant; invalidate on consumption if this picture is actually used. */
    if(H264DECSetBitstream(hw->workspace,hw->packet,(uint32_t)used,(double)packet->pts)!=H264_ERROR_OK)
        return AVERROR_EXTERNAL;
    unsigned n=0;
    while(n<hw->allocated && hw->slots[n].state!=CLIP_SURFACE_FREE)++n;
    if(n==hw->allocated) {
        if(n>=CLIP_NATIVE_SLOTS || hw->bytes>CLIP_NATIVE_POOL_BYTES/(n+1u))return AVERROR(ENOMEM);
        uint8_t *dst=clip_native_mem(hw->bytes);
        if(!dst)return AVERROR(ENOMEM);
        DCFlushRange(dst,(uint32_t)hw->bytes);
        hw->slots[n].pixels=dst;++hw->allocated;
    }
    ClipSurface *slot=&hw->slots[n];
    slot->state=CLIP_SURFACE_DECODING;slot->input_pts=packet->pts;
    const unsigned before=hw->callbacks;
    int rc=H264DECExecute(hw->workspace,slot->pixels);
    if(hw->failed || (rc!=0xe4 && rc!=H264_ERROR_OK))return AVERROR_EXTERNAL;
    /* Avoid an endless blank player on malformed/unsupported streams. */
    if(before==hw->callbacks && ++hw->no_frame>CLIP_NATIVE_SLOTS)return AVERROR_INVALIDDATA;
    return 0;
}
static void clip_native_sync_pixels(ClipNative *hw)
{
    /* The hardware wrote NV12 outside the PowerPC cache. Only the worker
     * calls this, after callback/execute completed and before conversion. */
    if(hw && hw->pixels && hw->bytes)DCInvalidateRange(hw->pixels,(uint32_t)hw->bytes);
}
static int clip_native_receive(ClipNative *hw)
{
    if(hw->failed)return AVERROR_EXTERNAL;
    ClipSurface *best=NULL;
    unsigned count=0;int64_t pending_min=INT64_MAX;
    for(unsigned i=0;i<hw->allocated;++i) {
        ClipSurface *s=&hw->slots[i];
        if(s->state==CLIP_SURFACE_READY) {
            ++count;if(!best || s->pts<best->pts)best=s;
        } else if(s->state==CLIP_SURFACE_DECODING && s->input_pts<pending_min)pending_min=s->input_pts;
    }
    /* After a flush, any earlier unreturned access unit is a decoder
     * failure; don't silently declare a truncated/partially stale tail OK. */
    if(hw->eof && pending_min!=INT64_MAX && (!best || pending_min<best->pts)) {
        hw->failed=true;return AVERROR_INVALIDDATA;
    }
    if(!best)return hw->eof?AVERROR_EOF:AVERROR(EAGAIN);
    if(!hw->eof && (best->pts>pending_min ||
       (hw->watermark!=AV_NOPTS_VALUE?best->pts>hw->watermark:count<=hw->reorder_depth)))
        return AVERROR(EAGAIN);
    /* A corrupt/unsupported timestamp sequence is safer retried by software
     * than moving the playhead backwards while audio keeps moving forwards. */
    if(hw->last_pts!=AV_NOPTS_VALUE && best->pts<hw->last_pts){hw->failed=true;return AVERROR_INVALIDDATA;}
    for(unsigned i=0;i<hw->allocated;++i)
        if(hw->slots[i].state==CLIP_SURFACE_READING)hw->slots[i].state=CLIP_SURFACE_FREE;
    best->state=CLIP_SURFACE_READING;hw->pixels=best->pixels;hw->last_pts=best->pts;
    AVFrame *f=hw->frame;
    av_frame_unref(f);
    f->width=(int)hw->width;f->height=(int)hw->height;f->format=AV_PIX_FMT_NV12;
    f->data[0]=best->pixels;f->data[1]=best->pixels+best->uv;
    f->linesize[0]=f->linesize[1]=(int)best->stride;f->pts=f->best_effort_timestamp=best->pts;
    f->color_range=best->range;f->colorspace=best->space;
    return 0;
}
#endif
