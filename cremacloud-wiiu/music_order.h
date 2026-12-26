#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* The play order chooses the next source after EOF, independently of looping.
 * Explicit previous/next remains available even in manual mode. */
typedef enum { MUSIC_ORDER_SEQUENTIAL, MUSIC_ORDER_SHUFFLE, MUSIC_ORDER_MANUAL,
               MUSIC_ORDER_COUNT } MusicOrder;
static inline MusicOrder music_order_checked(unsigned x)
{return x<MUSIC_ORDER_COUNT?(MusicOrder)x:MUSIC_ORDER_SEQUENTIAL;}
static inline MusicOrder music_order_cycle(MusicOrder old,int direction)
{return (MusicOrder)((old+MUSIC_ORDER_COUNT+(direction<0?-1:1))%MUSIC_ORDER_COUNT);}
static inline bool music_order_auto(MusicOrder order,bool looping)
{return !looping && order!=MUSIC_ORDER_MANUAL;}
static inline uint32_t music_order_next_random(uint32_t *state)
{
    uint32_t x=*state?*state:UINT32_C(0x9e3779b9);x^=x<<13;x^=x>>17;x^=x<<5;
    return *state=x;
}
/* Shuffle only eligible alternatives; no current-track repetition, and
 * failed candidates may be skipped without selecting the same entry twice. */
static inline void music_order_shuffle(uint16_t *items,size_t count,uint32_t *state)
{
    for(size_t i=count;i>1;--i){
        size_t j=music_order_next_random(state)%i;
        uint16_t a=items[i-1];items[i-1]=items[j];items[j]=a;
    }
}
