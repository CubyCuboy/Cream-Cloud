#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdlib.h>
typedef struct { int dx,dy; unsigned steps; } SwipeMove;
static inline SwipeMove swipe_move(int dx,int dy)
{
    const int ax=abs(dx),ay=abs(dy);
    if(ax>=40 && ax>ay+12)return (SwipeMove){dx<0?1:-1,0,1+(unsigned)(ax-40)/120};
    if(ay>=40 && ay>ax+12)return (SwipeMove){0,dy<0?1:-1,1+(unsigned)(ay-40)/100};
    return (SwipeMove){0};
}
static inline size_t swipe_advance(size_t cursor,size_t count,int direction,size_t steps)
{
    if(!count)return 0;
    if(cursor>=count)cursor=count-1;
    if(direction<0)return steps>cursor?0:cursor-steps;
    if(direction>0)return steps>=count-cursor?count-1:cursor+steps;
    return cursor;
}
