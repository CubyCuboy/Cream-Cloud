#pragma once
/* Stored IDs introduced in 0.9.9. Append future choices; do not reorder. */
enum { WALLPAPER_ORIGINAL, WALLPAPER_BEANS, WALLPAPER_GRID, WALLPAPER_PAPER,
       WALLPAPER_STARS, WALLPAPER_DECO, WALLPAPER_MOUNTAINS, WALLPAPER_BUBBLES,
       WALLPAPER_CONTOURS, WALLPAPER_CUPS, WALLPAPER_LEAVES, WALLPAPER_FOLDED_PAPER, WALLPAPER_COUNT };

/* Separate, append-only panel-footer decoration choices. */
enum { PANEL_PATTERN_NONE, PANEL_PATTERN_BEANS, PANEL_PATTERN_WAVES,
       PANEL_PATTERN_DOTS, PANEL_PATTERN_CIRCUIT, PANEL_PATTERN_SCANLINES,
       PANEL_PATTERN_HERRINGBONE, PANEL_PATTERN_MEANDER, PANEL_PATTERN_LINEN,
       PANEL_PATTERN_ROSETTES, PANEL_PATTERN_FEATHERS, PANEL_PATTERN_COUNT };

/* Original intensity is zero so legacy preferences and aggregate initializers
 * keep the previously approved visual. The order used by the UI is explicit. */
enum { DECOR_NORMAL, DECOR_SOFT, DECOR_STRONG, DECOR_OFF, DECOR_INTENSITY_COUNT };
static inline unsigned decor_next(unsigned current){
    return current==DECOR_NORMAL?DECOR_STRONG:current==DECOR_STRONG?DECOR_OFF:
           current==DECOR_OFF?DECOR_SOFT:DECOR_NORMAL;
}
static inline unsigned decor_gain(unsigned strength){
    return strength==DECOR_SOFT?45:strength==DECOR_STRONG?125:strength==DECOR_OFF?0:100;
}
static inline unsigned decor_scale(unsigned amount,unsigned strength){
    unsigned n=amount*decor_gain(strength)/100;return n>255?255:n;
}
