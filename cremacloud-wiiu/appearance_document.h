#pragma once
#include "wallpaper_options.h"
/* Geometry is in document coordinates; HUD and footer never scroll. */
enum { APP_DOC_TOP=132,APP_DOC_HEIGHT=300,APP_WALLPAPER_HEADING=921,APP_WALLPAPER_TOP=960,APP_WALLPAPER_STEP=118,APP_WALLPAPER_H=110,APP_DOC_END=APP_WALLPAPER_TOP+((WALLPAPER_COUNT+2)/3-1)*APP_WALLPAPER_STEP+APP_WALLPAPER_H+16,APP_DOC_RANGE=APP_DOC_END-(APP_DOC_TOP+APP_DOC_HEIGHT) };
static inline Rect app_palette_card(unsigned i){
    return (Rect){180+(int)(i%3)*216,169+(int)(i/3)*80,210,71};
}
static inline Rect app_palette_sample(void){
    /* Complete the last row beside palette seven without adding a focus target. */
    Rect last=app_palette_card(6);return (Rect){last.x+216,last.y,426,last.h};
}
static inline Rect app_wallpaper_card(unsigned i){
    return (Rect){180+(int)(i%3)*216,APP_WALLPAPER_TOP+(int)(i/3)*APP_WALLPAPER_STEP,210,APP_WALLPAPER_H};
}
static inline int app_reveal(int pos,Rect r){
    int lo=r.y-APP_DOC_TOP-7,hi=r.y+r.h-APP_DOC_TOP-APP_DOC_HEIGHT+7;
    if(pos>lo)pos=lo;if(pos<hi)pos=hi;
    return pos<0?0:pos>APP_DOC_RANGE?APP_DOC_RANGE:pos;
}
static inline Rect app_display(Rect r,int pos){r.y-=pos;return r;}
