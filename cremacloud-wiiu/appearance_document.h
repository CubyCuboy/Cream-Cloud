#pragma once
#include "wallpaper_options.h"
#include "settings_spacing.h"
/* Geometry is in document coordinates; HUD and footer never scroll. */
enum { APP_DOC_TOP=132,APP_DOC_HEIGHT=300,
       APP_COLOR_HEADING=APP_DOC_TOP+SETTINGS_PAD,APP_COLOR_TOP=APP_COLOR_HEADING+36+SETTINGS_PAD,
       APP_COLOR_H=71,APP_COLOR_STEP=APP_COLOR_H+SETTINGS_ROW_GAP,
       APP_MATERIAL_HEADING=APP_COLOR_TOP+2*APP_COLOR_STEP+APP_COLOR_H+SETTINGS_PAD,
       APP_MATERIAL_TOP=APP_MATERIAL_HEADING+36+SETTINGS_PAD,APP_MATERIAL_H=68,APP_MATERIAL_STEP=APP_MATERIAL_H+SETTINGS_ROW_GAP,
       APP_PACKAGE_NOTE_TOP=APP_MATERIAL_TOP+((MATERIAL_COUNT+1)/2-1)*APP_MATERIAL_STEP+APP_MATERIAL_H+SETTINGS_PAD, APP_PACKAGE_NOTE_H=56,
       APP_MODE_HEADING=APP_PACKAGE_NOTE_TOP+APP_PACKAGE_NOTE_H+SETTINGS_PAD,
       APP_MODE_TOP=APP_MODE_HEADING+36+SETTINGS_PAD,APP_MODE_H=61,
       APP_DISPLAY_HEADING=APP_MODE_TOP+APP_MODE_H+SETTINGS_PAD,
       APP_DISPLAY_TOP=APP_DISPLAY_HEADING+36+SETTINGS_PAD,APP_DISPLAY_H=85,
       APP_NAV_HEADING=APP_DISPLAY_TOP+APP_DISPLAY_H+SETTINGS_PAD,
       APP_NAV_TOP=APP_NAV_HEADING+36+SETTINGS_PAD,APP_NAV_H=55,
       APP_PACKAGE_SCROLL_TOP=APP_NAV_TOP+APP_NAV_H+SETTINGS_PAD, APP_PACKAGE_SCROLL_H=74,
       APP_WALLPAPER_HEADING=APP_PACKAGE_SCROLL_TOP+APP_PACKAGE_SCROLL_H+SETTINGS_PAD,
       APP_WALLPAPER_LEVEL_TOP=APP_WALLPAPER_HEADING+36+SETTINGS_PAD,APP_LEVEL_H=56,
       APP_WALLPAPER_TOP=APP_WALLPAPER_LEVEL_TOP+APP_LEVEL_H+SETTINGS_ROW_GAP,APP_WALLPAPER_H=138,APP_WALLPAPER_STEP=APP_WALLPAPER_H+SETTINGS_ROW_GAP,
       APP_PATTERN_HEADING=APP_WALLPAPER_TOP+((WALLPAPER_COUNT+2)/3-1)*APP_WALLPAPER_STEP+APP_WALLPAPER_H+SETTINGS_PAD,
       APP_PATTERN_LEVEL_TOP=APP_PATTERN_HEADING+36+SETTINGS_PAD,
       APP_PATTERN_TOP=APP_PATTERN_LEVEL_TOP+APP_LEVEL_H+SETTINGS_ROW_GAP,APP_PATTERN_H=APP_WALLPAPER_H,APP_PATTERN_STEP=APP_WALLPAPER_STEP,
       APP_DECOR_END=APP_PATTERN_TOP+((PANEL_PATTERN_COUNT+2)/3-1)*APP_PATTERN_STEP+APP_PATTERN_H+SETTINGS_PAD,
       APP_PROFILES_H=72, APP_DOC_END=APP_DECOR_END+APP_PROFILES_H+SETTINGS_PAD,
       APP_DOC_RANGE=APP_DOC_END-(APP_DOC_TOP+APP_DOC_HEIGHT) };
static inline Rect app_palette_card(unsigned i){
    return (Rect){180+(int)(i%3)*219,APP_COLOR_TOP+(int)(i/3)*APP_COLOR_STEP,210,APP_COLOR_H};
}
static inline Rect app_palette_sample(void){
    /* Complete the last row beside palette seven without adding a focus target. */
    Rect last=app_palette_card(6);return (Rect){last.x+219,last.y,429,last.h};
}
static inline Rect app_wallpaper_card(unsigned i){
    return (Rect){180+(int)(i%3)*219,APP_WALLPAPER_TOP+(int)(i/3)*APP_WALLPAPER_STEP,210,APP_WALLPAPER_H};
}
static inline Rect app_pattern_card(unsigned i){
    return (Rect){180+(int)(i%3)*219,APP_PATTERN_TOP+(int)(i/3)*APP_PATTERN_STEP,210,APP_PATTERN_H};
}
static inline Rect app_intensity_card(bool pattern){
    return (Rect){180,pattern?APP_PATTERN_LEVEL_TOP:APP_WALLPAPER_LEVEL_TOP,648,APP_LEVEL_H};
}
static inline int app_decor_delta(unsigned material,bool pattern){
    return appearance_package_decor_delta(material,pattern,APP_LEVEL_H);
}
static inline int app_pattern_heading_for_material(unsigned material){
    return APP_PATTERN_HEADING+app_decor_delta(material,false);
}
static inline Rect app_intensity_card_material(bool pattern,unsigned material){
    Rect r=app_intensity_card(pattern);
    if(pattern)r.y+=app_decor_delta(material,false);
    r.h+=app_decor_delta(material,pattern);
    return r;
}
static inline Rect app_wallpaper_card_material(unsigned i,unsigned material){
    Rect r=app_wallpaper_card(i);r.y+=app_decor_delta(material,false);return r;
}
static inline Rect app_pattern_card_material(unsigned i,unsigned material){
    Rect r=app_pattern_card(i);r.y+=app_decor_delta(material,false)+app_decor_delta(material,true);return r;
}
static inline Rect app_profiles_card(unsigned material){
    return (Rect){180,APP_DECOR_END+app_decor_delta(material,false)+app_decor_delta(material,true),648,APP_PROFILES_H};
}
static inline Rect app_locked_pattern_card(unsigned material){return app_intensity_card_material(true,material);}
static inline Rect app_scroll_switch(Rect row){return (Rect){row.x+row.w-68,row.y+(row.h-28)/2,52,28};}
static inline Rect app_scroll_title(Rect row){return (Rect){row.x+15,row.y+8,row.w-102,30};}
static inline Rect app_scroll_value(Rect row){return (Rect){row.x+15,row.y+40,row.w-102,row.h-48};}
static inline int app_document_end(unsigned material){
    return APP_DOC_END+app_decor_delta(material,false)+app_decor_delta(material,true);
}
static inline int app_document_range(unsigned material){return app_document_end(material)-(APP_DOC_TOP+APP_DOC_HEIGHT);}
static inline int app_reveal_material(int pos,Rect r,unsigned material){
    const int range=app_document_range(material);
    int lo=r.y-APP_DOC_TOP-SETTINGS_PAD,hi=r.y+r.h-APP_DOC_TOP-APP_DOC_HEIGHT+SETTINGS_PAD;
    if(pos>lo)pos=lo;if(pos<hi)pos=hi;
    return pos<0?0:pos>range?range:pos;
}
static inline int app_reveal(int pos,Rect r){
    int lo=r.y-APP_DOC_TOP-SETTINGS_PAD,hi=r.y+r.h-APP_DOC_TOP-APP_DOC_HEIGHT+SETTINGS_PAD;
    if(pos>lo)pos=lo;if(pos<hi)pos=hi;
    return pos<0?0:pos>APP_DOC_RANGE?APP_DOC_RANGE:pos;
}
static inline Rect app_display(Rect r,int pos){r.y-=pos;return r;}
