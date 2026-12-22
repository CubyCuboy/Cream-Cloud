#pragma once
#include <stdbool.h>
/* Fixture-only state; there are deliberately no handles to queues, media, files or LAN. */
enum { SAMPLE_REQUEST_IN, SAMPLE_REQUEST_OUT, SAMPLE_DONE_IN, SAMPLE_DONE_OUT,
       SAMPLE_ERROR_OUT, SAMPLE_ERROR_IN, SAMPLE_ERROR_DRIVE, SAMPLE_ERROR_LAN, SAMPLE_NOTICE_KINDS };
enum { SAMPLE_PENDING, SAMPLE_ACCEPTED, SAMPLE_DENIED, SAMPLE_CANCELED };
static inline bool preview_notice_visible(unsigned id,unsigned mask,const unsigned char outcomes[2],bool peer_gone){
    return id<SAMPLE_NOTICE_KINDS && !(mask&(1u<<id)) && id!=SAMPLE_DONE_IN && id!=SAMPLE_DONE_OUT &&
           !(id<2 && outcomes[id]!=SAMPLE_PENDING) && !(id==SAMPLE_ERROR_LAN && peer_gone);
}
static inline int preview_notice_at(unsigned scenario,unsigned row)
{
    static const unsigned masks[SAMPLE_NOTICE_KINDS]={
        24,20,24,20,20,24,20,18 /* Bits for devices (1), sends (2), receives (3), combined (4). */
    };
    if(scenario>=5)return -1;
    for(unsigned id=0;id<SAMPLE_NOTICE_KINDS;++id)if(masks[id]&(1u<<scenario)){
        if(!row)return (int)id;
        --row;
    }
    return -1;
}
static inline bool preview_notice_apply(unsigned scenario,unsigned row,unsigned char outcomes[2],unsigned next)
{
    int id=preview_notice_at(scenario,row);
    if(id<0||id>1||outcomes[id]!=SAMPLE_PENDING)return false;
    if((id==SAMPLE_REQUEST_IN && (next==SAMPLE_ACCEPTED||next==SAMPLE_DENIED)) ||
       (id==SAMPLE_REQUEST_OUT && next==SAMPLE_CANCELED)){
        outcomes[id]=(unsigned char)next;return true;
    }
    return false;
}
