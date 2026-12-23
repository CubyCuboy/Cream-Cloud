/* Focus moves independently from records: same controls on GamePad and TV. */
static Rect debug_control(const CcDebugView *d,unsigned i){
    static const Rect plain[]={{168,126,160,35},{334,126,160,35},{500,126,162,35},{668,126,171,35},{168,391,112,35},{286,391,112,35},{406,391,432,35}};
    static const Rect review[]={{168,391,80,35},{252,391,80,35},{336,391,139,35},{480,391,178,35},{663,391,175,35}};
    return d->preview?review[i]:plain[i];
}
static unsigned dbg_controls(const CcDebugView *d){return d->preview?5:7;}
static const Rect debug_console={168,169,671,215},debug_rail={820,175,12,202};
static Rect debug_event_row(unsigned i){return (Rect){176,174+(int)i*34,637,33};}
static int debug_hit(const UiView *v,int x,int y){
    if(contains(proto_settings_back,x,y))return UI_BACK;
    if(v->debug.detail)return UI_NONE;
    for(unsigned i=0;i<dbg_controls(&v->debug);i++)if(contains(debug_control(&v->debug,i),x,y))return (int)i;
    if(v->debug.window.total>CC_DBG_ROWS&&contains(debug_rail,x,y)){
        unsigned max=v->debug.window.total-CC_DBG_ROWS;
        return DBG_SCROLL_BASE+(int)((unsigned)(y-debug_rail.y)*max/(unsigned)(debug_rail.h-1));
    }
    for(unsigned i=0;i<v->debug.window.count;i++)if(contains(debug_event_row(i),x,y))return 20+(int)i;
    return UI_NONE;
}
static unsigned debug_label(const CcDebugView *d,unsigned i){
    if(d->preview){static const unsigned p[]={1813,1814,1811,1812,1815};return i<2&&d->oldest?p[1-i]:p[i];}
    if(!i)return d->previous?1803:1802;
    if(i==1){static const unsigned fs[]={1804,1805,1806,1807};return fs[d->filter%4];}
    if(i==2)return d->oldest?CC_TX_ACT_OLDEST:CC_TX_ACT_NEWEST;
    if(i==3)return cc_debug_verbose()?1816:1817;
    return i==4?(d->oldest?1814:1813):i==5?(d->oldest?1813:1814):1818;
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
    draw_proto_shell(v,7);draw_notch(v);
    label(168,86,667,3,ink,cc_text(d->preview?1819:1800));
    if(d->detail){
        const CcDbgEvent *e=&d->selected_event;char stamp[56]="--";time_t t=(time_t)e->epoch;struct tm ts;struct tm *dt=cc_dbg_time(t,&ts)?&ts:NULL;
        if(dt)strftime(stamp,sizeof(stamp),"%Y-%m-%d %H:%M:%S UTC",dt);
        card((Rect){168,138,669,265},border,cream);label(184,158,629,2,ink,debug_event_title(e));
        fit_label(184,191,624,1,muted,stamp);
        cloud_wrap(184,220,619,2,e->kind==DBG_ERROR?accent:ink,e->detail,7);
        shortcut_id(proto_settings_back,CC_TX_B_BACK_0208);return;
    }
    if(d->preview)fit_label(169,137,665,1,muted,cc_text(1820));
    for(unsigned i=0;i<dbg_controls(d);i++){Rect r=debug_control(d,i);bool focus=d->focus==i;
        card(r,focus?accent:border,focus?beige:cream);if(focus)focus_line(r);
        fit_label(r.x+8,r.y+11,r.w-15,1,ink,cc_text((CcTextId)debug_label(d,i)));}
    /* One console, stable rows and a scroll rail; only event details open
       their own page. The bounded runtime window is never an SD file read. */
    card(debug_console,border,icon_mix(cream,beige,42));
    if(!d->window.count)fit_label(183,248,638,2,muted,cc_text(1821));
    for(unsigned i=0;i<d->window.count;i++){
        const CcDbgEvent *e=&d->window.rows[i];Rect r=debug_event_row(i);
        if(i%2==0)pill(r,5,cream);
        char stamp[84]="--";time_t t=(time_t)e->epoch;struct tm ts;struct tm *tm=cc_dbg_time(t,&ts)?&ts:NULL;
        if(tm)strftime(stamp,sizeof(stamp),"%Y-%m-%d %H:%M:%S UTC",tm);
        pill((Rect){r.x+3,r.y+7,4,19},2,e->kind==DBG_ERROR?theme_error():e->kind==DBG_VIDEO?accent:muted);
        fit_label(r.x+12,r.y+3,302,1,e->kind==DBG_ERROR?theme_error():ink,debug_event_title(e));
        fit_label(r.x+r.w-282,r.y+3,274,1,muted,stamp);
        fit_label(r.x+12,r.y+18,r.w-21,1,muted,e->detail);
    }
    if(d->window.total>CC_DBG_ROWS){
        const unsigned max=d->window.total-CC_DBG_ROWS;
        int thumb=debug_rail.h*CC_DBG_ROWS/(int)d->window.total;if(thumb<17)thumb=17;
        int top=debug_rail.y+(debug_rail.h-thumb)*(int)d->offset/(int)max;
        pill(debug_rail,5,border);pill((Rect){debug_rail.x+2,top,debug_rail.w-4,thumb},4,accent);
    }
    if(v->settings_notice[0])fit_label(289,448,549,1,ink,v->settings_notice);
    else fit_label(289,448,549,1,muted,cc_text(d->previous&&d->window.unclean?1822:1823));
    shortcut_id(proto_settings_back,CC_TX_B_BACK_0208);
#include "workspace_end.inc"
}

