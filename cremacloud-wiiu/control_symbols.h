#pragma once
#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include "input_preferences.h"

/* Author-drawn control symbols sampled in 1/8px units. These are the same
 * symbols and mappings as before, with rounded stroke coverage instead of
 * stair-step integer rows. A small cached 16x16 alpha mask is color neutral. */
enum { CC_PAD_SYMBOL_SIDE=16,CC_PAD_SYMBOL_SS=4,CC_PAD_TEXT_W=32,CC_PAD_TEXT_H=16 };
static inline int cc_pad_abs(int x){return x<0?-x:x;}
static inline bool cc_pad_circle(int x,int y,int cx,int cy,int radius){
    int dx=x-cx,dy=y-cy;return dx*dx+dy*dy<=radius*radius;
}
static inline bool cc_pad_line(int x,int y,int ax,int ay,int bx,int by,int radius){
    int dx=bx-ax,dy=by-ay,px=x-ax,py=y-ay;
    int length=dx*dx+dy*dy,t=px*dx+py*dy;
    if(t<=0)return cc_pad_circle(x,y,ax,ay,radius);
    if(t>=length)return cc_pad_circle(x,y,bx,by,radius);
    int cross=px*dy-py*dx;
    return (int64_t)cross*cross<=(int64_t)radius*radius*length;
}
static inline bool cc_pad_box(int x,int y,int left,int top,int right,int bottom,int r){
    if(x<left||x>right||y<top||y>bottom)return false;
    int cx=x<left+r?left+r:x>right-r?right-r:x,cy=y<top+r?top+r:y>bottom-r?bottom-r:y;
    return cc_pad_circle(x,y,cx,cy,r);
}
static inline bool cc_pad_symbol_at(ControlSymbol symbol,int x,int y){
    switch(symbol){
    case CONTROL_CROSS:
        return cc_pad_line(x,y,-39,-39,39,39,9)||cc_pad_line(x,y,39,-39,-39,39,9);
    case CONTROL_CIRCLE:
        return cc_pad_circle(x,y,0,0,53)&&!cc_pad_circle(x,y,0,0,38);
    case CONTROL_SQUARE:
        return cc_pad_box(x,y,-49,-49,49,49,7)&&!cc_pad_box(x,y,-34,-34,34,34,3);
    case CONTROL_TRIANGLE:
        return cc_pad_line(x,y,0,-48,-51,40,8)||cc_pad_line(x,y,0,-48,51,40,8)||
               cc_pad_line(x,y,-51,40,51,40,8);
    case CONTROL_MENU:
        return cc_pad_line(x,y,-43,-32,43,-32,7)||cc_pad_line(x,y,-43,0,43,0,7)||
               cc_pad_line(x,y,-43,32,43,32,7);
    case CONTROL_VIEW:{
        bool back=cc_pad_box(x,y,-54,-35,21,27,13)&&!cc_pad_box(x,y,-44,-25,11,17,6);
        bool front=cc_pad_box(x,y,-14,-5,57,55,12),hole=cc_pad_box(x,y,-4,5,47,45,5);
        return (back&&!front)||(front&&!hole);
    }
    case CONTROL_SHARE:
        /* Create/share: small angular bracket with outward arrow. */
        return cc_pad_line(x,y,-46,38,-46,-36,7)||cc_pad_line(x,y,-46,-36,12,-36,7)||
               cc_pad_line(x,y,-46,38,38,38,7)||cc_pad_line(x,y,38,38,38,-7,7)||
               cc_pad_line(x,y,8,3,49,-44,8)||cc_pad_line(x,y,22,-44,49,-44,7)||cc_pad_line(x,y,49,-44,49,-17,7);
    case CONTROL_GUIDE:
        return (cc_pad_circle(x,y,0,0,54)&&!cc_pad_circle(x,y,0,0,44))||
               cc_pad_line(x,y,-32,-32,32,32,8)||cc_pad_line(x,y,32,-32,-32,32,8);
    default:return false;
    }
}
static inline uint8_t cc_pad_symbol_alpha(ControlSymbol symbol,unsigned x,unsigned y){
    if(x>=CC_PAD_SYMBOL_SIDE||y>=CC_PAD_SYMBOL_SIDE)return 0;
    unsigned hits=0;
    for(unsigned sy=0;sy<CC_PAD_SYMBOL_SS;sy++)for(unsigned sx=0;sx<CC_PAD_SYMBOL_SS;sx++){
        int xx=(int)((x*CC_PAD_SYMBOL_SS+sx)*2)-63,yy=(int)((y*CC_PAD_SYMBOL_SS+sy)*2)-63;
        hits+=cc_pad_symbol_at(symbol,xx,yy);
    }
    return (uint8_t)((hits*255+8)/16);
}
/* Average glyph coverage over an exact area when reducing a bounded
 * high-resolution TTF alpha raster. Unlike nearest-neighbor, fractional
 * edge opacity survives; the user's regular font and legend stay intact. */
static inline uint8_t cc_pad_alpha_area(const uint8_t *src,unsigned sw,unsigned sh,unsigned pitch,
                                      unsigned dw,unsigned dh,unsigned x,unsigned y){
    if(!src||!sw||!sh||!dw||!dh||x>=dw||y>=dh)return 0;
    unsigned left=x*sw*256/dw,right=(x+1)*sw*256/dw,top=y*sh*256/dh,bottom=(y+1)*sh*256/dh;
    uint64_t sum=0,weight=0;
    for(unsigned sy=top/256;sy<=(bottom-1)/256;sy++){
        unsigned wy=(bottom<(sy+1)*256?bottom:(sy+1)*256)-(top>sy*256?top:sy*256);
        for(unsigned sx=left/256;sx<=(right-1)/256;sx++){
            unsigned wx=(right<(sx+1)*256?right:(sx+1)*256)-(left>sx*256?left:sx*256);
            weight+=wx*wy;sum+=(uint64_t)wx*wy*src[sy*pitch+sx];
        }
    }
    return weight?(uint8_t)((sum+weight/2)/weight):0;
}
