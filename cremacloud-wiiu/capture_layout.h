#ifndef CREAM_CAPTURE_LAYOUT_H
#define CREAM_CAPTURE_LAYOUT_H
/* Device framing is geometry only, independent of CPU/GPU painter. Rect
 * is the same logical screen coordinate system as the viewer. */
#include <stdint.h>
#include <stdbool.h>
typedef struct { Rect body,screen,stand; } CaptureFrame;
static Rect capture_fit(Rect a,unsigned w,unsigned h)
{
    if(a.w<=0 || a.h<=0)return (Rect){a.x,a.y,0,0};
    if(!w || !h){w=16;h=9;}
    int sw=a.w,sh=(int)((uint64_t)(unsigned)sw*h/w);
    if(sh>a.h){sh=a.h;sw=(int)((uint64_t)(unsigned)sh*w/h);}
    if(sw<1)sw=1;if(sh<1)sh=1;
    return (Rect){a.x+(a.w-sw)/2,a.y+(a.h-sh)/2,sw,sh};
}
static CaptureFrame capture_device_layout(Rect a,unsigned w,unsigned h,bool drc,bool full)
{
    if(full){Rect screen=capture_fit(a,w,h);return (CaptureFrame){screen,screen,{0,0,0,0}};}
    const int side=drc?(a.w/13<30?a.w/13:30):5;
    const int top=drc?10:5,bottom=drc?13:5,stand_h=drc?0:12;
    Rect available={a.x+side,a.y+top,a.w-side*2,a.h-top-bottom-stand_h};
    Rect screen=capture_fit(available,w,h);
    Rect body={screen.x-side,screen.y-top,screen.w+side*2,screen.h+top+bottom};
    /* Center the complete TV shape, including its stand. */
    if(!drc) {
        int y=a.y+(a.h-body.h-stand_h)/2;
        screen.y+=y-body.y;body.y=y;
    }
    Rect stand={body.x+body.w/2-body.w/12,body.y+body.h,body.w/6,stand_h};
    if(drc)stand.w=stand.h=0;
    return (CaptureFrame){body,screen,stand};
}
static void capture_pair_layout(Rect area,unsigned tw,unsigned th,unsigned dw,unsigned dh,
                                bool full,Rect out[2])
{
    if(!tw||!th){tw=16;th=9;}if(!dw||!dh){dw=16;dh=9;}
    const int gap=full?4:8;
    const int usable=area.w-gap;
    if(usable<2){out[0]=area;out[1]=(Rect){area.x+area.w,area.y,0,0};return;}
    /* Divide according to actual aspects and the small physical bezel
     * budget. For similar ratios this gives the DRC its extra controls
     * without shrinking the TV needlessly. */
    uint64_t a=(uint64_t)tw*dh,b=(uint64_t)dw*th;
    if(!full)b+=b/8;
    int left=(int)((uint64_t)(unsigned)usable*a/(a+b));
    const int minimum=usable/5;
    if(left<minimum)left=minimum;
    if(left>usable-minimum)left=usable-minimum;
    if(left<1)left=1;if(left>=usable)left=usable-1;
    out[0]=(Rect){area.x,area.y,left,area.h};
    out[1]=(Rect){area.x+left+gap,area.y,usable-left,area.h};
}
#endif
