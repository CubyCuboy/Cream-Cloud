#pragma once
#include <stdint.h>
#include <stdbool.h>

enum { NP_TOAST_MS=3400, NP_ENTER_MS=180, NP_EXIT_MS=230, NP_OPEN_MS=180,
       NP_W=356, NP_H=96, NP_LEFT=126, NP_RIGHT=728, NP_TOP=76, NP_BOTTOM=423, NP_TOAST_Y=74 };
typedef struct { int x,y,w,h; } NpBox;
typedef struct {
    unsigned revision;
    bool initialized;
    uint64_t since,opened;
    int origin_x;
    unsigned focus,drag,drag_source,art_revision;
    uint32_t preview_position;
    uint64_t last_level_paint;
} NowPlayingState;
static inline unsigned np_elapsed(uint64_t now,uint64_t then){
    if(now<then)return 0;
    uint64_t e=now-then;return e>UINT32_MAX?UINT32_MAX:(unsigned)e;
}
static inline bool np_visible(const NowPlayingState *s,uint64_t now){
    return s->since!=0 && now>=s->since && np_elapsed(now,s->since)<NP_TOAST_MS;
}
static inline int np_toast_x(const NowPlayingState *s,uint64_t now,bool reduced){
    unsigned e=np_elapsed(now,s->since);
    if(reduced)return 854-16-NP_W;
    unsigned n=e<NP_ENTER_MS?NP_ENTER_MS-e:e>NP_TOAST_MS-NP_EXIT_MS?e-(NP_TOAST_MS-NP_EXIT_MS):0;
    unsigned d=e<NP_ENTER_MS?NP_ENTER_MS:NP_EXIT_MS;
    if(n>d)n=d;
    return 854-16-NP_W+(int)((NP_W+16)*n*n/(d*d));
}
static inline unsigned np_open_progress(const NowPlayingState *s,uint64_t now,bool reduced){
    unsigned e=np_elapsed(now,s->opened);
    if(reduced||e>=NP_OPEN_MS)return 1000;
    unsigned p=e*1000/NP_OPEN_MS;
    return (unsigned)((uint64_t)p*p*(3000-2*p)/1000000);
}
static inline NpBox np_modal_box(const NowPlayingState *s,uint64_t now,bool reduced){
    unsigned p=np_open_progress(s,now,reduced);
    return (NpBox){s->origin_x+(NP_LEFT-s->origin_x)*(int)p/1000,NP_TOAST_Y+(NP_TOP-NP_TOAST_Y)*(int)p/1000,
        NP_W+(NP_RIGHT-NP_LEFT-NP_W)*(int)p/1000,NP_H+(NP_BOTTOM-NP_TOP-NP_H)*(int)p/1000};
}
static inline bool np_contains(NpBox b,int x,int y){return b.w>0&&b.h>0&&x>=b.x&&x<b.x+b.w&&y>=b.y&&y<b.y+b.h;}
static inline unsigned np_percent(int x,int start,int width){
    if(width<=0||x<=start)return 0;
    if(x>=start+width)return 100;
    return (unsigned)((x-start)*100/width);
}
/* One revision per committed track. No startup alert, or replay of a track change
 * that happened while Rest/another modal/media playback was active. */
static inline bool np_observe(NowPlayingState *s,bool *open,unsigned revision,bool playing,bool eligible,uint64_t now){
    bool redraw=false;
    if(!s->initialized){s->initialized=true;s->revision=revision;return false;}
    if(!eligible||!playing){
        redraw=*open||s->since!=0;*open=false;s->since=0;s->drag=s->drag_source=0;s->revision=revision;return redraw;
    }
    if(revision!=s->revision){
        s->revision=revision;s->drag=s->drag_source=0;redraw=true;
        if(!*open)s->since=now?now:1;
    }
    if(s->since && np_elapsed(now,s->since)>=NP_TOAST_MS){s->since=0;redraw=true;}
    return redraw;
}
static inline void np_open(NowPlayingState *s,uint64_t now,bool reduced){
    s->origin_x=np_visible(s,now)?np_toast_x(s,now,reduced):NP_LEFT+(NP_RIGHT-NP_LEFT-NP_W)/2;
    s->since=0;s->opened=now;s->focus=1;s->drag=s->drag_source=0;
}
static inline void np_close(NowPlayingState *s){s->since=0;s->opened=0;s->drag=s->drag_source=0;}

enum { NP_SLIDER_X=308,NP_SLIDER_W=330 };
static inline NpBox np_control(unsigned i){
    if(i<3)return (NpBox){303+(int)i*132,204,122,48};
    return (NpBox){NP_SLIDER_X-12,i==3?270:319,NP_SLIDER_W+24,42};
}
static inline NpBox np_close_box(void){return (NpBox){NP_LEFT+20,NP_BOTTOM-44,124,32};}
