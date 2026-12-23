/* Full-screen onboarding is independent from the rail, notch and dialogs. */
static void rest_sprite(unsigned frame,int x,int y);
static void rest_center(int y,int max,int size,uint32_t color,const char *text);
static const char *setup_text(const SetupWizard *w,unsigned id){return cc_text_in((CcTextId)id,(CcLanguageMode)w->prefs.lang);}
static unsigned setup_value_id(const SetupOptions *o,unsigned row,unsigned step){
    if(step==1)return row==0?themes[o->theme].name:row==1?(o->dark?607:605):row==2?(o->solid?1008:1240):(o->drawer?2022:2021);
    if(!row)return o->private_ips?718:723;
    if(row==1)return o->live?138:348;
    if(row==2)return o->hover==0?348:o->hover==1?2023:2024;
    return o->reduce?138:348;
}
static Rect setup_box(const SetupWizard *w,unsigned i){
    unsigned n=setup_rows(w->step);
    if(i<n)return (Rect){71,144+(int)i*52,712,44};
    if(i==n)return (Rect){533,406,250,45};
    if(i==n+1 && w->step)return (Rect){71,406,156,45};
    return (Rect){239,406,220,45};
}
static int setup_hit(const UiView *v,int x,int y){
    const SetupWizard *w=&v->setup;
    if(w->step>=SETUP_PAGES)return UI_NONE;
    for(unsigned i=0;i<setup_items(w);++i)if(contains(setup_box(w,i),x,y))return (int)i;
    return UI_NONE;
}
static void draw_setup(const UiView *v){
    const SetupWizard *w=&v->setup;const SetupOptions *o=&w->prefs;const Palette *p=appearance_palette(o->theme,o->dark!=0);
    for(int y=0;y<HEIGHT;++y)horizontal(0,y,WIDTH,p->base);
    if(w->step==SETUP_WELCOME){
        unsigned t=w->welcome_frame>17?17:w->welcome_frame;int lift=(int)((17-t)*(17-t)/17);
        if(rest_art)rest_sprite(t,(WIDTH-REST_ART_SIDE)/2,92+lift);
        else{pill((Rect){361,142+lift,132,87},38,p->panel);action_icon(407,164+lift,5,ICON_CHECK,p->success);}
        rest_center(269+lift,650,3,p->text,setup_text(w,2034));pill((Rect){265,321,324,5},3,p->outline);
        pill((Rect){265,321,(int)(324*t/17),5},3,p->primary);return;
    }
    unsigned page=w->step,n=setup_rows(page);char line[170];
    snprintf(line,sizeof line,"%s  %u / %u",setup_text(w,2000),page+1,SETUP_PAGES);
    fit_label(72,32,672,1,p->secondary,line);
    fit_label(71,58,713,3,p->text,setup_text(w,2002+page));
    fit_label(72,98,711,1,p->secondary,setup_text(w,2007+page));
    for(unsigned i=0;i<SETUP_PAGES;++i)pill((Rect){71+(int)i*144,124,136,4},2,i<=page?p->primary:p->outline);
    for(unsigned i=0;i<setup_items(w);++i){
        Rect r=setup_box(w,i);bool focus=w->focus==i,selected=page==0 && i<n && o->lang==(i==0?0:i==1?2:1);
        card(r,focus?p->primary:p->outline,focus?p->panel:p->surface);
        if(focus)pill((Rect){r.x+2,r.y+9,4,r.h-18},2,p->primary);
        const char *right=NULL;unsigned id=0;
        if(i<n){
            if(!page){id=i==0?2012:i==1?1227:1226;right=i==0?setup_text(w,2013):cc_text_in(CC_TX_LANGUAGE_SELECT_HERE,i==1?CC_LANG_SPANISH:CC_LANG_ENGLISH);}
            else if(page==1 || page==2){id=(page==1?2015:2025)+i;right=setup_text(w,setup_value_id(o,i,page));}
            else id=drive_setup_ready()?2030:drive_view()->pending?2031:2029;
        }else if(i==n)id=page==4?2033:2019;else if(i==n+1 && page)id=2020;else id=2032;
        fit_label(r.x+17,r.y+13,right?370:r.w-30,2,p->text,setup_text(w,id));
        if(right)fit_label(r.x+405,r.y+15,r.w-450,1,p->secondary,right);
        if(selected)action_icon(r.x+r.w-34,r.y+11,2,ICON_CHECK,p->success);
    }
    if(page==3){const DriveView *d=drive_view();
        if(d->pending){fit_label(84,216,688,2,p->text,d->url);fit_label(84,258,688,3,p->primary,d->code);}
        else if(d->auth_error || d->busy)fit_label(84,216,688,1,p->secondary,cc_tr(d->status));
        else fit_label(84,216,688,1,p->secondary,setup_text(w,2035));}
    if(page==4){
        const unsigned lang=o->lang==2?1227:o->lang==1?1226:2012;
        unsigned left[]={2002,2015,2016,2017,2018,2025,2026,2027,2028,2005};
        unsigned right[]={lang,themes[o->theme].name,setup_value_id(o,1,1),setup_value_id(o,2,1),setup_value_id(o,3,1),setup_value_id(o,0,2),setup_value_id(o,1,2),setup_value_id(o,2,2),setup_value_id(o,3,2),drive_setup_ready()?2030:2036};
        for(unsigned i=0;i<10;++i){int x=71+(i%2)*361,y=143+(i/2)*45;card((Rect){x,y,350,42},p->outline,p->surface);fit_label(x+12,y+4,326,1,p->secondary,setup_text(w,left[i]));fit_label(x+12,y+22,326,2,p->text,setup_text(w,right[i]));}
    }
    if(w->error)fit_label(73,378,708,1,p->secondary,setup_text(w,w->error==3?2039:w->error==2?2038:2037));
}
