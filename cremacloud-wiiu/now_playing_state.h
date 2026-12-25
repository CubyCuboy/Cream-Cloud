#pragma once
#include <stdint.h>
#include <stdbool.h>

enum { NP_TOAST_MS=3400, NP_ENTER_MS=180, NP_EXIT_MS=230, NP_OPEN_MS=180, NP_ART_WAIT_MS=500,
       NP_W=356, NP_H=96, NP_LEFT=26, NP_RIGHT=828, NP_TOP=48, NP_BOTTOM=461, NP_TOAST_Y=74 };
typedef struct { int x,y,w,h; } NpBox;
typedef struct {
    unsigned revision;
    bool initialized,late_art_wait;
    uint64_t since,opened,art_wait_since;
    int origin_x;
    unsigned focus,drag,drag_source,art_revision;
    unsigned order_phase,order_selected;
    uint64_t order_since;
    uint32_t preview_position;
    uint64_t last_level_paint,art_ready_since;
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
/* Input belongs to the actual last painted tile, including its clipped
 * screen edge, not an extrapolated (and sometimes already expired) position. */
typedef struct {NpBox box;unsigned revision;uint64_t since;bool painted;} NpPaintedToast;
static inline bool np_painted_hit(const NpPaintedToast *p,const NowPlayingState *s,int x,int y){
    return p->painted&&p->revision==s->revision&&p->since==s->since&&s->since&&
        x>=0&&x<854&&y>=0&&y<480&&np_contains(p->box,x,y);
}
/* The owner is captured on DOWN, and drains hold/release even if the overlay
 * closes, the toast moves or the user moves outside its visible rectangle. */
typedef struct {bool owned;} NpContact;
static inline bool np_contact(NpContact *c,bool began,bool down,bool target,bool *activate){
    if(activate)*activate=false;
    if(c->owned){if(!down)c->owned=false;return true;}
    if(!began||!target)return false;
    c->owned=down;
    if(activate)*activate=true;
    return true;
}
static inline unsigned np_percent(int x,int start,int width){
    if(width<=0||x<=start)return 0;
    if(x>=start+width)return 100;
    return (unsigned)((x-start)*100/width);
}
/* One revision per committed track. No startup alert, or replay of a track change
 * that happened while Rest/another modal/media playback was active. */
static inline bool np_observe_art_ready(NowPlayingState *s,bool *open,unsigned revision,bool playing,bool eligible,bool art_pending,bool art_available,uint64_t now){
    bool redraw=false;
    if(!s->initialized){s->initialized=true;s->revision=revision;return false;}
    if(!eligible||!playing){
        redraw=*open||s->since!=0;*open=false;s->since=s->art_wait_since=0;s->late_art_wait=false;s->drag=s->drag_source=s->order_phase=0;s->revision=revision;return redraw;
    }
    if(revision!=s->revision){
        s->revision=revision;s->drag=s->drag_source=0;s->late_art_wait=false;redraw=true;
        if(!*open){
            s->since=art_pending?0:now?now:1;
            s->art_wait_since=art_pending?(now?now:1):0;
        }
    }
    /* Queued art often arrives before the track. Otherwise wait just a short
     * grace period, show real pending dots, and let late art reveal smoothly. */
    if(s->art_wait_since&&(!art_pending||np_elapsed(now,s->art_wait_since)>=NP_ART_WAIT_MS)){
        s->art_wait_since=0;
        if(!*open){s->since=now?now:1;s->late_art_wait=art_pending;redraw=true;}
    }
    /* A legacy verified-source comparison can take more than the short
       initial wait. Show its real image once even if the fallback notice
       already expired; do not notify again for a genuine no-art track. */
    if(s->late_art_wait&&!art_pending){
        s->late_art_wait=false;
        if(art_available&&!*open){
            s->since=np_visible(s,now)&&now>NP_ENTER_MS?now-NP_ENTER_MS:(now?now:1);redraw=true;
        }
    }
    if(s->since && np_elapsed(now,s->since)>=NP_TOAST_MS){s->since=0;redraw=true;}
    return redraw;
}
static inline bool np_observe_art(NowPlayingState *s,bool *open,unsigned revision,bool playing,bool eligible,bool art_pending,uint64_t now){
    return np_observe_art_ready(s,open,revision,playing,eligible,art_pending,false,now);
}
static inline bool np_observe(NowPlayingState *s,bool *open,unsigned revision,bool playing,bool eligible,uint64_t now){
    return np_observe_art(s,open,revision,playing,eligible,false,now);
}
static inline void np_open(NowPlayingState *s,uint64_t now,bool reduced){
    s->origin_x=np_visible(s,now)?np_toast_x(s,now,reduced):NP_LEFT+(NP_RIGHT-NP_LEFT-NP_W)/2;
    s->since=s->art_wait_since=0;s->late_art_wait=false;s->opened=now;s->focus=1;s->drag=s->drag_source=s->order_phase=0;
}
static inline void np_close(NowPlayingState *s){s->since=s->art_wait_since=0;s->late_art_wait=false;s->opened=0;s->drag=s->drag_source=s->order_phase=0;}

enum {NP_PREV=0,NP_PLAY=1,NP_NEXT=2,NP_VOLUME=3,NP_SEEK=4,NP_MUTE=5,NP_REPEAT=6,NP_ORDER=7,NP_CONTROL_COUNT=8,
      NP_SLIDER_X=414,NP_SLIDER_W=322,NP_SEEK_Y=226,NP_VOLUME_Y=286,
      NP_VOLUME_X=463,NP_VOLUME_W=263,NP_VOLUME_PCT_X=742,NP_VOLUME_PCT_W=70};
static inline NpBox np_slider_track(unsigned focus){
    return focus==NP_VOLUME?(NpBox){NP_VOLUME_X,NP_VOLUME_Y,NP_VOLUME_W,9}:
                            (NpBox){NP_SLIDER_X,NP_SEEK_Y,NP_SLIDER_W,9};
}
static inline NpBox np_control(unsigned i){
    if(i<3)return (NpBox){48+(int)i*125,347,119,44};
    if(i==NP_VOLUME||i==NP_SEEK){NpBox r=np_slider_track(i);return (NpBox){r.x-12,r.y-13,r.w+24,40};}
    /* Volume icon and slider have separate focus and nonoverlapping hit
       boxes on the same row. Neither can start the other's gesture. */
    if(i==NP_MUTE)return (NpBox){288,NP_VOLUME_Y-13,154,36};
    if(i==NP_REPEAT)return (NpBox){423,347,119,44};
    if(i==NP_ORDER)return (NpBox){548,347,257,44};
    return (NpBox){0};
}
static inline unsigned np_hit_control(int x,int y,bool timeline){
    for(unsigned i=0;i<NP_CONTROL_COUNT;++i)
        if((i!=NP_SEEK||timeline)&&np_contains(np_control(i),x,y))return i;
    return NP_CONTROL_COUNT;
}
static inline bool np_transport(unsigned f){return f<3||f==NP_REPEAT||f==NP_ORDER;}
static inline unsigned np_transport_step(unsigned f,int step){
    const unsigned row[]={NP_PREV,NP_PLAY,NP_NEXT,NP_REPEAT,NP_ORDER};
    unsigned i=0;while(i<4&&row[i]!=f)++i;
    return row[(i+(step<0?4u:1u))%5u];
}
static inline unsigned np_vertical(unsigned f,int step,bool timeline){
    /* From Previous, up reaches the speaker; the other transport controls
       keep the established shortcut to the volume slider. Right from the
       speaker reaches the slider without changing gain. */
    if(step<0){
        if(f==NP_PREV)return NP_MUTE;
        if(np_transport(f))return NP_VOLUME;
        if((f==NP_VOLUME||f==NP_MUTE)&&timeline)return NP_SEEK;
    }
    if(step>0){
        if(f==NP_SEEK)return NP_VOLUME;
        if(f==NP_VOLUME)return NP_PLAY;
        if(f==NP_MUTE)return NP_PREV;
    }
    return f;
}
static inline NpBox np_close_box(void){return (NpBox){NP_LEFT+20,NP_BOTTOM-49,124,34};}
static inline NpBox np_album_box(void){return (NpBox){48,102,226,226};}
static inline NpBox np_order_box(int dy){return (NpBox){435,131+dy,370,200};}
static inline NpBox np_order_row(unsigned i,int dy){return (NpBox){449,167+(int)i*42+dy,342,36};}
