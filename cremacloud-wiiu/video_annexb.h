#pragma once
#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include <string.h>

/* Bounded H.264 AVC decoder configuration and access unit conversion, under
 * CreamCloud project terms. Do not give an unchecked length to h264.rpl. */
enum { CLIP_H264_MAX_ACCESS_UNIT = 8*1024*1024, CLIP_H264_MAX_HEADER = 64*1024 };
static inline bool h264_append_nal(uint8_t *dst,size_t cap,size_t *length,const uint8_t *src,size_t n)
{
    if(!dst || !length || !src || !n || *length>cap || cap-*length<4 || n>cap-*length-4)return false;
    uint8_t *p=dst+*length;
    p[0]=p[1]=p[2]=0;p[3]=1;memcpy(p+4,src,n);*length+=n+4;
    return true;
}

/* avcC may include high-profile extension fields following the PPS list;
 * these are not supplied as SPS/PPS. Only 8-bit Baseline/Main/High is admitted
 * by the native adapter. Profile/level checked again at the WUT boundary. */
static inline bool h264_avcc_headers(const uint8_t *src,size_t n,uint8_t *dst,size_t cap,
                                    size_t *used,unsigned *nal_bytes)
{
    if(!src || !dst || !used || !nal_bytes || n<7 || src[0]!=1)return false;
    *used=0;*nal_bytes=(src[4]&3u)+1u;
    if(*nal_bytes==3)return false; /* reserved length size */
    size_t pos=6;
    unsigned count=src[5]&31u;
    if(count!=1)return false; /* single stable SPS/PPS; switch sets in software */
    for(unsigned kind=7;kind<=8;++kind) {
        if(kind==8){if(pos>=n)return false;count=src[pos++];}
        if(count!=1)return false;
        for(unsigned k=0;k<count;++k) {
            if(pos>n || n-pos<2)return false;
            const size_t size=((size_t)src[pos]<<8)|src[pos+1];pos+=2;
            if(!size || size>n-pos || (src[pos]&31u)!=kind ||
               !h264_append_nal(dst,cap,used,src+pos,size))return false;
            pos+=size;
        }
    }
    return true;
}
/* Stable parameter sets keep the allocated native workspace valid.
 * Reject an in-band configuration change; software interprets it safely. */
static inline bool h264_known_config(const uint8_t *headers,size_t header_size,
                                      const uint8_t *nal,size_t n,unsigned type)
{
    if(!headers || header_size<5)return false;
    for(size_t start=0;start+4<header_size;) {
        if(headers[start] || headers[start+1] || headers[start+2] || headers[start+3]!=1)return false;
        size_t end=start+4;
        while(end+4<header_size && (headers[end] || headers[end+1] || headers[end+2] || headers[end+3]!=1))++end;
        if(end+4>=header_size)end=header_size;
        const uint8_t *known=headers+start+4;
        if((known[0]&31u)==type)return n==end-start-4 && !memcmp(known,nal,n);
        start=end;
    }
    return false;
}
static inline bool h264_avcc_access_unit(const uint8_t *src,size_t n,unsigned nal_bytes,
    const uint8_t *headers,size_t headers_size,bool key,uint8_t *dst,size_t cap,size_t *used,
    bool *has_sps,bool *has_picture)
{
    if(!src || !dst || !used || !has_sps || !has_picture || !n || n>CLIP_H264_MAX_ACCESS_UNIT ||
       nal_bytes<1 || nal_bytes>4 || nal_bytes==3)return false;
    *used=0;*has_sps=*has_picture=false;
    if(key) {
        if(!headers || !headers_size || headers_size>cap)return false;
        memcpy(dst,headers,headers_size);*used=headers_size;*has_sps=true;
    }
    for(size_t pos=0;pos<n;) {
        if(n-pos<nal_bytes)return false;
        uint32_t size=0;
        for(unsigned j=0;j<nal_bytes;++j)size=(size<<8)|src[pos++];
        if(!size || size>n-pos || (src[pos]&0x80u))return false;
        const unsigned type=src[pos]&31u;
        if(!type || type>23)return false; /* no packetization aggregation/fragments */
        if((type==7 || type==8) && !h264_known_config(headers,headers_size,src+pos,size,type))return false;
        *has_sps|=type==7;*has_picture|=type>=1 && type<=5;
        if(!h264_append_nal(dst,cap,used,src+pos,size))return false;
        pos+=size;
    }
    return true;
}

/* Frame geometry reported by the callback, not by the container alone. The
 * chroma base follows the coded (padded) height and reported line pitch.
 * Frame pointers are accepted only inside the allocation we supplied. */
static inline bool h264_nv12_layout(unsigned reported_w,unsigned reported_h,unsigned stride,
    unsigned visible_w,unsigned visible_h,unsigned alloc_stride,unsigned alloc_h,
    size_t allocation,size_t *uv_offset)
{
    if(!uv_offset || !visible_w || !visible_h || !reported_w || !reported_h ||
       reported_w<visible_w || reported_h<visible_h || reported_w>alloc_stride ||
       reported_h>alloc_h || stride<reported_w || stride>alloc_stride ||
       stride<(visible_w+1u)/2u*2u)return false;
    if((size_t)reported_h>allocation/stride)return false;
    const size_t y=(size_t)reported_h*stride;
    const size_t rows=(visible_h+1u)/2u;
    if(rows>(allocation-y)/stride)return false;
    *uv_offset=y;
    return true;
}
