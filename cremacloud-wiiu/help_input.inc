/* Settings opens the standalone FAQ; About opens only the support page. FAQ consumes its own actions
 * before generic settings can interpret search keys as preference changes. */
if(ui_help_transition_active()&&view.settings_open&&!view.queue_open&&!view.alerts_modal){buttons=0;hit=UI_NONE;}
else if(view.settings_open&&!view.cache_page&&!view.queue_open&&!view.offer_open&&!view.delete_dialog&&
   !view.alerts_modal&&!view.workspace_nav&&!view.setup.active&&(buttons||hit!=UI_NONE)){
    const bool faq=!view.settings_page&&(hit==UI_HELP_SETTINGS_TILE||
        ((buttons&VPAD_BUTTON_A)&&hit==UI_NONE&&view.settings_selected==UI_HELP_SETTINGS_TILE));
    const bool support=view.settings_page==7&&(hit==UI_SUPPORT_OPEN||((buttons&VPAD_BUTTON_A)&&hit==UI_NONE));
    if(faq||support){
        view.settings_page=support?UI_SUPPORT_PAGE:UI_HELP_PAGE;
        view.help=(CcHelpState){0};view.workspace_nav=false;
        view.settings_notice[0]=0;audio_play(SOUND_OPEN);dirty=true;
        buttons=0;hit=UI_NONE;
    }else if(view.settings_page==UI_SUPPORT_PAGE){
        if(hit==UI_BACK||(buttons&VPAD_BUTTON_B)){
            view.settings_page=7;view.settings_selected=0;audio_play(SOUND_BACK);dirty=true;
        }
        buttons=0;hit=UI_NONE;
    }else if(view.settings_page==UI_HELP_PAGE){
        CcHelpState *help=&view.help;
        const unsigned navx=(buttons&VPAD_BUTTON_RIGHT)!=0,navy=(buttons&VPAD_BUTTON_DOWN)!=0;
        const int dx=(int)navx-!!(buttons&VPAD_BUTTON_LEFT),dy=(int)navy-!!(buttons&VPAD_BUTTON_UP);
        const bool accept=!!(buttons&VPAD_BUTTON_A),back=hit==UI_BACK||!!(buttons&VPAD_BUTTON_B);
        if(help->keyboard){
            size_t key=ui_move_key(&view,dx,dy);
            const bool clicked=hit>=0&&hit<UI_KEY_COUNT;
            if(clicked)key=(size_t)hit;
            if(view.key_selected!=key){view.key_selected=key;dirty=true;}
            if(hit==UI_BACK||((clicked||accept)&&key==UI_KEY_CLOSE)){
                if(cc_help_query_end(help,false)!=CC_SEARCH_KEEP)++view.search_revision;
                audio_play(SOUND_BACK);dirty=true;
            }else if((buttons&VPAD_BUTTON_PLUS)||((clicked||accept)&&(key==UI_KEY_SUBMIT||ui_search_pick(&view,key)))){
                const CcSearchEdit edit=cc_help_query_end(help,true);
                if(edit!=CC_SEARCH_KEEP)++view.search_revision;
                audio_play(edit==CC_SEARCH_APPLY?SOUND_SEARCH:SOUND_BACK);dirty=true;
            }else{
                if((clicked||accept)&&keyboard_edit(&view,key)){audio_play(keyboard_cue(key));dirty=true;}
                if((buttons&VPAD_BUTTON_B)&&keyboard_edit(&view,UI_KEY_ERASE)){audio_play(SOUND_ERASE);dirty=true;}
                if((buttons&VPAD_BUTTON_X)&&keyboard_edit(&view,UI_KEY_SPACE)){audio_play(SOUND_SPACE);dirty=true;}
                if((buttons&VPAD_BUTTON_Y)&&keyboard_edit(&view,UI_KEY_SHIFT)){audio_play(keyboard_cue(UI_KEY_SHIFT));dirty=true;}
                if((buttons&VPAD_BUTTON_STICK_R)&&keyboard_edit(&view,UI_KEY_LAYER)){audio_play(SOUND_KEY);dirty=true;}
            }
        }else if(back){
            if(help->qr)help->qr=false;
            else if(help->article){help->article=0;help->step_page=0;}
            else if(cc_help_query_clear(help))++view.search_revision;
            else {view.settings_page=0;view.settings_selected=UI_HELP_SETTINGS_TILE;}
            audio_play(SOUND_BACK);dirty=true;
        }else if(!help->qr){
            unsigned matches[CC_HELP_ARTICLES];unsigned count=cc_help_results(help,matches);
            cc_help_clamp(help,count);
            if(help->article){
                if(cc_help_qr_available(help->article)&&(hit==UI_HELP_QR||accept)){
                    help->qr=true;audio_play(SOUND_OPEN);dirty=true;
                }else if(hit==UI_HELP_PREV||hit==UI_HELP_NEXT||dx||dy){
                    const int direction=hit==UI_HELP_PREV?-1:hit==UI_HELP_NEXT?1:dx?dx:dy;
                    if(cc_help_turn(help,count,direction)){audio_play(SOUND_KEY);dirty=true;}
                }
            }else{
                if(dy){
                    unsigned limit=2+cc_help_page_rows(count,help->page),old=help->focus;
                    if(dy<0&&help->focus)--help->focus;
                    else if(dy>0&&help->focus<limit)++help->focus;
                    if(old!=help->focus){audio_play(SOUND_KEY);dirty=true;}
                }
                if(hit==UI_HELP_SEARCH||(accept&&help->focus==0)||(buttons&VPAD_BUTTON_X)){
                    cc_help_query_begin(help);view.numeric_keys=false;view.shift_mode=0;view.key_selected=0;
                    view.key_pulse_at=0;view.search_suggestions.count=0;audio_play(SOUND_OPEN);dirty=true;
                }else if(hit==UI_HELP_SCOPE||(help->focus==1&&(dx||accept))){
                    help->title_only=!help->title_only;help->page=0;help->focus=1;
                    cc_help_clamp(help,cc_help_results(help,matches));audio_play(SOUND_KEY);dirty=true;
                }else if(hit==UI_HELP_CAT_PREV||hit==UI_HELP_CAT_NEXT||(help->focus==2&&(dx||accept))){
                    cc_help_category(help,hit==UI_HELP_CAT_PREV||dx<0?-1:1);
                    cc_help_clamp(help,cc_help_results(help,matches));audio_play(SOUND_KEY);dirty=true;
                }else if(hit==UI_HELP_PREV||hit==UI_HELP_NEXT||dx){
                    if(cc_help_turn(help,count,hit==UI_HELP_PREV||dx<0?-1:1)){audio_play(SOUND_KEY);dirty=true;}
                }else{
                    int row=hit<=UI_HELP_ROW0&&hit>UI_HELP_ROW0-CC_HELP_ROWS?UI_HELP_ROW0-hit:
                        accept&&help->focus>=3?(int)help->focus-3:-1;
                    if(row>=0&&(unsigned)row<cc_help_page_rows(count,help->page)){
                        help->focus=(unsigned)row+3;help->article=matches[help->page*CC_HELP_ROWS+(unsigned)row]+1;
                        help->step_page=0;help->qr=false;audio_play(SOUND_OPEN);dirty=true;
                    }
                }
            }
        }
        buttons=0;hit=UI_NONE;
    }
}
