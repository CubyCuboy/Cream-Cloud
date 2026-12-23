#pragma once
#include <math.h>
#include <stdint.h>

/* Antialiased ring coverage in logical pixels for CPU output. The outer fringe
 * and inner fringe are both analytic, rather than integer-staircase circles. */
static inline unsigned cc_ring_coverage(int dx,int dy,int r,unsigned segments){
    if(!segments || r<=0)return 0;
    const int d=dx*dx+dy*dy;
    if(d<(r-2)*(r-2) || d>(r+2)*(r+2))return 0;
    float a=1.4f-fabsf(sqrtf((float)d)-(float)r);
    if(a<=0.f)return 0;if(a>1.f)a=1.f;
    if(segments<24){
        float angle=atan2f((float)dx,-(float)dy);
        if(angle<0.f)angle+=6.283185307f;
        float remain=(6.283185307f*(float)segments/24.f-angle)*(float)r;
        if(remain< -0.5f)return 0;
        if(remain<0.5f)a*=remain+0.5f;
    }
    return (unsigned)(a*255.f+0.5f);
}
