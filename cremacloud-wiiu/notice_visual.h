#pragma once
/* Only five small, coverage-sampled masks (one size per symbol) are cached.
   The outline never touches a texture boundary, even for the trash lid. */
enum { NV_CLOSED, NV_OPEN, NV_WAIT, NV_WARNING, NV_BIN, NV_COUNT };
static inline unsigned notice_symbol_size(unsigned type){return type==NV_BIN?36u:20u;}
static inline bool notice_primitive(unsigned type,float x,float y){
#define NL(ax,ay,bx,by) icon_line(x,y,ax,ay,bx,by)
#define NR(ax,ay,bx,by,r) icon_round_rect(x,y,ax,ay,bx,by,r)
    if(type==NV_BIN)return NL(.18f,.29f,.82f,.29f)||NL(.40f,.16f,.60f,.16f)||
        NL(.25f,.37f,.29f,.83f)||NL(.75f,.37f,.71f,.83f)||NL(.29f,.83f,.71f,.83f)||
        NL(.44f,.44f,.45f,.70f)||NL(.56f,.44f,.55f,.70f);
    if(type==NV_WAIT){
        const float xx=x-.5f, yy=y-.5f, d=xx*xx+yy*yy;
        return (d>.107f&&d<.154f)||NL(.49f,.30f,.49f,.51f)||NL(.49f,.51f,.63f,.59f);
    }
    if(type==NV_WARNING)return NL(.50f,.12f,.12f,.81f)||NL(.12f,.81f,.88f,.81f)||
        NL(.88f,.81f,.50f,.12f)||NL(.50f,.40f,.50f,.55f)||icon_circle(x,y,.50f,.67f,.042f);
    if(type==NV_CLOSED)return (NR(.09f,.22f,.91f,.80f,.085f)&&!NR(.18f,.30f,.82f,.71f,.032f))||
        NL(.15f,.28f,.50f,.53f)||NL(.50f,.53f,.85f,.28f);
    return NL(.13f,.43f,.50f,.12f)||NL(.50f,.12f,.87f,.43f)||NL(.13f,.43f,.13f,.81f)||
        NL(.87f,.43f,.87f,.81f)||NL(.13f,.81f,.87f,.81f)||NL(.13f,.43f,.50f,.64f)||NL(.50f,.64f,.87f,.43f);
#undef NL
#undef NR
}
static inline unsigned notice_coverage(unsigned type,unsigned px,unsigned py){
    unsigned n=notice_symbol_size(type),hits=0;
    for(unsigned sy=0;sy<4;++sy)for(unsigned sx=0;sx<4;++sx)
        hits+=notice_primitive(type,(px+(sx+.5f)/4.f)/n,(py+(sy+.5f)/4.f)/n);
    return (hits*255+8)/16;
}
