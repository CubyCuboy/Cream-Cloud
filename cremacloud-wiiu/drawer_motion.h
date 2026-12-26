#pragma once
#include <stdbool.h>
#include <stdint.h>
enum { DRAWER_GRIP_W=46,DRAWER_GRIP_Y=175,DRAWER_GRIP_H=130,DRAWER_TRAVEL=162, RAIL_SKIP=0, RAIL_CLASSIC, RAIL_HANDLE };
static inline int drawer_shell(bool hidden,bool demo,bool eligible,bool opening){
    if(!hidden)return RAIL_CLASSIC;
    return !demo&&eligible&&!opening?RAIL_HANDLE:RAIL_SKIP;
}
typedef struct {int px,owner,anchor,base,last,velocity,from,goal;bool dragged;uint64_t motion,sample;} DrawerMotion;
static inline int drawer_limit(int x){return x<0?0:x>DRAWER_TRAVEL?DRAWER_TRAVEL:x;}
static inline void drawer_target(DrawerMotion *g,bool open,uint64_t ms,bool reduced){
    g->from=g->px;g->goal=open?DRAWER_TRAVEL:0;g->motion=ms?ms:1;
    if(reduced||g->from==g->goal){g->motion=0;g->px=g->goal;}
}
static inline bool drawer_step(DrawerMotion *g,uint64_t ms){
    if(!g->motion||g->owner)return false;
    unsigned t=ms>=g->motion?(unsigned)(ms-g->motion):0;int old=g->px;
    if(t>=170){g->px=g->goal;g->motion=0;}
    else {int k=170-(int)t;g->px=g->goal+(g->from-g->goal)*k*k/28900;}
    return old!=g->px;
}
static inline bool drawer_down(DrawerMotion *g,int owner,int x,int y,uint64_t ms){
    if(g->owner||!owner||x<g->px||x>=g->px+DRAWER_GRIP_W||y<DRAWER_GRIP_Y||y>=DRAWER_GRIP_Y+DRAWER_GRIP_H)return false;
    g->motion=0;g->owner=owner;g->anchor=g->last=x;g->base=g->px;g->dragged=false;g->sample=ms;g->velocity=0;return true;
}
static inline void drawer_drag(DrawerMotion *g,int x,uint64_t ms){
    int dx=x-g->anchor;if(dx>10||dx< -10)g->dragged=true; /* stylus/IR jitter must still register as a single tap */
    if(g->dragged)g->px=drawer_limit(g->base+dx);
    if(x!=g->last&&ms>g->sample){uint64_t dt=ms-g->sample;g->velocity=dt<100?(x-g->last)*1000/(int)dt:0;g->last=x;g->sample=ms;}
}
static inline bool drawer_up(DrawerMotion *g,bool initial,bool cancel,uint64_t ms,bool reduced){
    bool open=initial;if(!cancel){if(!g->dragged)open=!initial;
    else if(ms>=g->sample&&ms-g->sample<=80&&(g->velocity>450||g->velocity< -450))open=g->velocity>0;
    else open=g->px>=DRAWER_TRAVEL/2;}
    g->owner=0;drawer_target(g,open,ms,reduced);return open;
}
