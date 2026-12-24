#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* WUT WPAD_SPEAKER_CMD_ON initializes Yamaha 4-bit ADPCM at 3000 Hz.
 * Forty decoded mono samples occupy one 20-byte report. The decoder keeps
 * predictive state for the lifetime of the enabled hardware speaker.
 * Only initialize WENC_RESET when the physical speaker is (re)initialized. */
enum { REMOTE_RATE=3000,REMOTE_REPORT_SAMPLES=40,REMOTE_REPORT_BYTES=20,
       REMOTE_PCM_LIMIT=6000,REMOTE_PEAK=30000 };
/* Symmetric windowed low-pass decimation filters, Q15 DC gain exactly 1.
 * Source assets are 24/48 kHz PCM16; attenuate above remote Nyquist before
 * selecting the 3 kHz samples rather than aliasing UI clicks into noise. */
static const int16_t remote_fir_24[49]={0,1,2,4,4,-2,-15,-38,-74,-118,-164,-200,-209,-171,-65,126,412,790,1245,1747,2254,2718,3093,3336,3416,3336,3093,2718,2254,1747,1245,790,412,126,-65,-171,-209,-200,-164,-118,-74,-38,-15,-2,4,4,2,1,0};
static const int16_t remote_fir_48[97]={0,0,0,1,1,2,2,2,2,1,-1,-3,-7,-13,-19,-27,-37,-47,-59,-71,-82,-92,-100,-105,-105,-99,-86,-64,-33,9,63,128,206,295,395,505,622,746,873,1001,1127,1247,1359,1460,1546,1616,1668,1699,1716,1699,1668,1616,1546,1460,1359,1247,1127,1001,873,746,622,505,395,295,206,128,63,9,-33,-64,-86,-99,-105,-105,-100,-92,-82,-71,-59,-47,-37,-27,-19,-13,-7,-3,-1,1,2,2,2,2,1,1,0,0,0};
static inline int remote_be16(const uint8_t *p)
{
    return (int16_t)((uint16_t)p[0]<<8 | p[1]);
}
static inline size_t remote_pcm_prepare(const uint8_t *source,size_t frames,unsigned rate,int16_t *out,size_t capacity)
{
    if(!source||!frames||!out||(rate!=24000u&&rate!=48000u))return 0;
    const unsigned step=rate/REMOTE_RATE;
    size_t count=(frames+step-1)/step;
    if(count>capacity)return 0;
    const int16_t *fir=rate==24000u?remote_fir_24:remote_fir_48;
    const int n=rate==24000u?49:97,center=n/2;
    unsigned peak=0;
    for(size_t i=0;i<count;++i){
        int sum=0;
        int origin=(int)(i*step)-center+(int)step/2;
        for(int k=0;k<n;++k){
            int at=origin+k;
            if(at>=0&&(size_t)at<frames)sum+=remote_be16(source+(size_t)at*2)*fir[k];
        }
        int v=sum/32768; if(v>32767)v=32767;else if(v<-32768)v=-32768;
        /* Smooth only the extreme boundaries, not the body of the cue. */
        unsigned edge=(unsigned)(i<count-1-i?i:count-1-i);
        if(edge<6u)v=v*(int)edge/6;
        unsigned mag=(unsigned)(v<0?-v:v);if(mag>peak)peak=mag;
        out[i]=(int16_t)v;
    }
    /* Match existing cues in loudness without clipping. Never amplify quiet
       noise without bound; at 100% target about 91% digital full scale. */
    const unsigned scale=peak?(REMOTE_PEAK*4096u/peak):4096u;
    /* Original licensed clicks measure as low as 1157 after the low-pass;
       other banks range up to 21171. A bounded 24x ceiling restores such
       quiet sources while preserving the 30000 peak cap. */
    unsigned safe=scale>98304u?98304u:scale;
    for(size_t i=0;i<count;++i)out[i]=(int16_t)((int)out[i]*(int)safe/4096);
    return count;
}
static inline int16_t remote_pcm_gain(int16_t sample,unsigned percent)
{
    if(percent>100u)percent=100u;
    return (int16_t)((int)sample*(int)percent/100);
}
/* No catch-up bursts after a delayed Bluetooth ACK or blocked queue. Use
 * fractional remainder to keep 40/3000 sec exactly on average; each next
 * packet is scheduled from actual acceptance, never in the past. */
static inline uint64_t remote_next_packet_us(uint64_t accepted,unsigned *remainder)
{
    *remainder+=1000000u*REMOTE_REPORT_SAMPLES%REMOTE_RATE;
    unsigned extra=*remainder/REMOTE_RATE; *remainder%=REMOTE_RATE;
    return accepted+1000000u*REMOTE_REPORT_SAMPLES/REMOTE_RATE+extra;
}
