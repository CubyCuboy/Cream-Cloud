#include "help_qr.h"
/* Standalone support/FAQ documents. The geometry is console-space, not the
 * lateral pane; the same rectangles handle touch, IR and D-pad focus. */
static const Rect help_back={36,438,141,36},help_search={36,121,486,42},help_scope={532,121,286,42},help_qr_open={183,438,194,36},
    help_category_prev={36,169,50,36},help_category_next={768,169,50,36},
    help_page_prev={602,438,72,36},help_page_next={746,438,72,36};
static Rect help_row(unsigned i){return (Rect){36,214+(int)i*52,782,47};}
static int help_touch(const UiView *v,int x,int y){
    const CcHelpState *s=&v->help;
    if(v->settings_page==UI_SUPPORT_PAGE)return contains(help_back,x,y)?UI_BACK:UI_NONE;
    if(s->keyboard){
        for(size_t i=0;i<UI_KEY_COUNT;i++)if(key_visible(v,i)&&contains(key_rect_for(v,i),x,y))return (int)i;
        return UI_NONE;
    }
    if(contains(help_back,x,y))return UI_BACK;
    if(s->qr)return UI_NONE;
    unsigned result[CC_HELP_ARTICLES],count=cc_help_results(s,result);
    const unsigned page=s->article?s->step_page:s->page,total=s->article?cc_help_step_pages(s->article):cc_help_pages(count);
    if(page>0&&contains(help_page_prev,x,y))return UI_HELP_PREV;
    if(page+1<total&&contains(help_page_next,x,y))return UI_HELP_NEXT;
    if(s->article)return cc_help_qr_available(s->article)&&contains(help_qr_open,x,y)?UI_HELP_QR:UI_NONE;
    if(contains(help_search,x,y))return UI_HELP_SEARCH;
    if(contains(help_scope,x,y))return UI_HELP_SCOPE;
    if(contains(help_category_prev,x,y))return UI_HELP_CAT_PREV;
    if(contains(help_category_next,x,y))return UI_HELP_CAT_NEXT;
    for(unsigned i=0;i<cc_help_page_rows(count,s->page);i++)if(contains(help_row(i),x,y))return UI_HELP_ROW0-(int)i;
    return UI_NONE;
}
static void help_button(Rect r,CcTextId text,Icon icon,bool selected){
    card(r,selected?accent:border,selected?beige:cream);if(selected)focus_line(r);
    action_icon(r.x+10,r.y+(r.h-18)/2,2,icon,accent);
    fit_label(r.x+40,r.y+(r.h-20)/2,r.w-50,1,ink,cc_text(text));
}
static void help_arrow(Rect r,bool left,bool enabled){
    if(!enabled)return;
    direction_button(r,!left);
}
/* Existing brand atlas art (same cup as Welcome and Descanso). */
static void brand_cup_pixels(uint32_t *pixels,unsigned progress,uint32_t base,uint32_t liquid);
static void brand_cup_cpu(const uint32_t *pixels,Rect dest);
/* Pure prompt QR: encode only a localized, compiled-in string. Cache the
 * matrix separately from support and Google device-auth QR payloads. */
static bool help_draw_prompt_qr(unsigned article){
    const CcTextId id=cc_help_qr_prompt(article);if(id==CC_TX_EMPTY)return false;
    static struct {CcTextId id;bool english,ok;uint8_t matrix[CC_HELP_QR_BUFFER];} cache;
    const bool english=cc_language_english();
    if(cache.id!=id||cache.english!=english){
        cache.id=id;cache.english=english;cache.ok=cc_help_qr_encode(cc_text(id),cache.matrix);
    }
    if(!cache.ok)return false;
    const int scale=cc_help_qr_scale(cache.matrix),modules=qrcodegen_getSize(cache.matrix);
    if(scale<4)return false;
    const int side=(modules+2*CC_HELP_QR_QUIET)*scale;
    const int x=469+(CC_HELP_QR_TARGET-side)/2,y=87+(CC_HELP_QR_TARGET-side)/2;
    pill((Rect){x,y,side,side},0,0xffffffffu);
    for(int row=0;row<modules;row++)for(int col=0;col<modules;){
        if(!qrcodegen_getModule(cache.matrix,col,row)){++col;continue;}
        const int first=col;while(col<modules&&qrcodegen_getModule(cache.matrix,col,row))++col;
        pill((Rect){x+(first+CC_HELP_QR_QUIET)*scale,y+(row+CC_HELP_QR_QUIET)*scale,(col-first)*scale,scale},0,0x000000ffu);
    }
    return true;
}
static void draw_help_prompt(const UiView *v){
    const CcHelpState *s=&v->help;const CcTextId id=cc_help_qr_prompt(s->article);
    if(id==CC_TX_EMPTY)return;
    const CcHelpArticle *entry=&cc_help_articles[s->article-1];
    fit_label(36,72,414,1,muted,cc_text(CC_TX_HELP_QR_HEADER));
    cloud_wrap(36,94,414,2,ink,cc_text(entry->title),2);
    cloud_wrap(36,138,414,1,muted,cc_text(CC_TX_HELP_QR_HINT),3);
    card((Rect){36,202,414,221},border,cream);
    cloud_wrap(50,214,386,1,ink,cc_text(id),10);
    card((Rect){458,76,360,358},border,cream);
    if(!help_draw_prompt_qr(s->article))cloud_wrap(479,221,318,2,ink,cc_text(CC_TX_HELP_QR_FAIL),4);
    shortcut_id(help_back,CC_TX_B_BACK_0208);
    fit_label(190,448,628,1,muted,cc_text(CC_TX_HELP_QR_PRIVATE));
}
static void draw_help(const UiView *v){
    draw_notch(v);
    const CcHelpState *s=&v->help;
    if(v->settings_page==UI_SUPPORT_PAGE){
        fit_label(36,70,782,1,muted,cc_text(CC_TX_HELP_SUPPORT_VOLUNTARY));
        fit_label(36,90,782,3,ink,cc_text(CC_TX_HELP_SUPPORT));
        /* An editorial invitation, not a checkout: the brand illustration
         * and theme surfaces lead into the explicitly readable QR. */
        card((Rect){36,124,450,296},border,cream);
        pill((Rect){54,142,115,86},16,icon_mix(cream,accent,52));
        if(rest_art){
            static uint32_t cup[BRAND_CUP_W*BRAND_CUP_H];
            brand_cup_pixels(cup,100,ink,accent);
            brand_cup_cpu(cup,(Rect){68,160,BRAND_CUP_W,BRAND_CUP_H});
        }else action_icon(90,164,4,ICON_STAR,accent);
        cloud_wrap(184,148,285,3,ink,cc_text(CC_TX_HELP_SUPPORT_HEAD),3);
        cloud_wrap(54,243,414,2,ink,cc_text(CC_TX_HELP_SUPPORT_BODY),4);
        horizontal(54,335,414,border);
        action_icon(56,350,2,ICON_CHECK,accent);
        cloud_wrap(90,350,375,2,muted,cc_text(CC_TX_HELP_SUPPORT_FREE),3);
        card((Rect){500,124,318,296},border,cream);
        fit_label(518,137,282,2,ink,"Ko-fi");
        /* Opaque white four-module quiet zone and black QR modules; never
         * recolor them with a theme or route this element through input. */
        draw_source_qr(548,163,229,CC_HELP_URL);
        fit_label(518,397,286,1,muted,cc_text(CC_TX_HELP_SUPPORT_SCAN_SHORT));
        shortcut_id(help_back,CC_TX_B_BACK_0208);
        card((Rect){192,438,626,36},border,beige);
        action_icon(204,446,2,ICON_NETWORK,accent);
        fit_label(235,445,566,2,ink,CC_HELP_URL);
        return;
    }
    if(s->keyboard){draw_search(v);return;}
    if(s->qr){draw_help_prompt(v);return;}
    const CcHelpResultCache *results=cc_help_lookup(s);const unsigned count=results->count;
    const bool article=s->article&&s->article<=CC_HELP_ARTICLES;
    const unsigned page=article?s->step_page:s->page,total=article?cc_help_step_pages(s->article):cc_help_pages(count);
    char footer[96];
    if(article){
        const CcHelpArticle *entry=&cc_help_articles[s->article-1];
        fit_label(36,72,782,1,muted,cc_text(cc_help_categories[entry->category]));
        fit_label(36,96,782,3,ink,cc_text(entry->title));
        const unsigned first=page*2,last=first+2>entry->step_count?entry->step_count:first+2;
        for(unsigned n=first;n<last;n++){
            const bool single=first+1==last;
            Rect box={36,141+(int)(n-first)*139,782,single?267:128};card(box,border,cream);
            char number[8];snprintf(number,sizeof number,"%u",n+1);
            /* Two-digit steps receive the same centered badge and text gutter. */
            pill((Rect){52,box.y+17,40,40},18,beige);
            const int number_w=cloud_measure(number,2);fit_label(72-number_w/2,box.y+26,number_w+2,2,accent,number);
            cloud_wrap(106,box.y+18,690,2,ink,cc_text(entry->steps[n]),single?10:5);
        }
        snprintf(footer,sizeof footer,cc_text(CC_TX_HELP_STEPS),first+1,last,entry->step_count);
        if(cc_help_qr_available(s->article)){
            shortcut_id(help_qr_open,CC_TX_HELP_QR_OPEN);
            fit_label(387,448,207,1,muted,cc_text(CC_TX_HELP_NAV_STEP));
        }else fit_label(190,448,396,1,muted,cc_text(CC_TX_HELP_NAV));
    }else{
        fit_label(36,69,782,1,muted,cc_text(CC_TX_HELP_SUBTITLE));
        fit_label(36,89,782,3,ink,cc_text(CC_TX_HELP_TITLE));
        if(*s->query){
            card(help_search,s->focus==0?accent:border,s->focus==0?beige:cream);if(s->focus==0)focus_line(help_search);
            action_icon(help_search.x+10,help_search.y+12,2,ICON_SEARCH,accent);
            fit_label(help_search.x+40,help_search.y+11,help_search.w-52,2,ink,s->query);
        }else help_button(help_search,CC_TX_HELP_SEARCH,ICON_SEARCH,s->focus==0);
        help_button(help_scope,s->title_only?CC_TX_HELP_SCOPE_TITLE:CC_TX_HELP_SCOPE_ALL,ICON_TXT,s->focus==1);
        card((Rect){95,169,664,36},s->focus==2?accent:border,s->focus==2?beige:cream);
        if(s->focus==2)focus_line((Rect){95,169,664,36});
        fit_label(112,179,154,1,muted,cc_text(CC_TX_HELP_CATEGORY));
        fit_label(277,177,464,2,ink,cc_text(cc_help_categories[s->category<CC_HELP_CATEGORIES?s->category:0]));
        help_arrow(help_category_prev,true,true);help_arrow(help_category_next,false,true);
        for(unsigned i=0;i<cc_help_page_rows(count,s->page);i++){
            Rect box=help_row(i);bool chosen=s->focus==i+3;
            const CcHelpMatch *match=&results->rows[s->page*CC_HELP_ROWS+i];const CcHelpArticle *entry=&cc_help_articles[match->article];
            card(box,chosen?accent:border,chosen?beige:cream);if(chosen)focus_line(box);
            action_icon(box.x+13,box.y+13,2,ICON_INFO,accent);
            const int title_w=match->total?box.w-305:box.w-90;
            fit_label(box.x+42,box.y+5,title_w,2,ink,cc_text(entry->title));
            fit_label(box.x+42,box.y+28,title_w,1,muted,cc_text(cc_help_categories[entry->category]));
            if(match->total){
                const CcTextId quality[]={CC_TX_EMPTY,CC_TX_HELP_MATCH_RELATED,CC_TX_HELP_MATCH_PARTIAL,CC_TX_HELP_MATCH_CLOSE,CC_TX_HELP_MATCH_EXACT};
                char hits[80];const char *locale=match->english?"EN":"ES";
                if(match->quality==CC_HELP_RELATED)snprintf(hits,sizeof hits,"%s",cc_text(CC_TX_HELP_MATCH_RELATED_COUNT));
                else snprintf(hits,sizeof hits,cc_text(CC_TX_HELP_MATCH_OCCURRENCES),match->occurrences,locale);
                fit_label(box.x+box.w-253,box.y+5,213,1,accent,cc_text(quality[match->quality]));
                fit_label(box.x+box.w-253,box.y+27,213,1,muted,hits);
            }
            action_icon(box.x+box.w-30,box.y+15,2,ICON_PLAY,accent);
        }
        if(!count){
            card((Rect){36,214,782,197},border,cream);action_icon(404,234,4,ICON_SEARCH,muted);
            fit_label(188,294,477,2,ink,cc_text(CC_TX_HELP_NO_RESULTS));
            cloud_wrap(188,332,477,1,muted,cc_text(CC_TX_HELP_TRY),2);
        }
        snprintf(footer,sizeof footer,cc_text(CC_TX_HELP_RESULTS),count,page+1,total);
        fit_label(190,448,396,1,muted,cc_text(s->focus==1?CC_TX_HELP_SCOPE_HINT:s->focus==2?CC_TX_HELP_FILTER_NAV:CC_TX_HELP_SELECT));
    }
    shortcut_id(help_back,!article&&*s->query?CC_TX_SEARCH_CLEAR_BACK:CC_TX_B_BACK_0208);
    help_arrow(help_page_prev,true,page>0);help_arrow(help_page_next,false,page+1<total);
    /* Counts remain legible in a separate footer row, not squeezed between
     * page buttons. */
    fit_label(190,424,390,1,accent,footer);
}
