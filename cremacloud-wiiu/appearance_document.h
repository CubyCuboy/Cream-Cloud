#pragma once
#include "wallpaper_options.h"
#include "settings_spacing.h"
/* Geometry is in document coordinates; HUD and footer never scroll. */
enum { APP_DOC_TOP=132,APP_DOC_HEIGHT=300,
       APP_COLOR_HEADING=APP_DOC_TOP+SETTINGS_PAD,APP_COLOR_TOP=APP_COLOR_HEADING+36+SETTINGS_PAD,
       APP_COLOR_H=71,APP_COLOR_STEP=APP_COLOR_H+SETTINGS_ROW_GAP,
       APP_MATERIAL_HEADING=APP_COLOR_TOP+2*APP_COLOR_STEP+APP_COLOR_H+SETTINGS_PAD,
       APP_MATERIAL_TOP=APP_MATERIAL_HEADING+36+SETTINGS_PAD,APP_MATERIAL_H=68,
       APP_MODE_HEADING=APP_MATERIAL_TOP+APP_MATERIAL_H+SETTINGS_PAD,
       APP_MODE_TOP=APP_MODE_HEADING+36+SETTINGS_PAD,APP_MODE_H=61,
       APP_DISPLAY_HEADING=APP_MODE_TOP+APP_MODE_H+SETTINGS_PAD,
       APP_DISPLAY_TOP=APP_DISPLAY_HEADING+36+SETTINGS_PAD,APP_DISPLAY_H=85,
       APP_NAV_HEADING=APP_DISPLAY_TOP+APP_DISPLAY_H+SETTINGS_PAD,
       APP_NAV_TOP=APP_NAV_HEADING+36+SETTINGS_PAD,APP_NAV_H=55,
       APP_WALLPAPER_HEADING=APP_NAV_TOP+APP_NAV_H+SETTINGS_PAD,
       APP_WALLPAPER_TOP=APP_WALLPAPER_HEADING+36+SETTINGS_PAD,APP_WALLPAPER_H=110,APP_WALLPAPER_STEP=APP_WALLPAPER_H+SETTINGS_ROW_GAP,
       APP_DOC_END=APP_WALLPAPER_TOP+((WALLPAPER_COUNT+2)/3-1)*APP_WALLPAPER_STEP+APP_WALLPAPER_H+SETTINGS_PAD,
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
static inline int app_reveal(int pos,Rect r){
    int lo=r.y-APP_DOC_TOP-SETTINGS_PAD,hi=r.y+r.h-APP_DOC_TOP-APP_DOC_HEIGHT+SETTINGS_PAD;
    if(pos>lo)pos=lo;if(pos<hi)pos=hi;
    return pos<0?0:pos>APP_DOC_RANGE?APP_DOC_RANGE:pos;
}
static inline Rect app_display(Rect r,int pos){r.y-=pos;return r;}
