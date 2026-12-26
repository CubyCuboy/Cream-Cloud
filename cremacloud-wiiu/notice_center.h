#pragma once
#include <stdint.h>
#include <stdbool.h>
/* Notification identity is never a sorted-list index. Offer serials live in
   a disjoint namespace from immutable history records. No file is owned here. */
enum { NC_INFO,NC_IN,NC_OUT,NC_SEND_FAIL,NC_DRIVE,NC_LINK,NC_RECEIVE_FAIL,NC_FILE,NC_REMOTE_FILE_FAIL,NC_UPDATE,NC_CONTROLLER,NC_DEVICE };
enum { NC_CHOOSE,NC_READ,NC_MENU,NC_DELETE, NC_COLUMNS };
enum { NC_BACK,NC_ALL,NC_BULK_READ,NC_BULK_DELETE };
enum { NA_ACCEPT,NA_DENY,NA_CANCEL,NA_RETRY,NA_CONNECT,NA_TEST,NA_DROP,NA_OPEN,NA_INFO,NA_UPDATE_DETAILS,NA_UPDATE_OPEN,NA_UPDATE_LATER };
enum { NP_NONE,NP_ACTIONS,NP_DELETE,NP_DISCONNECT,NP_PROBE };
enum { NPR_IDLE,NPR_WAIT,NPR_RUN,NPR_OK,NPR_ERR };
typedef struct {unsigned state;bool sim;int rtt;uint64_t since,checked,finished;} NoticeProbe;
static inline bool nc_probe_active(const NoticeProbe *p){return p->state==NPR_WAIT||p->state==NPR_RUN;}
static inline void nc_probe_start(NoticeProbe *p,bool sim,uint64_t now){*p=(NoticeProbe){.state=sim?NPR_RUN:NPR_WAIT,.sim=sim,.rtt=-1,.since=now};}
static inline void nc_probe_finish(NoticeProbe *p,bool ok,int rtt,uint64_t now){
 if(!nc_probe_active(p))return;
 p->state=ok?NPR_OK:NPR_ERR;p->rtt=ok&&rtt>=0?rtt:-1;p->finished=now;
}
enum { NB_ROW=-3500,NB_ACTION=-4000,NB_FOOT=-4010,NB_YES=-4020,NB_NO=-4021 };
typedef struct { unsigned col,foot_col,menu_index,popup,available;bool footer,yes;
 uint64_t target,delete_ids[65];unsigned delete_count;int feedback;uint64_t exit_ms;unsigned exit_frame;bool exit_sim;NoticeProbe probe; } NoticeNav;
typedef struct { unsigned read,selected,deleted,retried; } NoticeDemo;
typedef struct {uint64_t id;unsigned kind;bool read,selected,pending;} NoticeRow;
static inline bool nc_offer_id(uint64_t id){return (id>>32)==1;}
static inline unsigned nc_actions(unsigned kind,unsigned out[3]){
 switch(kind){
 case NC_IN:out[0]=NA_ACCEPT;out[1]=NA_DENY;return 2;
 case NC_OUT:return 0; /* Informational: only its sender/queue can manage the request. */
 case NC_SEND_FAIL:case NC_DRIVE:case NC_RECEIVE_FAIL:out[0]=NA_RETRY;return 1;
 case NC_LINK:out[0]=NA_CONNECT;out[1]=NA_TEST;out[2]=NA_DROP;return 3;
 case NC_FILE:out[0]=NA_OPEN;return 1;
 case NC_UPDATE:out[0]=NA_UPDATE_DETAILS;out[1]=NA_UPDATE_OPEN;out[2]=NA_UPDATE_LATER;return 3;
 default:out[0]=NA_INFO;return 1;
 }
}
/* One capability mask drives painted targets, touch hit tests and controller focus. */
static inline unsigned nc_row_buttons(NoticeRow row,unsigned caps){
 if(!row.id)return 0;
 return (1u<<NC_CHOOSE)|(1u<<NC_READ)|(row.kind!=NC_IN?(1u<<NC_DELETE):0)|
        ((caps && row.kind!=NC_OUT && row.kind!=NC_INFO)?(1u<<NC_MENU):0);
}
static inline unsigned nc_footer_buttons(unsigned n,unsigned selected,unsigned erasable){
 return (1u<<NC_BACK)|(n?1u<<NC_ALL:0)|(selected?1u<<NC_BULK_READ:0)|(erasable?1u<<NC_BULK_DELETE:0);
}
static inline unsigned nc_option_buttons(unsigned kind,unsigned caps){
 unsigned a[3],n=nc_actions(kind,a),m=0;
 for(unsigned i=0;i<n;i++)if(caps&(1u<<a[i]))m|=1u<<i;return m;
}
static inline bool nc_pending(unsigned kind){return kind==NC_IN||kind==NC_OUT;}
static inline bool nc_marked(uint64_t id,const uint64_t *ids,unsigned n){while(n--)if(ids[n]==id)return true;return false;}

/* 180ms reversible drawer fade, with one final composed frame. The backdrop
 * is cached by the renderer; only the existing sheet's pixels are blended. */
enum { NC_MOTION_MS=180 };
static inline unsigned nc_motion_alpha(uint64_t since,bool closing,uint64_t now){
    if(!since||now<since)return closing?0:255;
    unsigned t=now-since>=NC_MOTION_MS?255:(unsigned)((now-since)*255/NC_MOTION_MS);
    unsigned eased=255-(255-t)*(255-t)/255;
    return closing?255-eased:eased;
}
static inline bool nc_motion_tick(bool active,bool immediate,bool reduced,uint64_t now,bool *last,uint64_t *since,bool *closing,unsigned *frame){
    bool changed=false;
    if(active!=*last){*last=active;changed=true;
        if(immediate||reduced){*since=0;*closing=false;*frame=0;}
        else{*since=now?now:1;*closing=!active;*frame=0;}}
    if(!*since)return changed;
    if(immediate||reduced||now<*since||now-*since>=NC_MOTION_MS){*since=0;*closing=false;*frame=0;return true;}
    unsigned next=1+(unsigned)((now-*since)/17u);if(next!=*frame){*frame=next;return true;}return changed;
}
