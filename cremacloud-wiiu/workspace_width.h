#pragma once
/* Native documents use a 672px pane in classic mode. Reflow coordinates and
 * available line widths, not pixels: fonts and icons keep their native size. */
static inline int pane_x(bool wide,int x){return wide?48+(x-168)*792/672:x;}
static inline int pane_unx(bool wide,int x){return wide?168+((x-48+1)*672-1)/792:x;}
static inline Rect pane_rect(bool wide,Rect r){int end=pane_x(wide,r.x+r.w);r.x=pane_x(wide,r.x);r.w=end-r.x;return r;}
