#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

enum { CC_FOCUS_NONE,CC_FOCUS_GAME,CC_FOCUS_PROFILE,CC_FOCUS_ACCOUNT,CC_FOCUS_MEDIA,CC_FOCUS_CLOUD,CC_FOCUS_FILE,CC_FOCUS_PEER,CC_FOCUS_EFFECT };
enum { CC_FOCUS_MAX=9,CC_FOCUS_HOLD_MS=480,CC_FOCUS_SLOP=14 };
typedef struct { int command,label; bool enabled; } CcFocusAction;
typedef struct { unsigned kind,row,count; uint64_t identity; char title[160],stable[1024]; CcFocusAction actions[CC_FOCUS_MAX]; } CcFocusTarget;
typedef struct { int x,y,w,h; } CcFocusRect;
typedef struct { CcFocusTarget target; CcFocusRect source; unsigned selected; uint64_t opened; } CcFocusModal;
typedef struct { CcFocusTarget target; uint64_t start; int x,y; bool active,consumed; } CcFocusHold;
enum { CC_FOCUS_IGNORE,CC_FOCUS_DEFER,CC_FOCUS_SHORT,CC_FOCUS_LONG,CC_FOCUS_SWALLOW };
static inline bool cc_focus_same(CcFocusTarget a,CcFocusTarget b) {return a.kind&&a.kind==b.kind&&a.row==b.row&&a.identity&&a.identity==b.identity&&!strcmp(a.stable,b.stable);}
static inline unsigned cc_focus_enabled(CcFocusTarget t){unsigned n=0;for(unsigned i=0;i<t.count&&i<CC_FOCUS_MAX;i++)n+=t.actions[i].enabled;return n;}
static inline bool cc_focus_available(CcFocusTarget t){return t.kind&&t.identity&&cc_focus_enabled(t)>1;}
static inline unsigned cc_focus_step(CcFocusTarget t,unsigned from,int delta){if(!t.count)return 0;for(unsigned i=0;i<t.count;i++){from=(from+t.count+(delta<0?-1:1))%t.count;if(t.actions[from].enabled)return from;}return from;}
/* One contact, one intent. Ownership survives invalidation, drag, chord,
   focus changes and a fired long hold, until the physical key is released. */
static inline unsigned cc_focus_hold(CcFocusHold *h,CcFocusTarget target,bool begin,bool down,bool blocked,int x,int y,uint64_t now){
    if(!h->active){if(!begin||!down||!cc_focus_available(target))return CC_FOCUS_IGNORE;
        *h=(CcFocusHold){.target=target,.start=now,.x=x,.y=y,.active=true,.consumed=blocked};return blocked?CC_FOCUS_SWALLOW:CC_FOCUS_DEFER;}
    if(blocked||!cc_focus_same(h->target,target)||abs(x-h->x)>=CC_FOCUS_SLOP||abs(y-h->y)>=CC_FOCUS_SLOP||now<h->start)h->consumed=true;
    if(!down){bool swallowed=h->consumed;h->active=false;if(swallowed)return CC_FOCUS_SWALLOW;return now-h->start>=CC_FOCUS_HOLD_MS?CC_FOCUS_LONG:CC_FOCUS_SHORT;}
    if(h->consumed)return CC_FOCUS_SWALLOW;
    if(now-h->start>=CC_FOCUS_HOLD_MS){h->consumed=true;return CC_FOCUS_LONG;}
    return CC_FOCUS_DEFER;
}
static inline uint64_t cc_focus_hash(uint64_t h,const char *s){if(!h)h=1469598103934665603ull;for(;s&&*s;s++){h^=(unsigned char)*s;h*=1099511628211ull;}return h?h:1;}
static inline uint64_t cc_focus_number(uint64_t h,uint64_t n){for(unsigned i=0;i<8;i++){h^=n&255u;h*=1099511628211ull;n>>=8;}return h?h:1;}
/* Sides contain four/five targets each, with the selected element in center.
   Equal hit and paint geometry; disabled entries are not activatable. */
static inline CcFocusRect cc_focus_action_rect(unsigned count,unsigned index){
    unsigned left=(count+1)/2,side=index>=left,slot=side?index-left:index,n=side?count-left:left;
    return (CcFocusRect){side?591:20,240-(int)n*31+(int)slot*62,243,52};
}
static inline unsigned cc_focus_move(CcFocusTarget t,unsigned from,int dx,int dy){
    if(from>=t.count)return 0;
    CcFocusRect a=cc_focus_action_rect(t.count,from);unsigned best=from;int score=1000000;
    for(unsigned i=0;i<t.count;i++)if(i!=from&&t.actions[i].enabled){
        CcFocusRect b=cc_focus_action_rect(t.count,i);int x=b.x-a.x,y=b.y-a.y;
        if(dx){if(x*dx<=0)continue;}else{if(x||y*dy<=0)continue;}
        int n=dx?abs(y)*4+abs(x):abs(y);if(n<score){best=i;score=n;}
    }
    return best;
}
static inline bool cc_focus_contains(CcFocusRect r,int x,int y){return x>=r.x&&x<r.x+r.w&&y>=r.y&&y<r.y+r.h;}
static inline int cc_focus_hit(CcFocusTarget t,int x,int y){for(unsigned i=0;i<t.count;i++)if(cc_focus_contains(cc_focus_action_rect(t.count,i),x,y))return t.actions[i].enabled?(int)i:-2;return -1;}

typedef struct {bool active,cancelled;int hit,x,y;uint64_t modal;} CcFocusClick;
static inline int cc_focus_click(CcFocusClick *c,uint64_t modal,bool begin,bool down,bool blocked,int x,int y,int hit,int none){
    if(!c->active){if(!modal||!begin||!down||blocked)return none;
        *c=(CcFocusClick){.active=true,.hit=hit,.x=x,.y=y,.modal=modal};return none;}
    if(blocked||modal!=c->modal||abs(c->x-x)>=CC_FOCUS_SLOP||abs(c->y-y)>=CC_FOCUS_SLOP)c->cancelled=true;
    if(down)return none;
    int result=!c->cancelled&&modal&&hit==c->hit?hit:none;*c=(CcFocusClick){0};return result;
}
