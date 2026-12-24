/* One full-size console document with a fixed toolbar and shared scroll rail.
   Logical rectangles are transformed once by the workspace for both displays. */
static void setting_switch(Rect,const Palette*,bool,bool);
static Rect debug_control(const CcDebugView *d,unsigned i){
    static const Rect controls[]={
        {168,111,105,33},{279,111,105,33},{390,111,145,33},{541,111,142,33},{689,111,149,33},
        {168,150,163,29},{337,150,163,29},{506,150,163,29},{675,150,163,29},
        {589,439,249,35},{279,439,178,35},{463,439,178,35},{647,439,191,35}
    };
    (void)d;
    return i<sizeof(controls)/sizeof(controls[0])?controls[i]:(Rect){0,0,0,0};
}
static const Rect debug_console={168,184,670,248};
static const Rect debug_viewport={180,209,633,216};
enum { DEBUG_ROW_PITCH=54 };
static Rect debug_event_row(unsigned i){return (Rect){debug_viewport.x,debug_viewport.y+(int)i*DEBUG_ROW_PITCH,debug_viewport.w,DEBUG_ROW_PITCH-1};}
static int debug_hit(const UiView *v,int x,int y){
    if(!v->debug.state&&contains(proto_settings_back,x,y))return UI_BACK;
    if(v->debug.detail||v->debug.state)return UI_NONE;
    for(unsigned i=DBG_UI_CURRENT;i<=DBG_UI_DRIVE;++i)
        if(cc_debug_control_enabled(&v->debug,i)&&contains(debug_control(&v->debug,i),x,y))return (int)i;
    if(contains(debug_viewport,x,y)){
        const int shift=sc_owner==SC_DEBUG?sc_pos()%DEBUG_ROW_PITCH:0;
        unsigned row=(unsigned)(y-debug_viewport.y+shift)/DEBUG_ROW_PITCH;
        if(row<v->debug.window.count || (row==CC_DBG_ROWS&&shift&&v->debug.window.has_next))
            return DBG_UI_ROW+(int)row;
    }
    return UI_NONE;
}
static unsigned debug_label(const CcDebugView *d,unsigned i){
    switch(i){
    case DBG_UI_CURRENT:return CC_TX_CURRENT_0141;
    case DBG_UI_PREVIOUS:return CC_TX_PREVIOUS_0165;
    case DBG_UI_ORDER:return d->oldest?CC_TX_DBG_1814:CC_TX_DBG_1813;
    case DBG_UI_FOLLOW:return d->follow?CC_TX_DEBUG_LIVE:CC_TX_RESUME_0841;
    case DBG_UI_VERBOSE:return CC_TX_DEBUG_VERBOSE;
    case DBG_UI_ALL:return CC_TX_ALL_1031;
    case DBG_UI_ERRORS:return CC_TX_DEBUG_ERRORS;
    case DBG_UI_VIDEO:return CC_TX_VIDEO_1092;
    case DBG_UI_ACTIVITY:return CC_TX_ACTIVITY_0139;
    case DBG_UI_REVIEW:return CC_TX_DBG_1818;
    case DBG_UI_SD:return CC_TX_SAVE_TO_SD_0488;
    case DBG_UI_LAN:return CC_TX_DBG_1812;
    case DBG_UI_DRIVE:return CC_TX_DBG_1815;
    default:return CC_TX_EMPTY;
    }
}
static CcTextId debug_severity(const CcDbgEvent *e){
    return e->kind==DBG_ERROR?CC_TX_ERROR_1216:e->kind==DBG_SESSION?CC_TX_DEBUG_SESSION:
           e->kind==DBG_VIDEO?CC_TX_VIDEO_1092:CC_TX_DEBUG_EVENT;
}
static uint32_t debug_severity_tone(const CcDbgEvent *e){
    return e->kind==DBG_ERROR?theme_error():e->kind==DBG_SESSION?green:e->kind==DBG_VIDEO?accent:muted;
}
static void debug_stamp(const CcDbgEvent *e,char *stamp,size_t n,bool full){
    snprintf(stamp,n,"--");
    if(e->epoch<=0)return;
    const time_t now=time(NULL);OSCalendarTime calendar={0};
    OSTicksToCalendarTime(OSGetTime(),&calendar);
    struct tm wall={.tm_year=calendar.tm_year-1900,.tm_mon=calendar.tm_mon,.tm_mday=calendar.tm_mday,
        .tm_hour=calendar.tm_hour,.tm_min=calendar.tm_min,.tm_sec=calendar.tm_sec},local;
    if(cc_dbg_console_time(e->epoch,(long long)now,&wall,&local))
        strftime(stamp,n,full?"%Y-%m-%d %H:%M:%S":"%H:%M:%S",&local);
}
static const char *debug_event_title(const CcDbgEvent *e){
    if(!strncmp(e->detail,"session-start",13))return cc_text(1830);
    if(!strncmp(e->detail,"session-end",11))return cc_text(1831);
    if(!strncmp(e->detail,"crash",5))return cc_text(1832);
    unsigned id=0;if(sscanf(e->detail,"event=%u",&id)==1&&id>=1&&id<=14)return cc_text((CcTextId)(id<=8?1832+id:1833+id));
    if(!strncmp(e->detail,"video",5))return cc_text(1806);
    if(!strncmp(e->detail,"scroll ",7))return cc_text(CC_TX_ACT_SCROLL);
    return cc_text(1841);
}
static void draw_debug(const UiView *v){
#include "workspace_begin.inc"
    const CcDebugView *d=&v->debug;
    const Palette *p=appearance_material_palette(current_theme,dark_mode,solid_style);
    draw_proto_shell(v,7);draw_notch(v);
    label(168,80,475,3,ink,cc_text(d->preview?CC_TX_DBG_1819:CC_TX_DBG_1800));

    if(d->detail){
        const CcDbgEvent *e=&d->selected_event;char stamp[48];
        debug_stamp(e,stamp,sizeof(stamp),true);
        card((Rect){168,115,670,310},border,cream);
        settings_panel_heading(pane_x(pane_wide,182),125,pane_x(pane_wide,824)-pane_x(pane_wide,182),p,cc_text(CC_TX_DEBUG_RECORD_DETAIL));
        fit_label(182,171,615,2,ink,debug_event_title(e));
        uint32_t tone=debug_severity_tone(e);
        pill((Rect){182,199,136,29},7,icon_mix(cream,tone,100));
        fit_label(194,206,111,1,ink,cc_text(debug_severity(e)));
        fit_label(340,206,467,1,muted,stamp);
        horizontal(pane_x(pane_wide,184),237,pane_x(pane_wide,822)-pane_x(pane_wide,184),border);
        cloud_wrap(184,247,634,2,ink,e->detail,9);
        shortcut_id(proto_settings_back,CC_TX_B_BACK_0208);return;
    }

    char started[48]="--";CcDbgEvent t={.epoch=d->window.started};
    debug_stamp(&t,started,sizeof(started),true);
    fit_label(625,86,213,1,muted,d->previous&&d->window.unclean?cc_text(CC_TX_DEBUG_INTERRUPTED):started);

    if(d->preview){
        card((Rect){168,111,670,68},border,cream);
        action_icon(182,127,3,ICON_INFO,accent);
        fit_label(211,119,609,2,ink,cc_text(CC_TX_DEBUG_REVIEWED));
        cloud_wrap(211,138,605,1,v->settings_notice[0]?ink:muted,
            v->settings_notice[0]?v->settings_notice:cc_text(CC_TX_DEBUG_CONSOLE_PREVIEW),2);
    }else{
        for(unsigned i=DBG_UI_CURRENT;i<=DBG_UI_ACTIVITY;++i){
            Rect r=debug_control(d,i);
            bool enabled=cc_debug_control_enabled(d,i);
            bool marked=i==DBG_UI_CURRENT?!d->previous:i==DBG_UI_PREVIOUS?d->previous:i>=DBG_UI_ALL?d->filter==i-DBG_UI_ALL:i==DBG_UI_FOLLOW?d->follow:false;
            if(i==DBG_UI_VERBOSE){
                settings_panel_row(pane_rect(pane_wide,r),p,d->focus==i,false);
                fit_label(r.x+5,r.y+8,r.w-60,1,ink,cc_text(CC_TX_DEBUG_VERBOSE));
                setting_switch(pane_rect(pane_wide,(Rect){r.x+r.w-53,r.y+5,47,23}),p,cc_debug_verbose(),enabled);
                continue;
            }
            settings_panel_choice(pane_rect(pane_wide,r),p,d->focus==i,marked,enabled);
            if(marked&&enabled)pill((Rect){r.x+4,r.y+5,3,r.h-10},1,accent);
            int left=r.x+10,w=r.w-20;
            if(i==DBG_UI_FOLLOW){pill((Rect){r.x+13,r.y+11,9,9},4,d->follow?green:muted);left+=20;w-=20;}
            if(i==DBG_UI_ORDER){action_icon(r.x+11,r.y+8,2,ICON_MOTION,accent);left+=22;w-=22;}
            fit_label(left,r.y+(r.h-15)/2,w,1,enabled?ink:muted,cc_text((CcTextId)debug_label(d,i)));
        }
    }

    /* One parent surface and quiet dividers. Header and toolbar remain fixed. */
    card(debug_console,border,cream);
    fit_label(182,189,289,2,ink,cc_text(CC_TX_DEBUG_CONSOLE));
    char range[72];unsigned first=d->window.count?d->offset+1:0;
    snprintf(range,sizeof range,cc_text(CC_TX_DEBUG_RECORDS_COUNT),first,d->offset+d->window.count,d->window.total);
    fit_label(505,190,203,1,muted,range);
    fit_label(730,190,82,1,muted,cc_text(CC_TX_DEBUG_TIME_COL));
    horizontal(pane_x(pane_wide,180),207,pane_x(pane_wide,812)-pane_x(pane_wide,180),border);
    sc_open(SC_DEBUG,debug_viewport,DEBUG_ROW_PITCH,1,CC_DBG_ROWS,0,d->window.total,d->offset);
    if(!sc_paint)sc_clip=pane_rect(pane_wide,debug_viewport);
    if(!d->window.count){
        action_icon(491,276,4,ICON_INFO,muted);
        cloud_wrap(215,317,550,2,muted,cc_text(CC_TX_DBG_1821),2);
    }
    const unsigned visible=d->window.count+(sc_extra&&d->window.has_next?1u:0u);
    for(unsigned i=0;i<visible;++i){
        const CcDbgEvent *e=i<d->window.count?&d->window.rows[i]:&d->window.next;
        Rect r=sc_box(debug_event_row(i));
        settings_panel_row(pane_rect(pane_wide,r),p,d->focus==DBG_UI_ROW+i,i+1<visible);
        const uint32_t tone=debug_severity_tone(e);
        pill((Rect){r.x+9,r.y+7,81,24},6,icon_mix(cream,tone,e->kind==DBG_ERROR?116:64));
        pill((Rect){r.x+12,r.y+12,4,14},2,tone);
        fit_label(r.x+21,r.y+11,67,1,ink,cc_text(debug_severity(e)));
        fit_label(r.x+99,r.y+1,r.w-209,2,e->kind==DBG_ERROR?theme_error():ink,debug_event_title(e));
        char stamp[48];debug_stamp(e,stamp,sizeof(stamp),false);
        fit_label(r.x+r.w-83,r.y+2,79,1,muted,stamp);
        cloud_wrap(r.x+99,r.y+17,r.w-112,1,muted,e->detail,2);
    }
    sc_close();

    if(!d->state)shortcut_id(proto_settings_back,CC_TX_B_BACK_0208);
    if(d->preview){
        if(d->state){
            pill((Rect){168,439,670,35},8,beige);
            fit_label(183,449,641,1,ink,cc_text(CC_TX_DBG_1824));
        }else for(unsigned i=DBG_UI_SD;i<=DBG_UI_DRIVE;++i){
            Rect r=debug_control(d,i);bool enabled=cc_debug_control_enabled(d,i);
            settings_panel_choice(pane_rect(pane_wide,r),p,d->focus==i,false,enabled);
            Icon mark=i==DBG_UI_SD?ICON_SAVE:i==DBG_UI_LAN?ICON_LAN:ICON_CLOUD;
            action_icon(r.x+9,r.y+9,2,mark,enabled?accent:muted);
            fit_label(r.x+33,r.y+10,r.w-40,1,enabled?ink:muted,cc_text((CcTextId)debug_label(d,i)));
        }
    }else{
        if(v->settings_notice[0])cloud_wrap(279,439,302,1,ink,v->settings_notice,2);
        else if(d->previous&&d->window.unclean)cloud_wrap(279,439,301,1,theme_error(),cc_text(CC_TX_DBG_1822),2);
        else if(visible_pad_button(PAD_L)&&visible_pad_button(PAD_R))fit_label(279,449,301,1,muted,cc_text(CC_TX_DEBUG_NAV_HINT));
        else cloud_wrap(279,439,301,1,muted,cc_text(CC_TX_DEBUG_DETAIL_HINT),2);
        Rect r=debug_control(d,DBG_UI_REVIEW);
        bool enabled=cc_debug_control_enabled(d,DBG_UI_REVIEW);
        settings_panel_choice(pane_rect(pane_wide,r),p,d->focus==DBG_UI_REVIEW,false,enabled);
        action_icon(r.x+11,r.y+10,2,ICON_SEND,enabled?accent:muted);
        fit_label(r.x+37,r.y+10,r.w-46,1,enabled?ink:muted,cc_text(CC_TX_DBG_1818));
    }
#include "workspace_end.inc"
}
