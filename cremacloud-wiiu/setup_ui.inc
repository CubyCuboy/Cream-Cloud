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
    if(step==1)return row==0?themes[o->theme].name:row==1?(o->dark?607:605):row==2?(o->solid==MATERIAL_ENAMEL?CC_TX_STYLE_ENAMEL:o->solid==MATERIAL_SOLID?1008:1240):(o->drawer?2022:2021);
    if(!row)return o->private_ips?718:723;
    if(row==1)return o->live?138:348;
    if(row==2)return o->hover==0?348:o->hover==1?2023:2024;
    if(row==3)return o->reduce?138:348;
    if(row==5)return o->quiet_notifications?348:138;
    return o->button_style==CONTROL_WIIU?1217:o->button_style==CONTROL_XBOX?1287:1288;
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
static void setup_outline(Rect r,const Palette *p,bool focus,unsigned material){
    uint32_t surface=material==MATERIAL_AERO?icon_mix(p->surface,p->panel,42):p->surface;
    pill(r,14,focus?p->primary:p->outline);
    int d=focus?3:1;
    pill((Rect){r.x+d,r.y+d,r.w-2*d,r.h-2*d},14-d,surface);
    if(material==MATERIAL_ENAMEL && r.w>30 && r.h>14){
        horizontal(r.x+14,r.y+d+1,r.w-28,icon_mix(surface,p->primary,42));
        horizontal(r.x+14,r.y+r.h-d-2,r.w-28,icon_mix(surface,p->outline,100));
    }
}
/* These two components use exact physical rectangles, so the Settings
   pane and first-run wizard present identical cards without scaling glyphs. */
static void shared_palette_tile(Rect r,const Palette *p,bool selected,bool focused,CcLanguageMode locale){
    card(r,selected?p->primary:p->outline,selected?p->panel:p->surface);
    if(focused)focus_line(r);
    const uint32_t tones[]={p->primary,p->secondary,p->success,p->base};
    for(unsigned j=0;j<4;++j){
        Rect sw={r.x+13+(int)j*33,r.y+10,28,26};
        pill(sw,8,p->outline);
        pill((Rect){sw.x+1,sw.y+1,26,24},7,tones[j]);
    }
    Rect radio={r.x+r.w-32,r.y+12,20,20};pill(radio,10,selected?p->primary:p->outline);
    if(selected)action_icon(radio.x+2,radio.y+2,2,ICON_CHECK,p->surface);
    else pill((Rect){radio.x+2,radio.y+2,16,16},8,p->surface);
    setup_copy((Rect){r.x+13,r.y+37,r.w-26,r.h-40},2,p->text,cc_text_in(p->name,locale),false);
}
static void shared_language_tile(Rect r,const Palette *p,bool focus,bool selected,unsigned row,
                                 CcLanguageMode locale,const char *system,unsigned material){
    const CcLanguageMode choice=row==1?CC_LANG_SPANISH:row==2?CC_LANG_ENGLISH:locale;
    CcTextId title=row==1?CC_TX_ESPANOL_1227:row==2?CC_TX_ENGLISH_1226:CC_TX_SETUP_12;
    setup_outline(r,p,focus,material);
    Rect radio={r.x+18,r.y+(r.h-30)/2,30,30};
    pill(radio,15,selected?p->primary:p->outline);
    if(selected)action_icon(radio.x+7,radio.y+7,2,ICON_CHECK,p->base);
    else pill((Rect){radio.x+3,radio.y+3,24,24},12,p->surface);
    setup_copy((Rect){r.x+63,r.y+3,r.w-88,r.h/2},2,p->text,cc_text_in(title,choice),false);
    setup_copy((Rect){r.x+64,r.y+r.h/2,r.w-89,r.h/2-6},1,p->secondary,
        row?cc_text_in(CC_TX_LANGUAGE_SELECT_HERE,choice):system,false);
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
            draw_pad_button_as(r.x+12,r.y+18,w->step==SETUP_PAGES-1?PAD_A:render_wiimote?PAD_RIGHT:PAD_R,(PadColors){p->panel,p->surface,p->text},render_wiimote?CONTROL_WIIU:(ControllerStyle)w->prefs.button_style);
            setup_copy((Rect){r.x+45,r.y+4,r.w-57,r.h-8},2,p->base,setup_text(w,id),true);
        }else{
            setup_outline(r,p,focus,w->prefs.solid);
            draw_pad_button_as(r.x+9,r.y+18,prev?(render_wiimote?PAD_LEFT:PAD_L):PAD_B,(PadColors){p->surface,p->primary,p->text},render_wiimote?CONTROL_WIIU:(ControllerStyle)w->prefs.button_style);
            setup_copy((Rect){r.x+40,r.y+4,r.w-49,r.h-8},2,p->text,setup_text(w,id),true);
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
    const unsigned saved_material=solid_style;solid_style=o->solid;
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
        if(!page){
            shared_language_tile(r,p,focus,selected,i,(CcLanguageMode)o->lang,setup_text(w,2013),o->solid);
        }else if(page==1 && i<7){
            shared_palette_tile(r,appearance_palette(i,o->dark!=0),o->theme==i,focus,(CcLanguageMode)o->lang);
        }else if(page==1){
            setup_outline(r,p,focus,o->solid);
            unsigned row=i-6;
            action_icon(r.x+12,r.y+11,2,row==1?(o->dark?ICON_MOON:ICON_SUN):row==2?ICON_PALETTE:ICON_GEAR,p->primary);
            setup_copy((Rect){r.x+37,r.y+4,r.w-48,24},1,p->secondary,setup_text(w,2015+row),false);
            setup_copy((Rect){r.x+12,r.y+28,r.w-24,31},2,p->text,setup_text(w,setup_value_id(o,row,1)),false);
        }else if(page==2){
            setup_outline(r,p,focus,o->solid);
            int side=266;
            setup_copy((Rect){r.x+20,r.y+3,r.w-side-48,r.h-6},2,p->text,setup_text(w,i==4?CC_TX_SETUP_BUTTON_SCHEME:i==5?CC_TX_HIGHLIGHT_ALERTS_0891:2025+i),false);
            Rect val={r.x+r.w-side-14,r.y+5,side,r.h-10};
            pill(val,13,icon_mix(p->surface,p->primary,30));
            setup_copy((Rect){val.x+9,val.y+2,val.w-18,val.h-4},2,p->text,setup_text(w,setup_value_id(o,i,page)),true);
        }else{
            setup_outline(r,p,focus,o->solid);
            pill((Rect){r.x+16,r.y+17,49,49},15,p->panel);
            action_icon(r.x+29,r.y+30,3,drive_setup_ready()?ICON_CHECK:ICON_CLOUD,p->primary);
            setup_copy((Rect){r.x+81,r.y+7,r.w-105,r.h-14},3,p->text,setup_text(w,drive_setup_ready()?2030:drive_view()->pending?2031:2029),false);
        }
    }
    if(page==3){
        const DriveView *d=drive_view();Rect panel={27,213,800,144};setup_outline(panel,p,false,o->solid);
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
        unsigned heads[]={2002,2003,2004,2005};
        const Icon review_icons[]={ICON_LANGUAGE,ICON_PALETTE,ICON_GAMEPAD,ICON_CLOUD};
        for(unsigned i=0;i<4;++i){
            Rect r={27+(int)(i%2)*405,114+(int)(i/2)*127,395,120};
            setup_outline(r,p,false,o->solid);
            pill((Rect){r.x+12,r.y+9,35,35},11,p->panel);
            action_icon(r.x+18,r.y+15,3,review_icons[i],p->primary);
            setup_copy((Rect){r.x+57,r.y+6,r.w-69,37},2,p->text,setup_text(w,heads[i]),false);
            if(i==0){
                setup_copy((Rect){r.x+16,r.y+50,r.w-32,48},2,p->secondary,setup_text(w,lang),false);
            }else if(i==1){
                const Palette *theme=appearance_palette(o->theme,o->dark!=0);
                const uint32_t colors[]={theme->primary,theme->secondary,theme->success,theme->base};
                for(unsigned j=0;j<4;++j)pill((Rect){r.x+16+(int)j*29,r.y+48,24,18},5,colors[j]);
                setup_copy((Rect){r.x+137,r.y+43,r.w-151,28},1,p->text,setup_text(w,theme->name),false);
                char caption[160];snprintf(caption,sizeof(caption),"%s / %s",setup_text(w,setup_value_id(o,1,1)),setup_text(w,setup_value_id(o,2,1)));
                setup_copy((Rect){r.x+16,r.y+70,r.w-32,21},1,p->secondary,caption,false);
                setup_copy((Rect){r.x+16,r.y+94,r.w-32,21},1,p->secondary,setup_text(w,setup_value_id(o,3,1)),false);
            }else if(i==2){
                char line[150];
                snprintf(line,sizeof(line),"IP: %s | %s: %s",setup_text(w,setup_value_id(o,0,2)),setup_text(w,2026),setup_text(w,setup_value_id(o,1,2)));
                setup_copy((Rect){r.x+16,r.y+45,r.w-32,22},1,p->secondary,line,false);
                snprintf(line,sizeof(line),"%s / %s",setup_text(w,setup_value_id(o,2,2)),setup_text(w,setup_value_id(o,4,2)));
                setup_copy((Rect){r.x+16,r.y+69,r.w-32,22},1,p->secondary,line,false);
                snprintf(line,sizeof(line),"%s: %s / %s: %s",setup_text(w,CC_TX_REDUCE_MOTION_0866),setup_text(w,setup_value_id(o,3,2)),setup_text(w,CC_TX_HIGHLIGHT_ALERTS_0891),setup_text(w,setup_value_id(o,5,2)));
                setup_copy((Rect){r.x+16,r.y+91,r.w-32,28},1,p->secondary,line,false);
            }else{
                setup_copy((Rect){r.x+16,r.y+49,r.w-32,49},2,p->secondary,setup_text(w,drive_setup_ready()?2030:2036),false);
            }
        }
    }
    if(w->error)setup_copy((Rect){30,365,794,32},1,p->text,setup_text(w,w->error==3?2039:w->error==2?2038:2037),false);
    setup_footer(w,p);
    solid_style=saved_material;
}
