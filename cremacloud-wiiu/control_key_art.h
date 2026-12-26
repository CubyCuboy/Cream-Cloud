#pragma once
#include <stdint.h>
#include <stdbool.h>
#include "control_symbols.h"
/* Backplate-only material treatment. The face legends never become pixel art,
 * the external Retro corners alone step, and all shadows remain in 22px bounds. */
enum { CC_KEY_SOLID,CC_KEY_AERO,CC_KEY_RETRO,CC_KEY_GRAPHITE,CC_KEY_PRINT,CC_KEY_MUSIC,CC_KEY_GLASS,CC_KEY_MATERIALS };
enum { CC_KEY_CLEAR,CC_KEY_SHADOW,CC_KEY_RIM,CC_KEY_FACE,CC_KEY_PARTS };
static inline bool cc_key_stepped(int x,int y,int l,int t,int r,int b,int stair){
    if(x<l||x>=r||y<t||y>=b)return false;
    return !((x<l+stair||x>=r-stair)&&(y<t+stair||y>=b-stair));
}
static inline bool cc_key_shape(unsigned material,unsigned family,bool round,int x,int y,int l,int t,int r,int b,int inset){
    l+=inset;t+=inset;r-=inset;b-=inset;
    if(material==CC_KEY_RETRO)return cc_key_stepped(x,y,l,t,r,b,inset?8:16);
    int radius=round?(b-t)/2:(family==CONTROL_XBOX?28:family==CONTROL_PS4?44:36)-inset;
    if(radius<8)radius=8;
    if(radius>(r-l)/2)radius=(r-l)/2;
    return cc_pad_box(x,y,l,t,r-1,b-1,radius);
}
typedef struct { int l,t,r,b; } CcKeyFace;
static inline CcKeyFace cc_key_face(unsigned material,int w,int h,unsigned pressure){
    if(pressure>255)pressure=255;
    const int sink=(int)(pressure*16u/255u); /* eighth pixels; actual visible face */
    CcKeyFace f={0,0,w*8,h*8};
    if(material==CC_KEY_SOLID||material==CC_KEY_PRINT){f.t=sink/2;f.l=sink/4;f.r-=sink/4;}
    else if(material==CC_KEY_GRAPHITE||material==CC_KEY_MUSIC||material==CC_KEY_GLASS){f.t=sink/2;f.b-=8-sink/2;}
    else {f.t=sink;f.b-=16-sink;if(material==CC_KEY_RETRO){f.l=sink;f.r-=16-sink;}}
    return f;
}
static inline unsigned cc_key_part_state(unsigned material,unsigned family,bool round,int w,int h,int x,int y,unsigned pressure){
    const CcKeyFace f=cc_key_face(material,w,h,pressure);
    if(cc_key_shape(material,family,round,x,y,f.l,f.t,f.r,f.b,0))
        return cc_key_shape(material,family,round,x,y,f.l,f.t,f.r,f.b,8)?CC_KEY_FACE:CC_KEY_RIM;
    if(material!=CC_KEY_SOLID&&material!=CC_KEY_PRINT){
        const CcKeyFace rest=cc_key_face(material,w,h,0);
        const int dx=material==CC_KEY_RETRO?16:0;
        const int dy=(material==CC_KEY_GRAPHITE||material==CC_KEY_MUSIC||material==CC_KEY_GLASS)?8:16;
        if(cc_key_shape(material,family,round,x,y,rest.l+dx,rest.t+dy,rest.r+dx,rest.b+dy,0))return CC_KEY_SHADOW;
    }
    return CC_KEY_CLEAR;
}
static inline unsigned cc_key_part(unsigned material,unsigned family,bool round,int w,int h,int x,int y){
    return cc_key_part_state(material,family,round,w,h,x,y,0);
}
static inline void cc_key_coverage_state(unsigned material,unsigned family,bool round,int w,int h,unsigned x,unsigned y,unsigned pressure,uint8_t parts[CC_KEY_PARTS]){
    memset(parts,0,CC_KEY_PARTS);
    if(x>=(unsigned)w||y>=(unsigned)h)return;
    for(int j=0;j<4;j++)for(int i=0;i<4;i++)
        parts[cc_key_part_state(material,family,round,w,h,(int)x*8+2*i+1,(int)y*8+2*j+1,pressure)]++;
}
static inline void cc_key_coverage(unsigned material,unsigned family,bool round,int w,int h,unsigned x,unsigned y,uint8_t parts[CC_KEY_PARTS]){
    cc_key_coverage_state(material,family,round,w,h,x,y,0,parts);
}
