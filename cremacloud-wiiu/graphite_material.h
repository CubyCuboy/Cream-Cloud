#pragma once
#include <stdint.h>
#include <stdbool.h>
/* Small deterministic repeated tile, with staggered graphite fibers and
 * diagonal strokes. No assets or PRNG changes; a moved card keeps its grain.
 * A second 64px pencil texture is built only when a color cache slot changes. */
enum { GRAPHITE_TILE=64,GRAPHITE_CACHE=8,GRAPHITE_LEVELS=3 };
static inline unsigned graphite_hash(unsigned n){
    n^=n>>16;n*=0x7feb352du;n^=n>>15;n*=0x846ca68bu;n^=n>>16;return n;
}
/* Deliberately continuous oblique strokes, with a narrow coverage core and
 * two softer edge samples. The long pressure wave follows each pencil line;
 * it does not spray grain over the empty paper or reset in little blocks. */
static inline unsigned graphite_triangle(unsigned q,unsigned period){
    q%=period;return q<period/2?q:period-q;
}
static inline unsigned graphite_line_phase(unsigned x,unsigned y){
    const unsigned sum=x+y,line=sum>>3;
    /* Mildly irregular spacing (7–9 pixels) but no discontinuity along each
       diagonal. An individual stroke keeps its own orientation/endpoints. */
    const unsigned shift=(line^(line>>2))&1u;
    return (sum-shift)&7u;
}
static inline unsigned graphite_line_key(unsigned x,unsigned y){return (x+y)>>3;}
static inline unsigned graphite_pencil(unsigned x,unsigned y,unsigned level){
    x&=GRAPHITE_TILE-1;y&=GRAPHITE_TILE-1;
    const unsigned phase=graphite_line_phase(x,y);
    const unsigned line=graphite_line_key(x,y)&7u;
    const unsigned pressure=graphite_triangle(x+line*9u,32u);
    /* Tiny paper grain is separate from the stroke; never an opaque wash. */
    unsigned alpha=graphite_hash(x+y*GRAPHITE_TILE+173u)&3u;
    if(level){
        const unsigned core=level==2?32u+pressure/2u:13u+pressure/4u;
        const unsigned mark=phase==0?core:phase==1||phase==7?core/4u:0u;
        alpha+=mark;
    }
    return alpha;
}
/* Paper and matte tinted graphite use a low amplitude neutral contrast.
 * Active dark pigment has brighter fibers rather than crushing legibility. */
static inline uint32_t graphite_paper_tone(uint32_t fill,unsigned k){
    unsigned sum=(fill>>24)+(fill>>16&255u)+(fill>>8&255u);
    const uint32_t pigment=sum>390?0x554A40FF:0xE0D4C1FF;
    if(sum<=390)k=k>13?(k*5u+4u)/9u:(k*2u+1u)/5u;
    return appearance_mix_tone(fill,pigment,k);
}
static inline uint32_t graphite_paper_pixel(uint32_t fill,unsigned x,unsigned y,unsigned level){
    return graphite_paper_tone(fill,graphite_pencil(x,y,level));
}
/* Actual pencil cast: transparent intervals between strokes, with a
 * feathered one-pixel core. The pressure changes gently along the line. */
static inline unsigned graphite_shadow_alpha(unsigned x,unsigned y,unsigned strength){
    const unsigned phase=graphite_line_phase(x,y);
    const unsigned line=graphite_line_key(x,y);
    const unsigned pressure=176u+graphite_triangle(x+line*11u,32u)*4u;
    const unsigned coverage=phase==0?238u:phase==1?65u:phase==7?40u:0u;
    return strength*coverage/255u*pressure/255u;
}
/* An eraser lifts the outer ends of whole pencil strokes, rather than making
 * random holes or speckled pixels. The line key stays constant down a ray. */
static inline unsigned graphite_eraser_length(unsigned x,unsigned y){
    return 1u+(graphite_hash(graphite_line_key(x,y)+29u)&1u);
}
static inline unsigned graphite_fade_jitter(unsigned x,unsigned y){
    return graphite_triangle(x+y*2u,28u)/2u;
}
/* Two deliberate passes are read as a drawn contour: outer ink remains
 * continuous, pressure changes slowly, and portions of the inner pass have
 * been traced twice. Local coordinates keep a moving card stable. */
static inline unsigned graphite_outline_pressure(unsigned along,unsigned side,unsigned layer,bool focused){
    const unsigned slow=graphite_triangle(along+side*19u,53u);
    const unsigned fast=graphite_triangle(along+side*11u+7u,29u);
    const unsigned retrace=slow+fast; /* unequal periods; no repeating bead */
    if(!layer)return (focused?174u:150u)+slow*2u+fast;
    if(layer==1)return focused?94u+slow*3u+fast*2u:22u+(retrace>15u?(retrace-15u)*6u:0u);
    return focused&&retrace>24u?32u+(retrace-24u)*7u:12u;
}
/* Texture only the fully opaque interior of a filled glyph. A thin line,
 * antialiased perimeter, hole, or tiny detail remains exactly as drawn. */
static inline unsigned graphite_mask_coverage(const uint8_t *mask,unsigned w,unsigned h,unsigned x,unsigned y,unsigned full){
    unsigned a=mask[y*w+x];
    if(a<full||!x||x+1>=w||!y||y+1>=h)return a;
    if(mask[y*w+x-1]<full||mask[y*w+x+1]<full||mask[(y-1)*w+x]<full||mask[(y+1)*w+x]<full)return a;
    const unsigned phase=(x+y)%5u;
    const unsigned pressure=phase==0?255u:phase==1||phase==4?218u:164u;
    return (a*pressure+127u)/255u;
}
/* Fine graphite rail strokes remain within the opaque center of the same
 * rounded capsule. Integers only; rendered in one GPU rectangle batch. */
static inline bool graphite_rail_mark(int x,int y,int w,int h){
    const bool horiz=w>h;const int along=horiz?x:y,cross=horiz?y:x;
    const int span=horiz?w:h,thick=horiz?h:w,rad=thick/2;
    if(along<rad||along>=span-rad||cross<1||cross>=thick-1)return false;
    const unsigned pressure=graphite_outline_pressure((unsigned)along,1,1,false);
    return (x+y)%5==0 || ((cross==1||cross==thick-2)&&pressure>113u);
}
