#pragma once
#include <stdint.h>

enum { REST_STEAM_W=9, REST_STEAM_H=12, REST_STEAM_LANES=3 };
typedef struct { int x,y,w,h; unsigned alpha; } RestSteamShape;

/* The baked visible interior spans rows 12..30. Fill begins on the
 * first nonzero percent and reaches the uppermost liquid row at 100. */
static inline unsigned rest_cup_liquid_alpha(unsigned y,unsigned percent)
{
    if(y<12 || y>30)return 0;
    if(percent>100)percent=100;
    const int reach=(30-(int)y)*100;
    const int level=(int)percent*19-reach;
    return level>=100?255:level<=0?0:(unsigned)level*255/100;
}

static inline unsigned rest_steam_mask(unsigned x,unsigned y)
{
    static const int center[]={6,6,5,5,4,4,3,3,3,4,4,4};
    static const unsigned opacity[]={0,20,42,67,90,114,142,171,199,226,246,255};
    if(x>=REST_STEAM_W || y>=REST_STEAM_H)return 0;
    int distance=(int)x-center[y];
    if(distance<0)distance=-distance;
    const int radius=y<3?2:3;
    if(distance>radius)return 0;
    return opacity[y]*(distance==radius?86u:distance==radius-1?176u:255u)/255u;
}

static inline RestSteamShape rest_steam_shape(unsigned lane,unsigned fill,uint64_t ms)
{
    static const int origin_x[]={11,18,26};
    if(lane>=REST_STEAM_LANES)lane=0;
    if(fill>100)fill=100;
    const unsigned phase=(unsigned)((ms%1800+lane*600)%1800);
    const unsigned rise=phase<=900?phase:1800-phase;
    const int height=8+(int)(rise*4/900);
    // Bottom edge stays on the rim; only the height, drift and opacity breathe.
    const unsigned strength=fill*(fill+60u)*(174u+rise*53u/900u)/16000u;
    return (RestSteamShape){origin_x[lane]+(int)(rise/451u),11-height,10,height,strength};
}
