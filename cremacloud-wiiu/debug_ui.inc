/* Focus moves independently from records: same controls on GamePad and TV. */
static Rect debug_control(const CcDebugView *d,unsigned i){
    static const Rect plain[]={{167,126,160,35},{333,126,160,35},{499,126,162,35},{667,126,171,35},{168,388,112,35},{286,388,112,35},{406,388,432,35}};
    static const Rect review[]={{167,388,80,35},{251,388,80,35},{336,388,139,35},{480,388,178,35},{663,388,175,35}};
    return d->preview?review[i]:plain[i];
}
static unsigned dbg_controls(const CcDebugView *d){return d->preview?5:7;}
static int debug_hit(const UiView *v,int x,int y){
    if(contains(proto_settings_back,x,y))return UI_BACK;
    if(v->debug.detail)return UI_NONE;
    for(unsigned i=0;i<dbg_controls(&v->debug);i++)if(contains(debug_control(&v->debug,i),x,y))return (int)i;
    for(unsigned i=0;i<v->debug.window.count;i++)if(contains((Rect){168,176+(int)i*51,670,47},x,y))return 20+(int)i;
    return UI_NONE;
}
static unsigned debug_label(const CcDebugView *d,unsigned i){
    if(d->preview){static const unsigned p[]={1813,1814,1811,1812,1815};return p[i];}
    if(!i)return d->previous?1803:1802;
    if(i==1){static const unsigned fs[]={1804,1805,1806,1807};return fs[d->filter%4];}
    if(i==2){static const unsigned ds[]={1808,1809,1810};return ds[d->day%3];}
    if(i==3)return cc_debug_verbose()?1816:1817;
    return i==4?1813:i==5?1814:1818;
}
static const char *debug_event_title(const CcDbgEvent *e){
    if(!strncmp(e->detail,"session-start",13))return cc_text(1830);
    if(!strncmp(e->detail,"session-end",11))return cc_text(1831);
    if(!strncmp(e->detail,"crash",5))return cc_text(1832);
    unsigned id=0;if(sscanf(e->detail,"event=%u",&id)==1&&id>=1&&id<=14)return cc_text((CcTextId)(id<=8?1832+id:1833+id));
    if(!strncmp(e->detail,"video",5))return cc_text(1806);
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
    if(!d->window.count)fit_label(183,248,638,2,muted,cc_text(1821));
    for(unsigned i=0;i<d->window.count;i++){
        const CcDbgEvent *e=&d->window.rows[i];Rect r={168,176+(int)i*51,670,47};card(r,border,cream);
        char stamp[84]="--";time_t t=(time_t)e->epoch;struct tm ts;struct tm *tm=cc_dbg_time(t,&ts)?&ts:NULL;
        if(tm)strftime(stamp,sizeof(stamp),"%Y-%m-%d %H:%M:%S UTC",tm);
        fit_label(r.x+10,r.y+7,315,2,e->kind==DBG_ERROR?accent:ink,debug_event_title(e));
        fit_label(r.x+367,r.y+8,291,1,muted,stamp);
        fit_label(r.x+10,r.y+30,r.w-20,1,muted,e->detail);
    }
    if(v->settings_notice[0])fit_label(289,448,549,1,ink,v->settings_notice);
    else fit_label(289,448,549,1,muted,cc_text(d->previous&&d->window.unclean?1822:1823));
    shortcut_id(proto_settings_back,CC_TX_B_BACK_0208);
#include "workspace_end.inc"
}

