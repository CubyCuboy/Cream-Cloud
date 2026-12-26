#pragma once
#include <stdint.h>
#include <stdbool.h>

/* Complementary smoothstep phases permit immediate reversal without a jump. */
enum { REST_ORDER_MOTION_MS=236, REST_ORDER_TRAVEL=16 };
static inline unsigned rest_order_age(uint64_t since,uint64_t now){
    uint64_t age=now>=since?now-since:0;
    return age>REST_ORDER_MOTION_MS?REST_ORDER_MOTION_MS:(unsigned)age;
}
static inline int rest_order_motion_offset(unsigned phase,uint64_t since,uint64_t now){
    if(!phase)return 0;
    unsigned age=rest_order_age(since,now);
    unsigned q=(phase==1?REST_ORDER_MOTION_MS-age:age)*1000u/REST_ORDER_MOTION_MS;
    unsigned ease=(unsigned)((uint64_t)q*q*(3000u-2u*q)/1000000u);
    return (int)((REST_ORDER_TRAVEL*ease+500u)/1000u);
}
static inline uint64_t rest_order_reverse_since(uint64_t since,uint64_t now){
    unsigned reflected=REST_ORDER_MOTION_MS-rest_order_age(since,now);
    return now>=reflected?now-reflected:0;
}
/* The plain Wii Remote substitutes 2 (semantic Y) for the missing shoulder;
 * Nunchuk Z already maps to ZL. In Rockola plain Remote 2 still excludes a
 * track; it can close an already-open selector but never steals that action. */
static inline bool rest_order_key(bool remote,bool nunchuk,bool rockola,unsigned phase,bool zl,bool y){
    return zl||(remote&&!nunchuk&&y&&(!rockola||phase!=0));
}
/* Two mirrored lanes of live spectrum. The center band stays clear of the
 * cup and title; even a partially open selector at y>=197 cannot cover it.
 * Rockola owns x=[38,816): collapse to the truly exposed side gutters. */
typedef struct {int x,y,w,h;} RestRhythmRect;
enum { REST_RHYTHM_BARS=16, REST_RHYTHM_CENTER=153 };
static inline unsigned rest_rhythm_layout(const unsigned *level,unsigned bands,bool rockola,RestRhythmRect out[REST_RHYTHM_BARS]){
    if(!bands||!level)return 0;
    unsigned n=0;
    const unsigned count=rockola?2:8;
    for(unsigned i=0;i<count;++i){
        unsigned v=level[i*bands/count];if(v>100)v=100;
        if(!v)continue;
        int height=3+(int)v*(rockola?52:68)/100;
        int width=rockola?5:12;
        int x=rockola?12+(int)i*10:32+(int)i*29;
        out[n++]=(RestRhythmRect){x,REST_RHYTHM_CENTER-height/2,width,height};
        out[n++]=(RestRhythmRect){854-x-width,REST_RHYTHM_CENTER-height/2,width,height};
    }
    return n;
}
/* Segment and peak presentation. The held caps are maxima of real observed
 * samples, not a simulated beat. Advance the state at most once per 25 ms
 * so the TV and GamePad see exactly the same frame. */
enum { REST_RHYTHM_LEVELS=8, REST_RHYTHM_TONES=4, REST_RHYTHM_SEG_MAX=240 };
typedef struct {
    unsigned level[REST_RHYTHM_LEVELS],peak[REST_RHYTHM_LEVELS],revision;
    uint64_t held[REST_RHYTHM_LEVELS],sampled;
    bool ready;
} RestRhythmState;
typedef struct {RestRhythmRect rect;unsigned tone;} RestRhythmSegment;
static inline void rest_rhythm_sample(RestRhythmState *s,const unsigned *level,unsigned bands,unsigned revision,uint64_t now){
    bool fresh=!s->ready||s->revision!=revision||now<s->sampled||now-s->sampled>400;
    unsigned dt=fresh?0:(unsigned)(now-s->sampled);
    if(!fresh&&dt<25)return;
    s->ready=true;s->revision=revision;s->sampled=now;
    for(unsigned i=0;i<REST_RHYTHM_LEVELS;++i){
        unsigned value=bands?level[i*bands/REST_RHYTHM_LEVELS]:0;if(value>100)value=100;
        s->level[i]=value;
        if(fresh||value>=s->peak[i]){s->peak[i]=value;s->held[i]=now;}
        else if(now-s->held[i]>170){
            unsigned fall=(dt*12+99)/100;
            s->peak[i]=s->peak[i]>fall?s->peak[i]-fall:0;
            if(s->peak[i]<value)s->peak[i]=value;
        }
    }
}
static inline unsigned rest_rhythm_segments(const RestRhythmState *s,bool rockola,RestRhythmSegment out[REST_RHYTHM_SEG_MAX]){
    if(!s||!s->ready)return 0;
    unsigned n=0,count=rockola?2:8,max=rockola?4:6;
    for(unsigned i=0;i<count;++i){
        unsigned band=i*REST_RHYTHM_LEVELS/count,v=s->level[band],peak=s->peak[band];
        unsigned lit=(v*max+99)/100,cap=(peak*max+99)/100;
        /* Keep the same disjoint side lanes as the small original bars. */
        int x=rockola?12+(int)i*10:30+(int)i*29,width=rockola?5:16;
        for(unsigned j=0;j<lit&&j<max;++j)for(unsigned side=0;side<2;++side)for(unsigned half=0;half<2;++half){
            int y=half?REST_RHYTHM_CENTER+2+(int)j*6:REST_RHYTHM_CENTER-6-(int)j*6;
            unsigned tone=j<2?0:j<4?1:2;
            out[n++]=(RestRhythmSegment){{side?854-x-width:x,y,width,4},tone};
        }
        if(cap>lit&&cap<=max){
            int offset=(int)(cap-1)*6;
            for(unsigned side=0;side<2;++side)for(unsigned half=0;half<2;++half){
                int y=half?REST_RHYTHM_CENTER+2+offset:REST_RHYTHM_CENTER-4-offset;
                out[n++]=(RestRhythmSegment){{side?854-x-width:x,y,width,2},3};
            }
        }
    }
    return n; /* 8 * (6 * 4 + 4) <= 224 */
}
