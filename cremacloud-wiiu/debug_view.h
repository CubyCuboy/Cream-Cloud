#pragma once
#include "debug_session.h"
enum { UI_DEBUG_SETTINGS_TILE=11, UI_DEBUG_PAGE=25, UI_CLOUD_DEBUG=-1830, DBG_SCROLL_BASE=1000 };
enum { DBG_UI_CURRENT, DBG_UI_PREVIOUS, DBG_UI_ORDER, DBG_UI_FOLLOW, DBG_UI_VERBOSE,
       DBG_UI_ALL, DBG_UI_ERRORS, DBG_UI_VIDEO, DBG_UI_ACTIVITY, DBG_UI_REVIEW,
       DBG_UI_SD, DBG_UI_LAN, DBG_UI_DRIVE, DBG_UI_ROW=20 };
typedef struct {
    bool previous,preview,detail,oldest,follow,follow_before_preview;
    CcDbgEvent selected_event;
    unsigned filter,offset,focus,generation;
    int state;
    CcDbgWindow window;
    /* The last rendered snapshot is an anchor, not a second recording. */
    unsigned rendered_offset,rendered_filter;
    bool rendered_previous,rendered_oldest,rendered_preview;
} CcDebugView;
static inline unsigned cc_debug_max_offset(unsigned total){return total>CC_DBG_ROWS?total-CC_DBG_ROWS:0;}
static inline bool cc_debug_control_enabled(const CcDebugView *v,unsigned i){
    if(v->state)return false;
    if(i>=DBG_UI_ROW)return i-DBG_UI_ROW<v->window.count;
    if(v->preview)return i>=DBG_UI_SD&&i<=DBG_UI_DRIVE&&v->window.count;
    return i<=DBG_UI_REVIEW&&(i!=DBG_UI_FOLLOW||!v->previous)&&(i!=DBG_UI_REVIEW||v->window.count);
}
static inline unsigned cc_debug_first_row(const CcDebugView *v){return v->window.count?DBG_UI_ROW:(v->preview?DBG_UI_SD:DBG_UI_REVIEW);}
static inline bool cc_debug_live(const CcDebugView *v){return !v->previous&&!v->preview;}
static inline unsigned cc_debug_latest_offset(const CcDebugView *v){
    return v->oldest?cc_debug_max_offset(v->window.total):0;
}
static inline void cc_debug_resume(CcDebugView *v){
    if(!cc_debug_live(v))return;
    v->follow=true;v->offset=cc_debug_latest_offset(v);
}
static inline void cc_debug_manual_offset(CcDebugView *v,unsigned offset){
    unsigned max=cc_debug_max_offset(v->window.total);v->offset=offset>max?max:offset;
    v->follow=cc_debug_live(v)&&v->offset==cc_debug_latest_offset(v);
}
static inline void cc_debug_page(CcDebugView *v,int direction){
    if(direction<0)cc_debug_manual_offset(v,v->offset>CC_DBG_ROWS?v->offset-CC_DBG_ROWS:0);
    else cc_debug_manual_offset(v,v->offset+CC_DBG_ROWS);
}
static inline void cc_debug_reveal_focus(CcDebugView *v){
    if(v->focus>=DBG_UI_ROW && v->focus-DBG_UI_ROW>=v->window.count)
        v->focus=v->window.count?DBG_UI_ROW+v->window.count-1:cc_debug_first_row(v);
    if(!cc_debug_control_enabled(v,v->focus) && !v->state)
        v->focus=v->preview?cc_debug_first_row(v):v->previous?DBG_UI_PREVIOUS:DBG_UI_CURRENT;
}
/* Vertical navigation treats the log as a real selectable list. The
   selected row remains visible and the same movement scrolls past edges. */
static inline void cc_debug_nav(CcDebugView *v,int dx,int dy){
    cc_debug_reveal_focus(v);unsigned i=v->focus;
    if(i>=DBG_UI_ROW){
        unsigned row=i-DBG_UI_ROW;
        if(dx){cc_debug_page(v,dx);return;}
        if(dy<0){
            if(row){v->focus--;}
            else if(v->offset){cc_debug_manual_offset(v,v->offset-1);}
            else if(!v->preview)v->focus=DBG_UI_ALL+v->filter;
        }else if(dy>0){
            if(row+1<v->window.count){v->focus++;}
            else if(v->offset<cc_debug_max_offset(v->window.total))cc_debug_manual_offset(v,v->offset+1);
            else v->focus=v->preview?DBG_UI_SD:DBG_UI_REVIEW;
        }
        return;
    }
    if(v->preview){
        if(dy<0 && v->window.count){v->focus=DBG_UI_ROW+v->window.count-1;}
        else if(dx){int j=(int)i+dx;if(j>=DBG_UI_SD&&j<=DBG_UI_DRIVE)v->focus=(unsigned)j;}
        return;
    }
    if(i==DBG_UI_REVIEW){
        if(dy<0){v->focus=v->window.count?DBG_UI_ROW+v->window.count-1:DBG_UI_ALL+v->filter;}
        return;
    }
    if(i<=DBG_UI_VERBOSE){
        if(dy>0)v->focus=DBG_UI_ALL+v->filter;
        else if(dx)for(int j=(int)i+dx;j>=DBG_UI_CURRENT&&j<=DBG_UI_VERBOSE;j+=dx)
            if(cc_debug_control_enabled(v,(unsigned)j)){v->focus=(unsigned)j;break;}
    }else{
        if(dy<0)v->focus=v->previous?DBG_UI_PREVIOUS:DBG_UI_CURRENT;
        else if(dy>0&&v->window.count){v->focus=DBG_UI_ROW;}
        else if(dx){int j=(int)i+dx;if(j>=DBG_UI_ALL&&j<=DBG_UI_ACTIVITY)v->focus=(unsigned)j;}
    }
}
unsigned cc_debug_generation(void);
bool cc_debug_verbose(void);
void cc_debug_set_verbose(bool enabled);
bool cc_debug_view(CcDebugView *v);
bool cc_debug_freeze(CcDebugView *v);
bool cc_debug_export(int action);
int cc_debug_result(char *path,size_t pc,char *name,size_t nc);
