#pragma once
/* Primary cache key is never a visible slot, filter ordinal or RAM pointer.
 * A 64-cover residency fits a usual Wii U library (~2.25 MiB native pixels).
 * Up to two neighbours are touched only AFTER the visible list is warm. */
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>
enum { CC_COVER_SLOTS=64, CC_SHELF_BANDS=16 };
typedef struct { uint64_t title,stamp; unsigned device; } CcCoverKey;
static inline size_t cc_cover_find(const CcCoverKey *keys,size_t count,uint64_t title,unsigned device)
{
    for(size_t i=0;i<count;++i)if(keys[i].title==title && keys[i].device==device)return i;
    return count;
}
static inline size_t cc_cover_victim(const CcCoverKey *keys,size_t count,uint64_t protected_id,unsigned protected_device)
{
    size_t best=count;
    for(size_t i=0;i<count;++i){
        if(!keys[i].title)return i;
        if(keys[i].title==protected_id && keys[i].device==protected_device)continue;
        if(best==count || keys[i].stamp<keys[best].stamp)best=i;
    }
    return best;
}
static inline size_t cc_cover_use(CcCoverKey *keys,size_t count,uint64_t title,unsigned device,
                                  uint64_t *stamp,uint64_t pinned,unsigned pinned_dev,bool *hit)
{
    if(!title){*hit=false;return count;}
    size_t i=cc_cover_find(keys,count,title,device);
    *hit=i<count;
    if(!*hit)i=cc_cover_victim(keys,count,pinned,pinned_dev);
    if(i<count)keys[i]=(CcCoverKey){title,++*stamp,device};
    return i;
}
/* GPU streaming textures already contain the old composed scene (including
 * covers, badges and overlays). Compare exact rows to retain identical bands
 * without uploading a second cover texture or painting above a modal. */
typedef struct {unsigned first,count;} CcShelfBand;
static inline unsigned cc_shelf_dirty_bands(const uint32_t *prev,const uint32_t *next,
                                           unsigned w,unsigned h,CcShelfBand output[CC_SHELF_BANDS])
{
    unsigned n=0;
    for(unsigned i=0;i<CC_SHELF_BANDS;++i){
        unsigned a=(unsigned)((uint64_t)h*i/CC_SHELF_BANDS),b=(unsigned)((uint64_t)h*(i+1)/CC_SHELF_BANDS);
        if(b==a || !memcmp(prev+(size_t)w*a,next+(size_t)w*a,(size_t)(b-a)*w*sizeof(*prev)))continue;
        if(n && output[n-1].first+output[n-1].count==a)output[n-1].count+=b-a;
        else output[n++]=(CcShelfBand){a,b-a};
    }
    return n;
}
