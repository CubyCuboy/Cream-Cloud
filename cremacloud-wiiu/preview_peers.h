#pragma once
#include <stddef.h>
#include <stdbool.h>

/* Fixture identities never change when a preceding visible row disappears. */
enum { PREVIEW_PEER_LIMIT=3, PREVIEW_DROP_ALL=PREVIEW_PEER_LIMIT+1 };
static inline unsigned preview_peer_total(unsigned scenario){
    return scenario==4?3u:scenario==1?2u:0u;
}
static inline unsigned preview_peer_id(unsigned scenario,unsigned disconnected,size_t row){
    for(unsigned id=0;id<preview_peer_total(scenario);++id)
        if(!(disconnected&(1u<<id)) && !row--)return id;
    return PREVIEW_PEER_LIMIT;
}
static inline bool preview_peer_disconnect(unsigned scenario,unsigned *disconnected,size_t row){
    unsigned id=preview_peer_id(scenario,*disconnected,row);
    if(id==PREVIEW_PEER_LIMIT)return false;
    *disconnected|=1u<<id;
    return true;
}
