#pragma once
#include <stdint.h>
/* A screenprinted ink dot: a 6-pixel staggered halftone lattice with a
 * density gradient. It is deterministic and cheap; never filters artwork. */
static inline unsigned serigraphy_dot(unsigned x,unsigned y,unsigned pressure){
    const int row=(int)(y/6u),dx=(int)((x+(row&1)*3u)%6u)-3,dy=(int)(y%6u)-3;
    const unsigned rr=(unsigned)(dx*dx+dy*dy)*4u;
    /* 1..3 pixel round dots, fading to the paper at the edge of the screen. */
    const unsigned radius=pressure<40?3u:pressure<100?4u:5u;
    const unsigned outer=radius*radius,inner=radius>1?(radius-1)*(radius-1):0;
    if(rr>outer)return 0;
    return rr<=inner?pressure:(pressure+1)/2u;
}
