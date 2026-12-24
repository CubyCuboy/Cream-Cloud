/* Standalone support/FAQ documents. The geometry is console-space, not the
 * lateral pane; the same rectangles handle touch, IR and D-pad focus. */
static const Rect help_back={36,438,141,36},help_search={36,121,782,42},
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
    unsigned result[CC_HELP_ARTICLES],count=cc_help_results(s,result);
    const unsigned page=s->article?s->step_page:s->page,total=s->article?CC_HELP_STEPS/2:cc_help_pages(count);
    if(page>0&&contains(help_page_prev,x,y))return UI_HELP_PREV;
    if(page+1<total&&contains(help_page_next,x,y))return UI_HELP_NEXT;
    if(s->article)return UI_NONE;
    if(contains(help_search,x,y))return UI_HELP_SEARCH;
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
static void draw_help(const UiView *v){
    draw_notch(v);
    const CcHelpState *s=&v->help;
    if(v->settings_page==UI_SUPPORT_PAGE){
        fit_label(36,76,782,3,ink,cc_text(CC_TX_HELP_SUPPORT));
        card((Rect){36,124,782,297},border,cream);
        action_icon(57,145,4,ICON_STAR,accent);
        fit_label(108,148,459,2,ink,cc_text(CC_TX_HELP_SUPPORT_HEAD));
        cloud_wrap(57,194,477,2,ink,cc_text(CC_TX_HELP_SUPPORT_BODY),5);
        cloud_wrap(57,293,477,1,muted,cc_text(CC_TX_HELP_SUPPORT_SCAN),4);
        /* Exact QR payload matches the complete readable URL. Noninteractive,
         * independent of palette (opaque white quiet zone, black modules). */
        draw_source_qr(563,139,229,CC_HELP_URL);
        card((Rect){52,369,750,39},border,beige);
        fit_label(70,379,711,2,ink,CC_HELP_URL);
        shortcut_id(help_back,CC_TX_B_BACK_0208);
        return;
    }
    if(s->keyboard){draw_search(v);return;}
    unsigned result[CC_HELP_ARTICLES],count=cc_help_results(s,result);
    const bool article=s->article&&s->article<=CC_HELP_ARTICLES;
    const unsigned page=article?s->step_page:s->page,total=article?CC_HELP_STEPS/2:cc_help_pages(count);
    char footer[96];
    if(article){
        const CcHelpArticle *entry=&cc_help_articles[s->article-1];
        fit_label(36,72,782,1,muted,cc_text(cc_help_categories[entry->category]));
        fit_label(36,96,782,3,ink,cc_text(entry->title));
        for(unsigned i=0;i<2;i++){
            Rect box={36,141+(int)i*139,782,128};card(box,border,cream);
            const unsigned n=page*2+i;char number[8];snprintf(number,sizeof number,"%u",n+1);
            pill((Rect){52,box.y+17,40,40},18,beige);fit_label(65,box.y+26,22,2,accent,number);
            cloud_wrap(106,box.y+18,690,2,ink,cc_text(entry->steps[n]),4);
        }
        snprintf(footer,sizeof footer,cc_text(CC_TX_HELP_STEPS),page*2+1,page*2+2,CC_HELP_STEPS);
        fit_label(190,448,396,1,muted,cc_text(CC_TX_HELP_NAV));
    }else{
        fit_label(36,69,782,1,muted,cc_text(CC_TX_HELP_SUBTITLE));
        fit_label(36,89,782,3,ink,cc_text(CC_TX_HELP_TITLE));
        help_button(help_search,CC_TX_HELP_SEARCH,ICON_SEARCH,s->focus==0);
        if(*s->query){
            /* Search input itself is a full-width focusable control; query
             * stays visible when filtered results are returned. */
            pill((Rect){420,help_search.y+6,386,33},7,beige);
            fit_label(432,help_search.y+12,363,1,ink,s->query);
        }
        card((Rect){95,169,664,36},s->focus==1?accent:border,s->focus==1?beige:cream);
        if(s->focus==1)focus_line((Rect){95,169,664,36});
        fit_label(112,179,154,1,muted,cc_text(CC_TX_HELP_CATEGORY));
        fit_label(277,177,464,2,ink,cc_text(cc_help_categories[s->category<CC_HELP_CATEGORIES?s->category:0]));
        help_arrow(help_category_prev,true,true);help_arrow(help_category_next,false,true);
        for(unsigned i=0;i<cc_help_page_rows(count,s->page);i++){
            Rect box=help_row(i);bool chosen=s->focus==i+2;const CcHelpArticle *entry=&cc_help_articles[result[s->page*CC_HELP_ROWS+i]];
            card(box,chosen?accent:border,chosen?beige:cream);if(chosen)focus_line(box);
            action_icon(box.x+13,box.y+13,2,ICON_INFO,accent);
            fit_label(box.x+42,box.y+5,box.w-90,2,ink,cc_text(entry->title));
            fit_label(box.x+42,box.y+28,box.w-90,1,muted,cc_text(cc_help_categories[entry->category]));
            action_icon(box.x+box.w-30,box.y+15,2,ICON_PLAY,accent);
        }
        if(!count){
            card((Rect){36,214,782,197},border,cream);action_icon(404,234,4,ICON_SEARCH,muted);
            fit_label(188,294,477,2,ink,cc_text(CC_TX_HELP_NO_RESULTS));
            cloud_wrap(188,332,477,1,muted,cc_text(CC_TX_HELP_TRY),2);
        }
        snprintf(footer,sizeof footer,cc_text(CC_TX_HELP_RESULTS),count,page+1,total);
        fit_label(190,448,396,1,muted,cc_text(s->focus==1?CC_TX_HELP_FILTER_NAV:CC_TX_HELP_SELECT));
    }
    shortcut_id(help_back,CC_TX_B_BACK_0208);
    help_arrow(help_page_prev,true,page>0);help_arrow(help_page_next,false,page+1<total);
    /* Counts remain legible in a separate footer row, not squeezed between
     * page buttons. */
    fit_label(190,424,390,1,accent,footer);
}
