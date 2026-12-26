#ifndef CREAM_GALLERY_UI_HELPERS_H
#define CREAM_GALLERY_UI_HELPERS_H
#include <stdint.h>
#include <stdio.h>
/* Reuse the same aspect-fitting rectangle for the raster and its visible frame.
 * No clipping or stretching; the native cache is already proportionally rasterized. */
static inline Rect gallery_album_raster_rect(Rect slot,unsigned w,unsigned h)
{
    if(!w || !h || w>(unsigned)slot.w || h>(unsigned)slot.h)return slot;
    return (Rect){slot.x+(slot.w-(int)w)/2,slot.y+(slot.h-(int)h)/2,(int)w,(int)h};
}
/* Shared layout for rendering AND hit testing of all six filter targets. */
static inline Rect gallery_filter_rect(bool compact,unsigned index)
{
    const int x=compact?48:168,right=839,gap=5;
    const int span=right-x-5*gap;
    /* More room for Images, Received and Screenshots in both languages. */
    static const unsigned weights[]={0,84,194,293,386,516,646};
    if(index>=6)index=5;
    const int lo=(int)(weights[index]*span/646),hi=(int)(weights[index+1]*span/646);
    return (Rect){x+lo+(int)index*gap,128,hi-lo,29};
}
#endif
