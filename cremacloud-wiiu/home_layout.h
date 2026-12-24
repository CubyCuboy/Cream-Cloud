#pragma once
/* Exact native launcher rectangles, shared by rendering, pointer and touch.
 * Both navigation modes use the same 3x2 reading order and footer clearance. */
enum { HOME_COLUMNS=3,HOME_ROWS=2,HOME_TILES=6,
       HOME_HERO_TOP=79,HOME_HERO_H=92,HOME_TILES_TOP=183,
       HOME_TILE_H=135,HOME_TILE_GAP_X=12,HOME_TILE_GAP_Y=14 };
static inline Rect home_hero_box(bool wide){
    const int left=wide?48:167;return (Rect){left,HOME_HERO_TOP,840-left,HOME_HERO_H};
}
static inline Rect home_tile_box(bool wide,unsigned i){
    const int left=wide?48:167,w=wide?256:216;
    return i<HOME_TILES?(Rect){left+(int)(i%HOME_COLUMNS)*(w+HOME_TILE_GAP_X),
        HOME_TILES_TOP+(int)(i/HOME_COLUMNS)*(HOME_TILE_H+HOME_TILE_GAP_Y),w,HOME_TILE_H}:(Rect){0};
}
