#pragma once
#include <stdint.h>
/* A local-only, deterministic pair of queues, not six independent looped
   animations. Each lane presents exactly one runnable transfer at a time. */
typedef struct {uint64_t last_ms,elapsed[6],rank[6],serial;} TransferPreview;
static inline unsigned preview_order_at(const TransferPreview *p,unsigned base,unsigned nth,unsigned hidden,unsigned paused){
    unsigned skip=hidden;for(unsigned n=0;n<=nth;++n){
        unsigned best=6;for(unsigned i=base;i<base+3;++i){
            if(skip&(1u<<i))continue;
            if(best==6||((paused>>i&1u)<(paused>>best&1u))||
               ((paused>>i&1u)==(paused>>best&1u)&&p->rank[i]>p->rank[best]))best=i;
        }
        if(best==6||n==nth)return best;
        skip|=1u<<best;
    }return 6;
}
static inline uint64_t preview_duration(unsigned i){return 22000u+(i%3u)*6000u;}
static inline void preview_reset(TransferPreview *p,uint64_t ms){
    *p=(TransferPreview){.last_ms=ms};p->elapsed[0]=7700;p->elapsed[3]=4400;
}
static inline void preview_advance(TransferPreview *p,uint64_t ms,unsigned lanes,unsigned paused,unsigned cancelled,unsigned *completed){
    uint64_t dt=ms>=p->last_ms?ms-p->last_ms:0;p->last_ms=ms;
    for(unsigned base=0;base<6;base+=3){
        if(!(lanes&(1u<<base)))continue;
        uint64_t left=dt;
        for(unsigned n=0;n<3&&left;++n){
            unsigned i=preview_order_at(p,base,0,cancelled|*completed,paused);
            if(i==6||(paused&(1u<<i)))break;
            uint64_t rem=preview_duration(i)-p->elapsed[i],part=left<rem?left:rem;
            p->elapsed[i]+=part;left-=part;if(part==rem)*completed|=1u<<i;else break;
        }
    }
}
static inline void preview_front(TransferPreview *p,unsigned i,unsigned hidden,unsigned *paused,unsigned *priority){
    unsigned base=i-i%3u,active=preview_order_at(p,base,0,hidden,*paused);
    if(active<6 && active!=i)p->rank[active]=++p->serial;
    p->rank[i]=++p->serial;*paused&=~(1u<<i);*priority=(*priority&~(7u<<base))|(1u<<i);
}
