#pragma once
#include <stdbool.h>
/* Shared input/render identifiers. None is the media-list/carousel itself;
 * other slots are only entered when the actual control is visible. */
enum { GF_NONE,GF_INFO,GF_FULL,GF_REWIND,GF_PLAY,GF_FORWARD,GF_SEND,GF_UPLOAD,GF_TRASH,GF_COUNT };
#define GF_BIT(i) (1u<<(i))
static inline unsigned gallery_focus_step(unsigned focus,int delta,unsigned available)
{
    if(!available)return GF_NONE;
    if(!delta)return focus<GF_COUNT&&(available&GF_BIT(focus))?focus:GF_NONE;
    if(focus>=GF_COUNT)focus=GF_NONE;
    for(unsigned step=1;step<GF_COUNT;++step){
        unsigned i=(focus+(delta<0?GF_COUNT-step:step))%GF_COUNT;
        if(i&&available&GF_BIT(i))return i;
    }
    return focus&&(available&GF_BIT(focus))?focus:GF_NONE;
}
static inline unsigned gallery_focus_mask(bool viewer,bool full_ready,bool seeking,
    bool send_ready,bool cloud_linked,bool can_delete)
{
    unsigned result=viewer?GF_BIT(GF_INFO):0;
    if(viewer&&full_ready)result|=GF_BIT(GF_FULL);
    if(viewer&&seeking)result|=GF_BIT(GF_REWIND)|GF_BIT(GF_PLAY)|GF_BIT(GF_FORWARD);
    if(send_ready) {
        result|=GF_BIT(GF_SEND);
        if(cloud_linked)result|=GF_BIT(GF_UPLOAD);
        if(can_delete)result|=GF_BIT(GF_TRASH);
    }
    return result;
}
