#pragma once
#include <stddef.h>
#include <stdint.h>

/* Contiguous separable 11-tap box, applied twice per axis to approximate a
 * Gaussian. Sliding RGB sums cost the same for every output pixel. Clamping
 * edges keeps the opaque canvas intact: no mosaic/skip taps or edge bleed.
 * Each pass uses distinct source/destination buffers; shade in the final pass. */
enum { CC_BLUR_RADIUS=5,CC_BLUR_DIAMETER=2*CC_BLUR_RADIUS+1 };
static inline int cc_blur_clamp(int p,int limit){return p<0?0:p>=limit?limit-1:p;}
static inline void cc_blur_pass(const uint32_t *src,int src_pitch,uint32_t *dst,int dst_pitch,
                               int width,int height,int vertical,unsigned shade){
    if(!src || !dst || width<=0 || height<=0)return;
    if(shade>256)shade=256;
    const int length=vertical?height:width,lines=vertical?width:height;
    const int step=vertical?src_pitch:1,out_step=vertical?dst_pitch:1;
    for(int l=0;l<lines;++l){
        const uint32_t *p=src+(vertical?l:l*src_pitch);
        uint32_t *q=dst+(vertical?l:l*dst_pitch);
        int r=0,g=0,b=0;
        for(int k=-CC_BLUR_RADIUS;k<=CC_BLUR_RADIUS;++k){
            uint32_t v=p[cc_blur_clamp(k,length)*step];
            r+=(int)(v>>24);g+=(int)((v>>16)&255);b+=(int)((v>>8)&255);
        }
        for(int x=0;x<length;++x){
            unsigned rr=((unsigned)r+(CC_BLUR_DIAMETER/2))/CC_BLUR_DIAMETER;
            unsigned gg=((unsigned)g+(CC_BLUR_DIAMETER/2))/CC_BLUR_DIAMETER;
            unsigned bb=((unsigned)b+(CC_BLUR_DIAMETER/2))/CC_BLUR_DIAMETER;
            q[x*out_step]=((rr*shade/256)<<24)|((gg*shade/256)<<16)|((bb*shade/256)<<8)|255u;
            if(x+1<length){
                uint32_t a=p[cc_blur_clamp(x-CC_BLUR_RADIUS,length)*step],
                         z=p[cc_blur_clamp(x+CC_BLUR_RADIUS+1,length)*step];
                r+=(int)(z>>24)-(int)(a>>24);
                g+=(int)((z>>16)&255)-(int)((a>>16)&255);
                b+=(int)((z>>8)&255)-(int)((a>>8)&255);
            }
        }
    }
}
