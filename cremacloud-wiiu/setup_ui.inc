/* The wizard always owns the full logical GamePad surface. No sidebar scaling. */
static void rest_sprite(unsigned frame,int x,int y);
static void rest_center(int y,int max,int size,uint32_t color,const char *text);
static int cloud_measure(const char *text,int size);
static int cloud_font_height(int size);
static void cloud_top_label(int x,int top,int width,int size,uint32_t color,const char *text);
static size_t cloud_line(char line[192],const char *text,int width,int size);
#include "setup_layout.h"
static const char *setup_text(const SetupWizard *w,unsigned id){return cc_text_in((CcTextId)id,(CcLanguageMode)w->prefs.lang);}
static unsigned setup_value_id(const SetupOptions *o,unsigned row,unsigned step){
    if(step==1)return row==0?themes[o->theme].name:row==1?(o->dark?607:605):row==2?(o->solid?1008:1240):(o->drawer?2022:2021);
    if(!row)return o->private_ips?718:723;
    if(row==1)return o->live?138:348;
    if(row==2)return o->hover==0?348:o->hover==1?2023:2024;
    return o->reduce?138:348;
}
static int setup_hit(const UiView *v,int x,int y){
    const SetupWizard *w=&v->setup;
    if(w->step>=SETUP_PAGES)return UI_NONE;
    for(unsigned i=0;i<setup_items(w);++i)if(contains(setup_box(w,i),x,y))return (int)i;
    return UI_NONE;
}
/* Never shorten a button to "...". Measure the actual font and wrap whole words.
   The complete string and geometry are cached, so pointing at a stationary
   control doesn't repeatedly allocate text or remeasure its words. */
static void setup_copy(Rect r,int size,uint32_t color,const char *value,bool center){
    if(!value||!*value||r.w<=0||r.h<=0)return;
    typedef struct {char source[256],line[3][192];int width,size,px[3],count;TTF_Font *font;} SetupType;
    static SetupType cache[48];static unsigned insert;
    TTF_Font *font=size==3?title_font:body_font;
    SetupType *t=NULL;
    for(unsigned j=0;j<48;++j)if(cache[j].width==r.w && cache[j].size==size && cache[j].font==font && !strcmp(cache[j].source,value)){t=&cache[j];break;}
    if(!t){
        t=&cache[insert++%48];t->width=r.w;t->size=size;t->font=font;t->count=0;
        snprintf(t->source,sizeof(t->source),"%s",value);
        const char *at=t->source;
        while(*at&&t->count<3){
            char *line=t->line[t->count];size_t take=cloud_line(line,at,r.w,size);
            if(!take)break;
            t->px[t->count++]=cloud_measure(line,size);at+=take;
        }
    }
    int height=cloud_font_height(size),top=r.y+(r.h-(height+2)*t->count+2)/2;
    for(int j=0;j<t->count;++j)cloud_top_label(r.x+(center?(r.w-t->px[j])/2:0),top+j*(height+2),r.w,size,color,t->line[j]);
}
static void setup_outline(Rect r,const Palette *p,bool focus,bool solid){
    uint32_t surface=solid?p->surface:icon_mix(p->surface,p->panel,42);
    pill(r,14,focus?p->primary:p->outline);
    int d=focus?3:1;
    pill((Rect){r.x+d,r.y+d,r.w-2*d,r.h-2*d},14-d,surface);
}
static void setup_footer(const SetupWizard *w,const Palette *p){
    unsigned n=setup_rows(w->step);
    horizontal(27,398,800,p->outline);
    for(unsigned i=n;i<setup_items(w);++i){
        bool primary=i==n,prev=i==n+1&&w->step,focus=w->focus==i;
        unsigned id=primary?(w->step==4?2033:2019):prev?2020:2032;
        Rect r=setup_box(w,i);
        if(primary){
            pill(r,16,focus?p->text:p->primary);
            if(focus)pill((Rect){r.x+4,r.y+4,r.w-8,r.h-8},12,p->primary);
            setup_copy((Rect){r.x+13,r.y+4,r.w-26,r.h-8},2,p->base,setup_text(w,id),true);
        }else{
            setup_outline(r,p,focus,w->prefs.solid!=0);
            setup_copy((Rect){r.x+10,r.y+4,r.w-20,r.h-8},2,p->text,setup_text(w,id),true);
        }
    }
}
static void draw_setup(const UiView *v){
    const SetupWizard *w=&v->setup;const SetupOptions *o=&w->prefs;const Palette *p=appearance_palette(o->theme,o->dark!=0);
    for(int y=0;y<HEIGHT;++y)horizontal(0,y,WIDTH,p->base);
    if(w->step==SETUP_WELCOME){
        unsigned t=w->welcome_frame>17?17:w->welcome_frame;int lift=(int)((17-t)*(17-t)/17);
        if(rest_art)rest_sprite(t,(WIDTH-REST_ART_SIDE)/2,92+lift);
        else{pill((Rect){361,142+lift,132,87},38,p->panel);action_icon(407,164+lift,5,ICON_CHECK,p->success);}
        rest_center(269+lift,650,3,p->text,setup_text(w,2034));pill((Rect){265,321,324,5},3,p->outline);
        if(t)pill((Rect){265,321,(int)(324*t/17),5},3,p->primary);return;
    }
    unsigned page=w->step,n=setup_rows(page);char ordinal[20];
    static const Icon marks[]={ICON_LANGUAGE,ICON_PALETTE,ICON_EYE_OFF,ICON_CLOUD,ICON_CHECK};
    snprintf(ordinal,sizeof ordinal,"%u / %u",page+1,SETUP_PAGES);
    pill((Rect){27,20,60,60},18,p->panel);action_icon(41,34,4,marks[page],p->primary);
    setup_copy((Rect){103,8,542,26},1,p->secondary,setup_text(w,2000),false);
    setup_copy((Rect){103,32,625,33},3,p->text,setup_text(w,2002+page),false);
    setup_copy((Rect){103,64,717,33},1,p->secondary,setup_text(w,2007+page),false);
    pill((Rect){752,16,75,37},16,p->panel);
    setup_copy((Rect){758,18,63,33},2,p->primary,ordinal,true);
    for(unsigned i=0;i<SETUP_PAGES;++i)pill((Rect){27+(int)i*161,101,156,5},2,i<=page?p->primary:p->outline);
    for(unsigned i=0;i<n;++i){
        Rect r=setup_box(w,i);bool focus=w->focus==i;
        bool selected=!page && o->lang==(i==0?0:i==1?2:1);
        setup_outline(r,p,focus,o->solid!=0);
        if(!page){
            pill((Rect){r.x+18,r.y+22,30,30},15,selected?p->primary:p->outline);
            if(selected)action_icon(r.x+25,r.y+29,2,ICON_CHECK,p->base);
            else pill((Rect){r.x+21,r.y+25,24,24},12,p->surface);
            const char *invite=i?cc_text_in(CC_TX_LANGUAGE_SELECT_HERE,i==1?CC_LANG_SPANISH:CC_LANG_ENGLISH):setup_text(w,2013);
            setup_copy((Rect){r.x+63,r.y+4,r.w-88,37},3,p->text,setup_text(w,i==0?2012:i==1?1227:1226),false);
            setup_copy((Rect){r.x+64,r.y+40,r.w-89,27},1,p->secondary,invite,false);
        }else if(page==1||page==2){
            int side=266;
            setup_copy((Rect){r.x+22,r.y+4,r.w-side-56,r.h-8},2,p->text,setup_text(w,(page==1?2015:2025)+i),false);
            Rect val={r.x+r.w-side-14,r.y+8,side,r.h-16};
            pill(val,13,icon_mix(p->surface,p->primary,30));
            setup_copy((Rect){val.x+9,val.y+2,val.w-18,val.h-4},2,p->text,setup_text(w,setup_value_id(o,i,page)),true);
        }else{
            pill((Rect){r.x+16,r.y+17,49,49},15,p->panel);
            action_icon(r.x+29,r.y+30,3,drive_setup_ready()?ICON_CHECK:ICON_CLOUD,p->primary);
            setup_copy((Rect){r.x+81,r.y+7,r.w-105,r.h-14},3,p->text,setup_text(w,drive_setup_ready()?2030:drive_view()->pending?2031:2029),false);
        }
    }
    if(page==3){
        const DriveView *d=drive_view();Rect panel={27,213,800,144};setup_outline(panel,p,false,o->solid!=0);
        if(d->pending){
            setup_copy((Rect){47,224,760,45},2,p->text,d->url,true);
            setup_copy((Rect){47,275,760,66},3,p->primary,d->code,true);
        }else if(drive_setup_ready()){
            const DriveProfile *account=drive_profile();
            draw_drive_face(account,53,247,70,p->panel,p->primary);
            setup_copy((Rect){145,228,644,39},1,p->secondary,setup_text(w,2005),false);
            setup_copy((Rect){145,261,644,73},3,p->text,account&&*account->name?account->name:setup_text(w,2030),false);
        }else setup_copy((Rect){50,230,754,109},2,p->secondary,d->auth_error||d->busy?cc_tr(d->status):setup_text(w,2035),true);
    }
    if(page==4){
        const unsigned lang=o->lang==2?1227:o->lang==1?1226:2012;
        unsigned left[]={2002,2015,2016,2017,2018,2025,2026,2027,2028,2005};
        unsigned right[]={lang,themes[o->theme].name,setup_value_id(o,1,1),setup_value_id(o,2,1),setup_value_id(o,3,1),setup_value_id(o,0,2),setup_value_id(o,1,2),setup_value_id(o,2,2),setup_value_id(o,3,2),drive_setup_ready()?2030:2036};
        for(unsigned i=0;i<10;++i){
            int x=27+(int)(i%2)*405,y=114+(int)(i/2)*50;
            setup_outline((Rect){x,y,395,47},p,false,o->solid!=0);
            setup_copy((Rect){x+15,y+2,365,20},1,p->secondary,setup_text(w,left[i]),false);
            setup_copy((Rect){x+15,y+22,365,23},2,p->text,setup_text(w,right[i]),false);
        }
    }
    if(w->error)setup_copy((Rect){30,365,794,32},1,p->text,setup_text(w,w->error==3?2039:w->error==2?2038:2037),false);
    setup_footer(w,p);
}
