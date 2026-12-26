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
    if(step==SETUP_APPEARANCE)return row==0?themes[appearance_effective_theme(o->solid,o->theme,o->music_theme)].name:row==1?(appearance_effective_dark(o->solid,o->dark!=0)?607:605):row==2?appearance_material_name(o->solid):(o->drawer?2022:2021);
    if(step==SETUP_PRIVACY)return row==0?(o->private_ips?718:723):row==1?(o->live?138:348):(o->quiet_notifications?348:138);
    return o->button_style==CONTROL_WIIU?1217:o->button_style==CONTROL_XBOX?1287:1288;
}
static const unsigned setup_titles[]={2002,2003,CC_TX_SETUP_PRIVACY_TITLE,CC_TX_SETUP_CONTROL_TITLE,2005,CC_TX_SETUP_LAN_TITLE,CC_TX_SETUP_NOTIFICATIONS_TITLE,2006};
static const unsigned setup_subtitles[]={2007,2008,CC_TX_SETUP_PRIVACY_HINT,CC_TX_SETUP_CONTROL_HINT,2010,CC_TX_SETUP_LAN_HINT,CC_TX_SETUP_NOTIFICATIONS_HINT,CC_TX_SETUP_REVIEW_JUMP};
static bool setup_control_visible(Rect r){return r.y+r.h>111&&r.y<391;}
static bool setup_control_interior(Rect r){return setup_control_visible(r);}
static bool setup_has_scroll(const SetupWizard *w){return w->step==SETUP_CONTROLS||w->step==SETUP_APPEARANCE;}
static void setup_presented_scroll(SetupWizard *w){
    if(sc_owner==SC_SETUP&&sc_key==(int)w->step){
        const int pos=sc_output_px;
        if(w->step==SETUP_CONTROLS)w->control_scroll=pos;
        else if(w->step==SETUP_APPEARANCE)w->appearance_scroll=pos;
    }
}
static int setup_hit(const UiView *v,int x,int y){
    SetupWizard copy=v->setup;setup_presented_scroll(&copy);const SetupWizard *w=&copy;
    if(w->step>=SETUP_PAGES)return UI_NONE;
    if(ui_scroll_handle_at(v,x,y))return UI_NONE;
    for(unsigned i=0;i<setup_items(w);++i){
        if(w->step==SETUP_APPEARANCE&&!setup_appearance_enabled(w,i))continue;
        Rect r=setup_box(w,i);
        if(setup_has_scroll(w)&&i<setup_rows(w->step)&&
           (!setup_control_visible(r)||x<27||x>=807||y<111||y>=391))continue;
        if(contains(r,x,y))return (int)i;
    }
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
    int height=cloud_font_height(size),need=(height+2)*t->count-2;
    if(need>r.h && size>1){setup_copy(r,size-1,color,value,center);return;}
    int top=r.y+(r.h-need)/2;if(top<r.y)top=r.y;
    const unsigned clip=cc_content_begin(&content_clip,(CcContentMask){r,0,false});
    for(int j=0;j<t->count && top+j*(height+2)+height<=r.y+r.h;++j)cloud_top_label(r.x+(center?(r.w-t->px[j])/2:0),top+j*(height+2),r.w,size,color,t->line[j]);
    cc_content_end(&content_clip,clip);
}
static void setup_outline(Rect r,const Palette *p,bool focus,unsigned material){
    const bool dark=(p->base>>24)<128;
    const uint32_t edge=focus?p->primary:p->outline;
    surface_shadow_material(r,material,background,dark_mode);
    material_face(r,edge,p->surface,p->panel,material,dark,false,focus);
}
/* These two components use exact physical rectangles, so the Settings
   pane and first-run wizard present identical cards without scaling glyphs. */
static void settings_panel_choice(Rect,const Palette*,bool,bool,bool);
static void settings_panel_tile(Rect,const Palette*,bool,Icon,const char*,const char*);
static void settings_panel_tile_contents(Rect,const Palette*,Icon,const char*,const char*);
static void shared_palette_tile(Rect r,const Palette *p,bool selected,bool focused,CcLanguageMode locale){
    settings_panel_choice(r,p,focused,selected,true);
    const unsigned scope=material_content_begin(r,solid_style,true,focused||selected,2);
    const uint32_t tones[]={p->primary,p->secondary,p->success,p->base};
    for(unsigned j=0;j<4;++j){
        Rect sw={r.x+13+(int)j*33,r.y+10,28,26};
        pill(sw,8,p->outline);
        pill((Rect){sw.x+1,sw.y+1,26,24},7,tones[j]);
    }
    Rect radio={r.x+r.w-32,r.y+12,20,20};pill(radio,10,selected?p->primary:p->outline);
    if(selected)action_icon(radio.x+2,radio.y+2,2,ICON_CHECK,p->surface);
    else pill((Rect){radio.x+2,radio.y+2,16,16},8,p->surface);
    setup_copy((Rect){r.x+13,r.y+37,r.w-26,r.h-43},2,p->text,cc_text_in(p->name,locale),false);
    material_content_end(scope);
}
static const CcTextId wallpaper_names[WALLPAPER_COUNT]={
    CC_TX_BANK_ORIGINAL,CC_TX_WALLPAPER_BEANS,CC_TX_GRID_0330,CC_TX_WALLPAPER_PAPER,
    CC_TX_WALLPAPER_STARS,CC_TX_WALLPAPER_DECO,CC_TX_WALLPAPER_MOUNTAINS,
    CC_TX_WALLPAPER_BUBBLES,CC_TX_WALLPAPER_CONTOURS,CC_TX_WALLPAPER_CUPS,CC_TX_WALLPAPER_LEAVES,CC_TX_WALLPAPER_FOLDED_PAPER
};
static void shared_wallpaper_tile(Rect r,const Palette *p,unsigned material,unsigned id,bool selected,bool focus,CcLanguageMode locale){
    settings_panel_choice(r,p,focus,selected,true);
    const unsigned scope=material_content_begin(r,material,true,focus||selected,2);
    Rect sample={r.x+(r.w-WALL_THUMB_W)/2,r.y+9,WALL_THUMB_W,WALL_THUMB_H};
    pill((Rect){sample.x-1,sample.y-1,sample.w+2,sample.h+2},4,p->outline);
    draw_wallpaper_sample(sample,p,material,id);
    if(selected){
        Rect badge={sample.x+sample.w-23,sample.y+4,19,19};
        pill(badge,9,p->primary);action_icon(badge.x+2,badge.y+2,2,ICON_CHECK,p->surface);
    }
    /* Body font is taller than the former 20 px lane. Give the title an
       actual full-height region in both locales, centered below the preview. */
    setup_copy((Rect){r.x+10,r.y+94,r.w-20,r.h-102},1,p->text,cc_text_in(wallpaper_names[id],locale),true);
    material_content_end(scope);
}
static const CcTextId pattern_names[PANEL_PATTERN_COUNT]={
    CC_TX_PANEL_PATTERN_NONE,CC_TX_PANEL_PATTERN_BEANS,CC_TX_PANEL_PATTERN_WAVES,
    CC_TX_PANEL_PATTERN_DOTS,CC_TX_PANEL_PATTERN_CIRCUIT,CC_TX_PANEL_PATTERN_SCANLINES,
    CC_TX_PANEL_PATTERN_HERRINGBONE,CC_TX_PANEL_PATTERN_MEANDER,CC_TX_PANEL_PATTERN_LINEN,
    CC_TX_PANEL_PATTERN_ROSETTES,CC_TX_PANEL_PATTERN_FEATHERS
};
static void shared_pattern_tile(Rect r,const Palette *p,unsigned material,unsigned id,bool selected,bool focus,CcLanguageMode locale)
{
    settings_panel_choice(r,p,focus,selected,true);
    const unsigned scope=material_content_begin(r,material,true,focus||selected,2);
    /* Preview magnifies the bottom of a real surface for readability, using
       the actual same footer renderer. Pattern pixels stay below its label. */
    Rect sample={r.x+(r.w-152)/2,r.y+10,152,78};
    material_face(sample,p->outline,p->surface,p->panel,material,(p->base>>24)<128,false,false);
    /* Match a larger panel's 16% footer cropped by the 78px swatch. */
    const int extension=id>=PANEL_PATTERN_HERRINGBONE?100:30;
    Rect old=sc_clip,virtual_panel={sample.x,sample.y-extension,sample.w,sample.h+extension};
    int left=old.x>sample.x?old.x:sample.x,right=old.x+old.w<sample.x+sample.w?old.x+old.w:sample.x+sample.w;
    int top=old.y>sample.y+2?old.y:sample.y+2,bot=old.y+old.h<sample.y+sample.h-2?old.y+old.h:sample.y+sample.h-2;
    if(right>left&&bot>top){sc_clip=(Rect){left,top,right-left,bot-top};material_footer_pattern(virtual_panel,id,p->primary);sc_clip=old;}
    /* A couple of quiet dummy lines show that content remains readable. */
    horizontal(sample.x+15,sample.y+20,sample.w-55,p->secondary);
    horizontal(sample.x+15,sample.y+31,sample.w-74,p->outline);
    if(selected){Rect badge={sample.x+sample.w-23,sample.y+4,19,19};
        pill(badge,9,p->primary);action_icon(badge.x+2,badge.y+2,2,ICON_CHECK,p->surface);}
    setup_copy((Rect){r.x+10,r.y+94,r.w-20,r.h-102},1,p->text,cc_text_in(pattern_names[id],locale),true);
    material_content_end(scope);
}

/* Blur only the small visible thumbnail, using an immutable snapshot before
 * writing it back. The package never activates this underlying appearance:
 * the user can see their choices through frosted glass without a hit target. */
static void shared_lock_frost(Rect sample){
    if(sample.w!=WALL_THUMB_W||sample.h!=WALL_THUMB_H)return;
    static uint32_t src[WALL_THUMB_W*WALL_THUMB_H],blur[WALL_THUMB_W*WALL_THUMB_H];
    const int l=sample.x>sc_clip.x?sample.x:sc_clip.x,t=sample.y>sc_clip.y?sample.y:sc_clip.y;
    const int r=sample.x+sample.w<sc_clip.x+sc_clip.w?sample.x+sample.w:sc_clip.x+sc_clip.w;
    const int b=sample.y+sample.h<sc_clip.y+sc_clip.h?sample.y+sample.h:sc_clip.y+sc_clip.h;
    if(l>=r||t>=b||l<0||t<0||r>WIDTH||b>HEIGHT)return;
    for(int y=0;y<sample.h;y++)for(int x=0;x<sample.w;x++){
        int sx=sample.x+x,sy=sample.y+y;
        if(sx<l)sx=l;if(sx>=r)sx=r-1;if(sy<t)sy=t;if(sy>=b)sy=b-1;
        if(capture){const uint8_t *q=capture+(HEIGHT-1-sy)*CAPTURE_STRIDE+sx*3;src[y*sample.w+x]=(uint32_t)q[2]<<24|(uint32_t)q[1]<<16|(uint32_t)q[0]<<8|255;}
        else src[y*sample.w+x]=canvas[sy*WIDTH+sx];
    }
    for(int y=0;y<sample.h;y++)for(int x=0;x<sample.w;x++){
        unsigned red=0,green=0,blue=0;
        for(int dy=-6;dy<=6;dy+=6)for(int dx=-6;dx<=6;dx+=6){
            int sx=x+dx,sy=y+dy;if(sx<0)sx=0;if(sx>=sample.w)sx=sample.w-1;if(sy<0)sy=0;if(sy>=sample.h)sy=sample.h-1;
            const uint32_t c=src[sy*sample.w+sx];red+=c>>24;green+=(c>>16)&255;blue+=(c>>8)&255;
        }
        blur[y*sample.w+x]=icon_mix((red/9)<<24|(green/9)<<16|(blue/9)<<8|255,0x101820ff,180);
    }
    wallpaper_blit(sample,blur);
}
static void shared_lock_mark(Rect r,uint32_t tone,uint32_t base){
    const int x=r.x+(r.w-18)/2,y=r.y+(r.h-20)/2;
    pill((Rect){x+3,y,12,15},6,tone);pill((Rect){x+5,y+2,8,11},4,base);
    pill((Rect){x,y+8,18,13},3,tone);pill((Rect){x+8,y+11,3,7},1,base);
}
static void shared_locked_tile(Rect r,const Palette *p,const Palette *underlying,unsigned id,bool pattern,CcLanguageMode locale){
    settings_panel_row(r,p,false,false);
    const unsigned scope=material_content_begin(r,solid_style,false,false,1);
    const Rect sample={r.x+(r.w-WALL_THUMB_W)/2,r.y+9,WALL_THUMB_W,WALL_THUMB_H};
    pill((Rect){sample.x-1,sample.y-1,sample.w+2,sample.h+2},5,p->outline);
    if(pattern){
        material_face(sample,underlying->outline,underlying->surface,underlying->panel,MATERIAL_SOLID,false,false,false);
        Rect old=sc_clip,virtual_panel={sample.x,sample.y-80,sample.w,sample.h+80};
        const int l=old.x>sample.x?old.x:sample.x,rr=old.x+old.w<sample.x+sample.w?old.x+old.w:sample.x+sample.w;
        const int t=old.y>sample.y?old.y:sample.y,b=old.y+old.h<sample.y+sample.h?old.y+old.h:sample.y+sample.h;
        if(rr>l&&b>t){unsigned saved=solid_style;solid_style=MATERIAL_SOLID;sc_clip=(Rect){l,t,rr-l,b-t};material_footer_pattern(virtual_panel,id,underlying->primary);sc_clip=old;solid_style=saved;}
        pill((Rect){sample.x+13,sample.y+16,sample.w-36,6},3,underlying->secondary);
        pill((Rect){sample.x+13,sample.y+29,sample.w-55,5},2,underlying->outline);
    }else draw_wallpaper_sample(sample,underlying,MATERIAL_SOLID,id);
    shared_lock_frost(sample);
    Rect badge={sample.x+(sample.w-36)/2,sample.y+(sample.h-36)/2,36,36};
    pill(badge,18,0x101820ff);shared_lock_mark(badge,0xf5f8faff,0x101820ff);
    /* Remembered selections are not the effective decoration while locked.
       Every incompatible choice therefore explicitly reads Disabled. */
    Rect off={sample.x+5,sample.y+3,sample.w-10,22};
    pill(off,10,0x101820ff);
    setup_copy(off,1,0xf5f8faff,cc_text_in(CC_TX_DISABLED_0348,locale),true);
    setup_copy((Rect){r.x+7,r.y+88,r.w-14,24},1,p->text,cc_text_in(pattern?pattern_names[id]:wallpaper_names[id],locale),true);
    setup_copy((Rect){r.x+7,r.y+112,r.w-14,r.h-114},1,p->secondary,cc_text_in(CC_TX_MC_LOCKED,locale),true);
    material_content_end(scope);
}

/* The package's own decoration has a genuine, selected, unobscured card.
 * It occupies a separate authored row; ordinary controls below stay locked
 * and their stored choices are untouched. Music swatches stamp the same
 * compositor markers as real surfaces, never a fabricated waveform. */
static void shared_package_decoration(Rect r,const Palette *p,PackageDecoration decoration,CcLanguageMode locale){
    if(decoration==PACKAGE_DECOR_EXTERNAL)return;
    settings_panel_choice(r,p,false,true,true);
    const unsigned scope=material_content_begin(r,solid_style,true,true,1);
    const Rect sample={r.x+9,r.y+8,170,r.h-16};
    if(decoration==PACKAGE_DECOR_PRINT_FOOT){
        material_face(sample,p->outline,p->surface,p->panel,MATERIAL_SERIGRAFIA,dark_mode,false,false);
        material_header_band((Rect){sample.x+9,sample.y+9,sample.w-18,28},p,p->surface,MATERIAL_SERIGRAFIA);
        pill((Rect){sample.x+15,sample.y+45,sample.w-57,4},2,p->secondary);
        pill((Rect){sample.x+15,sample.y+56,sample.w-85,3},1,p->outline);
    }else if(decoration==PACKAGE_DECOR_MUSIC_WALL){
        pill(sample,12,p->outline);
        pill((Rect){sample.x+2,sample.y+2,sample.w-4,sample.h-4},10,capture?CC_MUSIC_BLACK:CC_MUSIC_BG_MARK);
        /* The quiet or muted state is pure black; the symbol identifies the
           active visualizer even without any audio energy to display. */
        action_icon(sample.x+13,sample.y+12,3,ICON_SPEAKER,p->primary);
    }else{
        material_face(sample,p->outline,p->surface,p->panel,MATERIAL_MUSICA,true,false,false);
        music_stamp_footer(sample);
        pill((Rect){sample.x+14,sample.y+17,sample.w-43,4},2,p->secondary);
        pill((Rect){sample.x+14,sample.y+28,sample.w-69,3},1,p->outline);
    }
    const CcTextId title=decoration==PACKAGE_DECOR_PRINT_FOOT?CC_TX_PACKAGE_PRINT_DECOR:
        decoration==PACKAGE_DECOR_MUSIC_WALL?CC_TX_PACKAGE_MUSIC_WALL:CC_TX_PACKAGE_MUSIC_FOOT;
    const int tx=sample.x+sample.w+12,tw=r.x+r.w-tx-14;
    setup_copy((Rect){tx,r.y+9,tw-117,35},2,p->text,cc_text_in(title,locale),false);
    setup_copy((Rect){tx,r.y+49,tw,52},1,p->secondary,cc_text_in(CC_TX_PACKAGE_OWN_DECOR_HINT,locale),false);
    Rect enabled={r.x+r.w-119,r.y+10,106,31};
    pill(enabled,9,p->success);pill((Rect){enabled.x+1,enabled.y+1,enabled.w-2,enabled.h-2},8,p->surface);
    action_icon(enabled.x+7,enabled.y+7,2,ICON_CHECK,p->success);
    setup_copy((Rect){enabled.x+26,enabled.y+2,enabled.w-29,enabled.h-4},1,p->success,cc_text_in(CC_TX_ENABLED_0138,locale),true);
    material_content_end(scope);
}
static void shared_language_tile(Rect r,const Palette *p,bool focus,bool selected,unsigned row,
                                 CcLanguageMode locale,const char *system,unsigned material,bool flat){
    const CcLanguageMode choice=row==1?CC_LANG_SPANISH:row==2?CC_LANG_ENGLISH:locale;
    CcTextId title=row==1?CC_TX_ESPANOL_1227:row==2?CC_TX_ENGLISH_1226:CC_TX_SETUP_12;
    if(flat)settings_panel_row(r,p,focus,row<2);
    else setup_outline(r,p,focus,material);
    const unsigned scope=material_content_begin(r,material,false,focus,1);
    Rect radio={r.x+18,r.y+(r.h-30)/2,30,30};
    pill(radio,15,selected?p->primary:p->outline);
    if(selected)action_icon(radio.x+7,radio.y+7,2,ICON_CHECK,p->base);
    else pill((Rect){radio.x+3,radio.y+3,24,24},12,p->surface);
    setup_copy((Rect){r.x+63,r.y+3,r.w-88,r.h/2},2,p->text,cc_text_in(title,choice),false);
    setup_copy((Rect){r.x+64,r.y+r.h/2,r.w-89,r.h/2-6},1,p->secondary,
        row?cc_text_in(CC_TX_LANGUAGE_SELECT_HERE,choice):system,false);
    material_content_end(scope);
}
/* Common, translated settings cards. Both the setup and live screens call
   these functions with their respective staged/live values, not globals. */
static void shared_setting_tile_tail(Rect r,const Palette *p,bool focus,Icon icon,const char *title,const char *value,unsigned material,int tail){
    setup_outline(r,p,focus,material);
    const unsigned scope=material_content_begin(r,material,false,focus,1);
    const int icon_side=r.w<285?30:38;
    pill((Rect){r.x+10,r.y+(r.h-icon_side)/2,icon_side,icon_side},10,p->panel);
    action_icon(r.x+10+(icon_side-18)/2,r.y+(r.h-18)/2,2,icon,p->primary);
    const int x=r.x+icon_side+21,w=r.w-icon_side-33-tail;
    setup_copy((Rect){x,r.y+4,w,r.h/2-3},r.w<285?1:2,p->text,title,false);
    setup_copy((Rect){x,r.y+r.h/2,w,r.h/2-4},1,p->secondary,value,false);
    material_content_end(scope);
}
static void shared_setting_tile(Rect r,const Palette *p,bool focus,Icon icon,const char *title,const char *value,unsigned material){
    shared_setting_tile_tail(r,p,focus,icon,title,value,material,0);
}
static const CcTextId decor_labels[]={CC_TX_NORMAL_1234,CC_TX_DECOR_SOFT,CC_TX_DECOR_STRONG,CC_TX_DISABLED_0348};
static void shared_decor_intensity(Rect r,const Palette *p,bool focus,bool pattern,unsigned intensity,CcLanguageMode locale){
    if(intensity>=DECOR_INTENSITY_COUNT)intensity=DECOR_NORMAL;
    settings_panel_row(r,p,focus,true);
    const unsigned scope=material_content_begin(r,solid_style,true,focus,1);
    action_icon(r.x+13,r.y+(r.h-24)/2,3,ICON_PALETTE,p->primary);
    setup_copy((Rect){r.x+48,r.y+3,r.w-220,r.h-6},2,p->text,
        cc_text_in(pattern?CC_TX_DECOR_PATTERN_INTENSITY:CC_TX_DECOR_WALLPAPER_INTENSITY,locale),false);
    setup_copy((Rect){r.x+r.w-160,r.y+4,104,r.h-8},1,p->secondary,cc_text_in(decor_labels[intensity],locale),true);
    const unsigned count=intensity==DECOR_OFF?0:intensity==DECOR_SOFT?1:intensity==DECOR_STRONG?3:2;
    draw_value_steps((Rect){r.x+r.w-50,r.y+r.h/2-2,39,6},p,solid_style,count,3);
    material_content_end(scope);
}
static CcTextId shared_package_info(unsigned material){
    return material==MATERIAL_LIQUID_GLASS?CC_TX_GLASS_STYLE_NOTE:material==MATERIAL_MUSICA?CC_TX_PACKAGE_MUSIC_NOTE:material==MATERIAL_SERIGRAFIA?CC_TX_PACKAGE_SERIGRAFIA_NOTE:CC_TX_PACKAGE_STYLE_NOTE;
}
static void shared_package_note(Rect r,const Palette *p,CcTextId text,CcLanguageMode locale,bool locked){
    settings_panel_row(r,p,false,true);
    const unsigned scope=material_content_begin(r,solid_style,true,false,1);
    if(locked)shared_lock_mark((Rect){r.x+10,r.y+(r.h-30)/2,30,30},p->text,p->panel);else action_icon(r.x+12,r.y+(r.h-24)/2,3,ICON_INFO,p->primary);
    setup_copy((Rect){r.x+50,r.y+4,r.w-64,r.h-8},1,p->text,cc_text_in(text,locale),false);
    material_content_end(scope);
}
static void shared_appearance_choice(Rect r,const Palette *p,bool focus,unsigned field,const SetupOptions *o,CcLanguageMode locale){
    const Icon icons[]={ICON_SUN,ICON_PALETTE,ICON_GEAR};
    const CcTextId labels[]={CC_TX_SETUP_16,CC_TX_SETUP_17,CC_TX_SETUP_18};
    const Icon icon=field==0&&o->dark?ICON_MOON:icons[field];
    const char *title=cc_text_in(labels[field],locale),*value=cc_text_in((CcTextId)setup_value_id(o,field+1,SETUP_APPEARANCE),locale);
    if(field==0&&appearance_music(o->solid)){shared_package_note(r,p,CC_TX_PACKAGE_DARK_LOCKED,locale,true);return;}
    if(field<2){ /* true color/material choice sample, not a raised preference card */
        settings_panel_choice(r,p,focus,false,true);
        settings_panel_tile_contents(r,p,icon,title,value);
        if(field==1&&o->solid==MATERIAL_SERIGRAFIA&&r.w>=300){
            /* The long fifth material picker is a real spot-ink swatch; the
             * setup page uses the same choice, with no text truncation. */
            const Rect sw={r.x+r.w-126,r.y+10,83,r.h-20};
            const unsigned scope=material_content_begin(r,solid_style,true,focus,1);
            pill(sw,7,p->panel);
            serigraphy_screen((Rect){sw.x+3,sw.y+3,sw.w-6,sw.h-6},p->secondary,120u,false);
            pill((Rect){sw.x+42,sw.y+7,30,sw.h-14},4,p->primary);
            material_content_end(scope);
        }
    }else settings_panel_tile(r,p,focus,icon,title,value);
}
static void shared_appearance_display(Rect r,const Palette *p,bool focus,unsigned field,const SetupOptions *o,CcLanguageMode locale){
    const CcTextId captions[]={CC_TX_STYLE_TV_OUTPUT,CC_TX_SAVED_GAMES_LAYOUT_1081,CC_TX_STYLE_SYSTEM_TIME};
    const CcTextId clocks[]={CC_TX_CLOCK_24_HOUR_0876,CC_TX_CLOCK_12_HOUR_0875,CC_TX_CLOCK_HIDDEN_0877};
    const unsigned heights[]={480,720,1080};char video[64];
    snprintf(video,sizeof video,cc_text_in(CC_TX_RESOLUTION_UP_0892,locale),heights[o->tv]);
    const char *values[]={video,cc_text_in(o->grid?CC_TX_GRID_0330:CC_TX_CAROUSEL_0276,locale),cc_text_in(clocks[o->clock],locale)};
    settings_panel_tile(r,p,focus,field==0?ICON_DESKTOP:field==1?ICON_SAVE:o->clock==2?ICON_EYE_OFF:ICON_MOTION,cc_text_in(captions[field],locale),values[field]);
}
/* Binary preferences are switches, not cycling value cards. Position, color and
   a readable state label communicate the state even without motion or color. */
/* A settings document has one raised outer surface. Its internal rows are
   separated by quiet rules, with a flat focus tint and narrow accent marker.
   Choices and transport buttons remain clearly actionable, never raised cards. */
static void settings_panel_row(Rect r,const Palette *p,bool focus,bool separator){
    if(focus){
        if(solid_style==MATERIAL_ENAMEL)retro_fill(r,material_radius(r,solid_style,true),icon_mix(p->surface,p->panel,160));
        else pill(r,material_radius(r,solid_style,true),icon_mix(p->surface,p->panel,160));
        pill((Rect){r.x+5,r.y+7,3,r.h-14},1,p->primary);
    }
    if(separator)horizontal(r.x+12,r.y+r.h-1,r.w-24,icon_mix(p->surface,p->outline,174));
}
static void settings_panel_choice(Rect r,const Palette *p,bool focus,bool selected,bool available){
    if(!available){pill(r,material_radius(r,solid_style,true),icon_mix(p->surface,p->panel,64));return;}
    const bool marked=focus||selected;
    material_control(r,marked?p->primary:p->outline,marked?p->panel:p->surface,p->panel,solid_style,(p->base>>24)<128,marked);
}
static void settings_panel_tile_contents(Rect r,const Palette *p,Icon icon,const char *title,const char *value){
    const unsigned scope=material_content_begin(r,solid_style,true,false,1);
    const int side=34;
    pill((Rect){r.x+12,r.y+(r.h-side)/2,side,side},9,p->panel);
    action_icon(r.x+20,r.y+(r.h-18)/2,2,icon,p->primary);
    setup_copy((Rect){r.x+55,r.y+4,r.w-71,r.h/2-3},2,p->text,title,false);
    setup_copy((Rect){r.x+55,r.y+r.h/2,r.w-71,r.h/2-4},1,p->secondary,value,false);
    material_content_end(scope);
}
static void settings_panel_tile(Rect r,const Palette *p,bool focus,Icon icon,const char *title,const char *value){
    settings_panel_row(r,p,focus,true);
    settings_panel_tile_contents(r,p,icon,title,value);
}
static void setting_switch_keyed(Rect r,const Palette *p,bool on,bool allowed,unsigned key){
    CcSwitchPose pose=cc_switch_rest(on);
    if(!capture&&key<CC_SWITCH_COUNT)
        pose=cc_switch_update(&switch_motion[key],on,switch_reduced||!allowed,OSTicksToMilliseconds(OSGetSystemTime()));
    const unsigned mix=(unsigned)pose.progress*255u/CC_SWITCH_ONE;
    uint32_t edge=allowed?icon_mix(p->outline,p->text,mix/2):p->outline;
    const int radius=solid_style==MATERIAL_ENAMEL?6:r.h/2;
#ifdef CC_NATIVE_SWITCH_PATCH
    if(!switch_patch_painting)
#endif
    if(allowed)surface_shadow_profile(r,radius,false,(p->base>>24)<128,solid_style);
#ifdef CC_NATIVE_SWITCH_PATCH
    if(!capture&&!switch_patch_painting&&key<CC_SWITCH_COUNT)switch_patch_record(r,key,p,on,allowed);
#endif
    Rect inside={r.x+2,r.y+2,r.w-4,r.h-4};
    const uint32_t track=allowed?icon_mix(p->panel,p->primary,mix):p->panel;
    if(solid_style==MATERIAL_ENAMEL){retro_fill(r,radius,edge);retro_fill(inside,4,track);}
    else{pill(r,radius,edge);pill(inside,(r.h-4)/2,track);}
    int knob=r.h-8,span=r.w-knob-8;
    /* Independent start/end edges stretch visibly and catch up. The shell
       stays fixed in all styles; color follows the same elapsed motion. */
    const int left=cc_switch_edge_travel(pose.left,span),right=cc_switch_edge_travel(pose.right,span);
    int w=knob+right-left,h=knob;
    Rect thumb={r.x+4+left,r.y+(r.h-h)/2,w,h};
    const uint32_t tone=allowed?icon_mix(p->text,p->base,mix):p->secondary;
    if(solid_style==MATERIAL_ENAMEL)retro_fill(thumb,3,tone);
    else pill(thumb,w<h?w/2:h/2,tone);
#ifdef CC_NATIVE_SWITCH_PATCH
    if(!capture&&!switch_patch_painting&&key<CC_SWITCH_COUNT)switch_patch_front(key);
#endif
}
/* Debug has one switch; its established four-argument entry point stays
 * available while multi-row documents use stable independent keys. */
static void setting_switch(Rect r,const Palette *p,bool on,bool allowed){
    setting_switch_keyed(r,p,on,allowed,0);
}
static void shared_control_tile(Rect r,const Palette *p,bool focus,unsigned option,InputPrefs input,bool reduced,bool allowed,CcLanguageMode locale,unsigned material){
    (void)material;
    if(option<CONTROL_STYLE_COUNT){
        const CcTextId names[]={CC_TX_WII_U_1217,CC_TX_XBOX_1287,CC_TX_PS4_1288};
        const bool active=input.style==(ControllerStyle)option;
        settings_panel_choice(r,p,focus,active,true);
        const unsigned scope=material_content_begin(r,solid_style,true,focus||active,1);
        if(active){pill((Rect){r.x+3,r.y+8,4,r.h-16},2,p->primary);}
        draw_controller_art((Rect){r.x+12,r.y+5,35,26},cc_controller_depiction(CC_PAD_PRO,(ControllerStyle)option,false),p->primary);
        setup_copy((Rect){r.x+52,r.y+4,r.w-85,27},2,p->text,cc_text_in(names[option],locale),false);
        if(active)action_icon(r.x+r.w-27,r.y+9,2,ICON_CHECK,p->success);
        const PadColors colors={p->panel,p->primary,p->text};
        int step=(r.w-38)/5;
        draw_pad_preview_as(r.x+12,r.y+35,PAD_DOWN,colors,(ControllerStyle)option);
        for(unsigned f=0;f<4;f++)draw_pad_preview_as(r.x+12+(int)(f+1)*step,r.y+35,(PadButton)(PAD_A+f),colors,(ControllerStyle)option);
        material_content_end(scope);return;
    }
    if(option==CONTROL_TOUCH_OPTION||option==CONTROL_REDUCE_MOTION){
        const bool touch=option==CONTROL_TOUCH_OPTION,on=touch?input.touch_enabled:reduced,available=!touch||allowed;
        const CcTextId title=touch?CC_TX_GAMEPAD_TOUCHSCREEN_0741:CC_TX_REDUCED_MOTION_0614;
        const CcTextId details=!available?CC_TX_GAMEPAD_ONLY_0985:touch?CC_TX_TOUCH_ACCESS_DETAIL:CC_TX_MOTION_ACCESS_DETAIL;
        settings_panel_row(r,p,focus&&available,touch);
        const unsigned scope=material_content_begin(r,solid_style,true,focus&&available,1);
        pill((Rect){r.x+12,r.y+12,34,34},9,p->panel);
        action_icon(r.x+20,r.y+20,2,touch?ICON_STYLUS:ICON_MOTION,p->primary);
        setup_copy((Rect){r.x+59,r.y+4,r.w-274,25},2,p->text,cc_text_in(title,locale),false);
        setup_copy((Rect){r.x+59,r.y+28,r.w-274,25},1,p->secondary,cc_text_in(details,locale),false);
        setup_copy((Rect){r.x+r.w-208,r.y+4,132,r.h-8},1,available?(on?p->primary:p->secondary):p->secondary,
            cc_text_in(on?CC_TX_ENABLED_0138:CC_TX_DISABLED_0348,locale),true);
        setting_switch_keyed((Rect){r.x+r.w-66,r.y+(r.h-28)/2,52,28},p,on,available,touch?0:1);
        material_content_end(scope);return;
    }
    static const CcTextId names[]={CC_TX_HAND_SIZE_1012,CC_TX_HAND_TRAIL_0450,CC_TX_DARK_HAND_GLOW_0587,
        CC_TX_TOUCH_TRAIL_0451,CC_TX_TAP_EFFECT_0382,CC_TX_LONG_PRESS_0815,CC_TX_TOUCH_VIBRATION_1070,CC_TX_REDUCED_MOTION_0614,CC_TX_POINTER_HOVER};
    static const CcTextId levels[]={CC_TX_NO_1220,CC_TX_LOW_0210,CC_TX_MEDIUM_0598,CC_TX_HIGH_0160};
    static const CcTextId sizes[]={CC_TX_SMALL_0758,CC_TX_NORMAL_1234,CC_TX_LARGE_0475};
    const unsigned values[]={input.pointer_size,input.pointer_trail,input.pointer_light,input.touch_trail,input.touch_click,input.touch_hold,input.touch_vibration,reduced,input.hover};
    unsigned i=option-CONTROL_POINTER_SIZE,v=values[i];
    CcTextId value=option==CONTROL_POINTER_SIZE?sizes[v]:option==CONTROL_HOVER?(v==2?CC_TX_NORMAL_1234:v==1?CC_TX_LOW_0210:CC_TX_DISABLED_0348):levels[v];
    settings_panel_row(r,p,focus,option==CONTROL_TOUCH_TRAIL||option==CONTROL_TOUCH_CLICK||option==CONTROL_POINTER_SIZE||option==CONTROL_POINTER_TRAIL);
    const unsigned scope=material_content_begin(r,solid_style,true,focus,1);
    pill((Rect){r.x+12,r.y+12,34,34},9,p->panel);
    action_icon(r.x+20,r.y+20,2,option>=CONTROL_TOUCH_TRAIL&&option<=CONTROL_TOUCH_VIBRATION?ICON_STYLUS:ICON_MOTION,p->primary);
    /* The preview has its own quiet surface; title/value never compete for it. */
    const Rect sample={r.x+r.w-59,r.y+8,47,r.h-16};
    pill(sample,9,p->panel);
    setup_copy((Rect){r.x+55,r.y+4,r.w-122,26},2,p->text,cc_text_in(names[i],locale),false);
    setup_copy((Rect){r.x+55,r.y+30,r.w-122,22},1,p->primary,cc_text_in(value,locale),false);
    draw_input_sample(sample,option,v);
    material_content_end(scope);
}
/* Internal section names use the 24pt title face, not the 16pt row face.
   The marker and divider use palette accents while the heading uses full
   text contrast, leaving the actual option labels quieter but readable. */
static void settings_panel_heading(int x,int y,int width,const Palette *p,const char *title){
    material_header_band((Rect){x,y+1,width,SETTINGS_SECTION_H-4},p,p->surface,solid_style);
    pill((Rect){x+8,y+7,4,22},2,p->primary);
    setup_copy((Rect){x+20,y+3,width-32-(solid_style==MATERIAL_SERIGRAFIA?width/5:0),SETTINGS_SECTION_H-7},3,p->text,title,false);
    horizontal(x+12,y+SETTINGS_SECTION_H-2,width-24,p->outline);
}
static void shared_controls_headings(int x,int y,int width,const Palette *p,CcLanguageMode locale,int min_y,int max_y){
    const CcTextId labels[]={CC_TX_SETUP_BUTTON_SCHEME,CC_TX_CONTROL_ACCESSIBILITY,CC_TX_CONTROLS_STYLUS,CC_TX_CONTROLS_REMOTE};
    for(unsigned i=0;i<4;i++){
        int top=y+control_document_headings[i];
        if(top+SETTINGS_SECTION_H>min_y&&top<max_y)
            settings_panel_heading(x,top,width,p,cc_text_in(labels[i],locale));
    }
}
static void setup_footer(const SetupWizard *w,const Palette *p){
    unsigned n=setup_rows(w->step);
    horizontal(27,398,800,p->outline);
    for(unsigned i=n;i<setup_items(w);++i){
        bool primary=i==n,prev=i==n+1&&w->step,focus=w->focus==i;
        unsigned id=primary?(w->step==SETUP_REVIEW?2033:
            ((w->step==SETUP_DRIVE&&!drive_setup_ready()&&!drive_view()->pending)||
             (w->step==SETUP_LAN&&w->lan_state==SETUP_LAN_IDLE))?CC_TX_SETUP_SKIP_OPTIONAL:2019):prev?2020:2032;
        Rect r=setup_box(w,i);
        if(primary){
            material_control(r,focus?p->text:p->primary,p->primary,p->primary,w->prefs.solid,(p->base>>24)<128,focus);
            draw_pad_button_as(r.x+12,r.y+18,w->step==SETUP_REVIEW?PAD_A:render_wiimote?PAD_PLUS:PAD_R,(PadColors){p->panel,p->surface,p->text},cc_controller_button_style(render_pad_kind,(ControllerStyle)w->prefs.button_style));
            setup_copy((Rect){r.x+45,r.y+4,r.w-57,r.h-8},2,p->base,setup_text(w,id),true);
        }else{
            setup_outline(r,p,focus,w->prefs.solid);
            draw_pad_button_as(r.x+9,r.y+18,prev?(render_wiimote?PAD_MINUS:PAD_L):PAD_B,(PadColors){p->surface,p->primary,p->text},cc_controller_button_style(render_pad_kind,(ControllerStyle)w->prefs.button_style));
            setup_copy((Rect){r.x+40,r.y+4,r.w-49,r.h-8},2,p->text,setup_text(w,id),true);
        }
    }
}
static void draw_setup(const UiView *v){
    SetupWizard shown=v->setup;const SetupWizard *w=&shown;const SetupOptions *o=&w->prefs;const unsigned shown_theme=appearance_effective_theme(o->solid,o->theme,o->music_theme);
    const bool shown_dark=appearance_effective_dark(o->solid,o->dark!=0);
    const Palette *p=appearance_material_palette(shown_theme,shown_dark,o->solid);
    const unsigned before_wall_intensity=current_wallpaper_intensity;
    current_wallpaper_intensity=o->wallpaper_intensity;
    draw_app_wallpaper(p,o->solid,o->wallpaper,true);
    current_wallpaper_intensity=before_wall_intensity;
    if(w->step==SETUP_WELCOME){
        unsigned t=w->welcome_frame>17?17:w->welcome_frame;int lift=(int)((17-t)*(17-t)/17);
        if(rest_art)rest_sprite(t,(WIDTH-REST_ART_SIDE)/2,92+lift);
        else{pill((Rect){361,142+lift,132,87},38,p->panel);action_icon(407,164+lift,5,ICON_CHECK,p->success);}
        rest_center(269+lift,650,3,p->text,setup_text(w,2034));pill((Rect){265,321,324,5},3,p->outline);
        if(t)pill((Rect){265,321,(int)(324*t/17),5},3,p->primary);return;
    }
    const unsigned saved_material=solid_style,saved_pattern=current_pattern,saved_wall_intensity=current_wallpaper_intensity,saved_pattern_intensity=current_pattern_intensity;const bool saved_dark=dark_mode;
    const Palette *saved_palette=appearance_material_palette(current_theme,saved_dark,saved_material);
    /* Live and staged panels use the same material tokens; temporarily stage
       the draw colors without changing preferences, selection or revision. */
    solid_style=o->solid;current_pattern=o->pattern;current_wallpaper_intensity=o->wallpaper_intensity;current_pattern_intensity=o->pattern_intensity;dark_mode=shown_dark;apply_palette_colors(p);
    unsigned page=w->step,n=setup_rows(page);char ordinal[20];
    static const Icon marks[]={ICON_LANGUAGE,ICON_PALETTE,ICON_EYE_OFF,ICON_GAMEPAD,ICON_CLOUD,ICON_NETWORK,ICON_BELL,ICON_CHECK};
    snprintf(ordinal,sizeof ordinal,"%u / %u",page+1,SETUP_PAGES);
    pill((Rect){27,20,60,60},18,p->panel);action_icon(41,34,4,marks[page],p->primary);
    setup_copy((Rect){103,8,542,26},1,p->secondary,setup_text(w,2000),false);
    setup_copy((Rect){103,32,625,33},3,p->text,setup_text(w,setup_titles[page]),false);
    setup_copy((Rect){103,64,717,33},1,p->secondary,setup_text(w,setup_subtitles[page]),false);
    pill((Rect){752,16,75,37},16,p->panel);
    setup_copy((Rect){758,18,63,33},2,p->primary,ordinal,true);
    const int progress_step=800/SETUP_PAGES;
    for(unsigned i=0;i<SETUP_PAGES;++i)pill((Rect){27+(int)i*progress_step,101,progress_step-5,5},2,i<=page?p->primary:p->outline);
    if(page==SETUP_CONTROLS)setup_outline((Rect){27,111,780,CONTROL_DOC_H},p,false,o->solid);
    if(page==SETUP_APPEARANCE)setup_outline((Rect){27,111,780,SETUP_APPEARANCE_H},p,false,o->solid);
    const unsigned doc_clip=content_clip.count;
    if(setup_has_scroll(w)){
        const Rect doc={27,111,780,280};
        if(page==SETUP_CONTROLS)shown.control_scroll=(int)sc_open(SC_SETUP,doc,1,1,280,0,CONTROL_DOC_END,(size_t)shown.control_scroll);
        else shown.appearance_scroll=(int)sc_open(SC_SETUP,doc,1,1,280,0,setup_document_end(o->solid),(size_t)shown.appearance_scroll);
        if(!sc_paint)sc_clip=doc;
        material_content_begin(doc,o->solid,false,false,0);
    }
    for(unsigned i=0;i<n;++i){
        Rect r=setup_box(w,i);bool focus=w->focus==i;
        if(page==SETUP_APPEARANCE&&!setup_control_visible(r))continue;
        bool selected=!page && o->lang==(i==0?0:i==1?2:1);
        if(!page){
            shared_language_tile(r,p,focus,selected,i,(CcLanguageMode)o->lang,setup_text(w,2013),o->solid,false);
        }else if(page==1 && i<7){
            shared_palette_tile(r,appearance_material_palette(i,shown_dark,o->solid),shown_theme==i,focus,(CcLanguageMode)o->lang);
        }else if(page==SETUP_APPEARANCE){
            if(!setup_appearance_enabled(w,i)&&i!=7){
                if(i==SETUP_WALLPAPER_INTENSITY||i==SETUP_PATTERN_INTENSITY)shared_package_decoration(r,p,appearance_package_decoration(o->solid,i==SETUP_PATTERN_INTENSITY),(CcLanguageMode)o->lang);
                else shared_locked_tile(r,p,appearance_material_palette(o->theme,o->dark!=0,MATERIAL_SOLID),i<SETUP_PATTERN_FIRST?i-SETUP_WALLPAPER_FIRST:i-SETUP_PATTERN_FIRST,i>=SETUP_PATTERN_FIRST,(CcLanguageMode)o->lang);
                if(focus&&setup_appearance_focusable(w,i))focus_line(r);
            }else if(i==SETUP_WALLPAPER_INTENSITY||i==SETUP_PATTERN_INTENSITY)
                shared_decor_intensity(r,p,focus,i==SETUP_PATTERN_INTENSITY,i==SETUP_PATTERN_INTENSITY?o->pattern_intensity:o->wallpaper_intensity,(CcLanguageMode)o->lang);
            else if(i<10)shared_appearance_choice(r,p,focus,i-7,o,(CcLanguageMode)o->lang);
            else if(i<SETUP_WALLPAPER_FIRST)shared_appearance_display(r,p,focus,i-10,o,(CcLanguageMode)o->lang);
            else if(i<SETUP_PATTERN_FIRST)shared_wallpaper_tile(r,p,o->solid,i-SETUP_WALLPAPER_FIRST,o->wallpaper==i-SETUP_WALLPAPER_FIRST,focus,(CcLanguageMode)o->lang);
            else shared_pattern_tile(r,p,o->solid,i-SETUP_PATTERN_FIRST,o->pattern==i-SETUP_PATTERN_FIRST,focus,(CcLanguageMode)o->lang);
        }else if(page==SETUP_PRIVACY){
            static const unsigned title[]={2025,2026,CC_TX_HIGHLIGHT_ALERTS_0891};
            static const unsigned help[]={CC_TX_SETUP_IP_HINT,CC_TX_SETUP_LINK_HINT,CC_TX_SETUP_ALERT_HINT};
            static const Icon icons[]={ICON_EYE_OFF,ICON_NETWORK,ICON_BELL};
            setup_outline(r,p,focus,o->solid);
            pill((Rect){r.x+13,r.y+17,44,44},12,p->panel);
            action_icon(r.x+26,r.y+30,2,icons[i],p->primary);
            setup_copy((Rect){r.x+70,r.y+6,r.w-308,30},2,p->text,setup_text(w,title[i]),false);
            setup_copy((Rect){r.x+70,r.y+37,r.w-308,34},1,p->secondary,setup_text(w,help[i]),false);
            Rect val={r.x+r.w-224,r.y+15,211,r.h-30};
            pill(val,14,p->panel);setup_copy((Rect){val.x+8,val.y+3,val.w-16,val.h-6},1,p->text,setup_text(w,setup_value_id(o,i,page)),true);
        }else if(page==SETUP_CONTROLS){
            if(!setup_control_interior(r))continue;
            InputPrefs prefs=o->input_staged?o->input:input_defaults();
            prefs.style=(ControllerStyle)o->button_style;prefs.hover=o->hover;
            shared_control_tile(r,p,focus,control_document_order[i],prefs,o->reduce,true,(CcLanguageMode)o->lang,o->solid);
        }else if(page==SETUP_LAN){
            static const CcTextId heads[]={CC_TX_SETUP_LAN_SEARCH,CC_TX_SETUP_LAN_SELECT,CC_TX_SETUP_LAN_PING};
            static const CcTextId hints[]={CC_TX_SETUP_LAN_SCAN_HINT,CC_TX_SETUP_LAN_NO_SELECTION,CC_TX_SETUP_LAN_PING_HINT};
            char peer[128];
            const char *value=setup_text(w,hints[i]);
            if(i==1&&w->lan_count){snprintf(peer,sizeof peer,"%u/%u · %s",w->lan_selected+1,w->lan_count,w->lan_name);value=peer;}
            shared_setting_tile(r,p,focus,ICON_NETWORK,setup_text(w,heads[i]),value,o->solid);
        }else if(page==SETUP_NOTIFICATIONS){
            static const CcTextId heads[]={CC_TX_NOTICE_POPUPS,CC_TX_NOW_TOAST_TITLE,CC_TX_SETUP_UPDATE_AUTO};
            static const CcTextId hints[]={CC_TX_SETUP_POPUP_HINT,CC_TX_SETUP_MUSIC_HINT,CC_TX_SETUP_UPDATE_AUTO_HINT};
            const bool on=i==0?o->notice_popups:i==1?o->notice_music:o->update_auto;
            shared_setting_tile_tail(r,p,focus,i==2?ICON_CHECK:ICON_BELL,setup_text(w,heads[i]),setup_text(w,hints[i]),o->solid,100);
            setting_switch_keyed((Rect){r.x+r.w-66,r.y+(r.h-28)/2,52,28},p,on,true,20+i);
        }else if(page==SETUP_REVIEW){
            /* Each editable summary tile is rendered below using this same hitbox. */
        }else if(page==SETUP_DRIVE&&i){
            setup_outline(r,p,focus,o->solid);
            if(i==1){
                char zone[100];drive_timezone_label(o->cloud_zone,o->lang,zone,sizeof(zone));
                setup_copy((Rect){r.x+12,r.y+4,r.w-24,27},1,p->secondary,setup_text(w,CC_TX_CLOUD_TZ_TITLE),false);
                setup_copy((Rect){r.x+12,r.y+30,r.w-24,34},2,p->text,zone,false);
            }else{
                setup_copy((Rect){r.x+7,r.y+6,r.w-14,r.h-12},1,p->text,
                    setup_text(w,i==2?CC_TX_CLOUD_TZ_MINUS15:CC_TX_CLOUD_TZ_PLUS15),true);
            }
        }else{
            setup_outline(r,p,focus,o->solid);
            pill((Rect){r.x+16,r.y+8,49,49},15,p->panel);
            action_icon(r.x+29,r.y+21,3,drive_setup_ready()?ICON_CHECK:ICON_CLOUD,p->primary);
            setup_copy((Rect){r.x+81,r.y+7,r.w-105,r.h-14},3,p->text,setup_text(w,drive_setup_ready()?2030:drive_view()->pending?2031:2029),false);
        }
    }
    if(page==SETUP_APPEARANCE){
        const CcTextId sections[]={CC_TX_STYLE_COLORS,CC_TX_STYLE_MATERIAL,CC_TX_STYLE_DISPLAY,CC_TX_WALLPAPER_SECTION,CC_TX_PANEL_PATTERN_SECTION};
        for(unsigned i=0;i<5;++i){int y=111+(i==4?setup_pattern_heading_for_material(o->solid):setup_appearance_headings[i])-w->appearance_scroll;
            if(y+SETTINGS_SECTION_H>111&&y<391)settings_panel_heading(27+CONTROL_DOC_INSET,y,780-2*CONTROL_DOC_INSET,p,setup_text(w,sections[i]));}
        const int x=27+CONTROL_DOC_INSET,width=780-2*CONTROL_DOC_INSET;
        Rect note={x,111+SETUP_PACKAGE_NOTE_TOP-w->appearance_scroll,width,SETUP_PACKAGE_NOTE_H};
        if(setup_control_visible(note))shared_package_note(note,p,shared_package_info(o->solid),(CcLanguageMode)o->lang,false);
    }
    if(page==SETUP_CONTROLS)
        shared_controls_headings(27+CONTROL_DOC_INSET,111-w->control_scroll,780-2*CONTROL_DOC_INSET,p,(CcLanguageMode)o->lang,111,391);
    material_content_end(doc_clip);
    if(setup_has_scroll(w))sc_close(); /* shared GPU/CPU rounded rail only */
    if(page==SETUP_DRIVE){
        const DriveView *d=drive_view();Rect panel={27,267,800,92};setup_outline(panel,p,false,o->solid);
        if(d->pending){
            setup_copy((Rect){47,271,760,31},2,p->text,d->url,true);
            setup_copy((Rect){47,307,760,43},3,p->primary,d->code,true);
        }else if(drive_setup_ready()){
            const DriveProfile *account=drive_profile();
            draw_drive_face(account,53,283,56,p->panel,p->primary);
            setup_copy((Rect){128,271,660,31},1,p->secondary,setup_text(w,2005),false);
            setup_copy((Rect){128,305,660,43},3,p->text,account&&*account->name?account->name:setup_text(w,2030),false);
        }else setup_copy((Rect){50,271,754,83},1,p->secondary,d->auth_error||d->busy?cc_tr(d->status):setup_text(w,CC_TX_CLOUD_TZ_SETUP_HINT),true);
    }
    if(page==SETUP_LAN&&!w->error){
        char status[150];unsigned id=CC_TX_SETUP_LAN_IDLE;
        switch(w->lan_state){
        case SETUP_LAN_SCANNING:id=CC_TX_SEARCHING_FOR_DEVICES_0226;break;
        case SETUP_LAN_FOUND:id=CC_TX_LAN_FOUND_COUNT;break;
        case SETUP_LAN_EMPTY:id=CC_TX_SETUP_LAN_EMPTY;break;
        case SETUP_LAN_PINGING:id=CC_TX_SETUP_LAN_PINGING;break;
        case SETUP_LAN_PING_OK:id=CC_TX_SETUP_LAN_PING_OK;break;
        case SETUP_LAN_PING_FAILED:id=CC_TX_SETUP_LAN_PING_FAILED;break;
        case SETUP_LAN_START_FAILED:id=CC_TX_SETUP_LAN_START_FAILED;break;
        default:break;
        }
        if(id==CC_TX_LAN_FOUND_COUNT)snprintf(status,sizeof status,setup_text(w,id),w->lan_count);
        else if(id==CC_TX_SETUP_LAN_PING_OK)snprintf(status,sizeof status,setup_text(w,id),w->lan_ms);
        else snprintf(status,sizeof status,"%s",setup_text(w,id));
        setup_copy((Rect){32,352,790,42},2,w->lan_state==SETUP_LAN_PING_OK?p->success:p->secondary,status,true);
    }
    if(page==SETUP_REVIEW){
        const unsigned lang=o->lang==2?1227:o->lang==1?1226:2012;
        const unsigned heads[]={2002,2003,CC_TX_SETUP_PRIVACY_TITLE,CC_TX_SETUP_CONTROL_TITLE,2005,CC_TX_SETUP_LAN_TITLE,CC_TX_SETUP_NOTIFICATIONS_TITLE};
        const Icon marks[]={ICON_LANGUAGE,ICON_PALETTE,ICON_EYE_OFF,ICON_GAMEPAD,ICON_CLOUD,ICON_NETWORK,ICON_BELL};
        char captions[7][192];
        snprintf(captions[0],sizeof captions[0],"%s",setup_text(w,lang));
        const unsigned heights[]={480,720,1080};
        snprintf(captions[1],sizeof captions[1],"%s / %s / %s / %up / %s",setup_text(w,themes[shown_theme].name),setup_text(w,setup_value_id(o,1,SETUP_APPEARANCE)),setup_text(w,appearance_wallpaper_locked(o->solid)?appearance_material_name(o->solid):wallpaper_names[o->wallpaper]),heights[o->tv],setup_text(w,o->grid?CC_TX_GRID_0330:CC_TX_CAROUSEL_0276));
        snprintf(captions[2],sizeof captions[2],"IP: %s / %s: %s",setup_text(w,setup_value_id(o,0,SETUP_PRIVACY)),setup_text(w,2026),setup_text(w,setup_value_id(o,1,SETUP_PRIVACY)));
        snprintf(captions[3],sizeof captions[3],"%s / %s: %s",setup_text(w,setup_value_id(o,0,SETUP_CONTROLS)),setup_text(w,CC_TX_REDUCE_MOTION_0866),setup_text(w,o->reduce?138:348));
        char zone[100];drive_timezone_label(o->cloud_zone,o->lang,zone,sizeof(zone));
        snprintf(captions[4],sizeof captions[4],"%s / %s",setup_text(w,drive_setup_ready()?2030:2036),zone);
        char lan[100];
        if(w->lan_state==SETUP_LAN_PING_OK)snprintf(lan,sizeof lan,setup_text(w,CC_TX_SETUP_LAN_PING_OK),w->lan_ms);
        else if(w->lan_count)snprintf(lan,sizeof lan,setup_text(w,CC_TX_LAN_FOUND_COUNT),w->lan_count);
        else snprintf(lan,sizeof lan,"%s",setup_text(w,CC_TX_SETUP_LAN_IDLE));
        snprintf(captions[5],sizeof captions[5],setup_text(w,CC_TX_SETUP_SUMMARY_LAN),lan);
        snprintf(captions[6],sizeof captions[6],setup_text(w,CC_TX_SETUP_SUMMARY_ALERTS),setup_text(w,o->notice_popups?138:348),setup_text(w,o->notice_music?138:348),setup_text(w,o->update_auto?138:348));
        for(unsigned i=0;i<SETUP_REVIEW;++i){
            Rect r=setup_box(w,i);
            shared_setting_tile(r,p,w->focus==i,marks[i],setup_text(w,heads[i]),captions[i],o->solid);
        }
    }
    if(w->error){pill((Rect){27,367,800,30},6,p->base);setup_copy((Rect){30,367,794,28},1,p->text,setup_text(w,w->error==3?2039:w->error==2?2038:2037),false);}
    setup_footer(w,p);
    solid_style=saved_material;current_pattern=saved_pattern;current_wallpaper_intensity=saved_wall_intensity;current_pattern_intensity=saved_pattern_intensity;dark_mode=saved_dark;apply_palette_colors(saved_palette);
}
