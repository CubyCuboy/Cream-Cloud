/* One catalog for press admission, reveal and revalidation. Commands are the
 * existing UI intents, not a parallel implementation of transfers/deletion. */
#include "concentration.h"
extern bool audio_choose_effect_bank(SoundCue cue,unsigned choice);
extern bool audio_choose_global_effect_bank(unsigned bank);
extern const char *drive_cloud_item_id(size_t index);
extern bool drive_cloud_item_can_trash(size_t index);
extern bool drive_cloud_item_can_rename(size_t index);
static CcFocusHold concentration_touch,concentration_ir,concentration_pad,concentration_external;
static int concentration_external_channel=-1;

static void concentration_add(CcFocusTarget *t,int command,int label,bool enabled){
    if(t->count<CC_FOCUS_MAX)t->actions[t->count++]=(CcFocusAction){command,label,enabled};
}
static CcFocusTarget concentration_target(const UiView *v,int hit,bool key){
    CcFocusTarget t={0};
    if(v->now_playing||v->online_plan_stage||v->rest_controller_menu||v->setup.active||v->workspace_nav||v->queue_open||v->alerts_modal||v->alerts_motion_closing||v->alerts_motion_drain||v->offer_open||v->notch_demo||
       v->drop_plan||v->delete_dialog||v->transfer.page!=TRANSFER_NONE||v->update_layer||v->online_exporting||
       v->file_preview||v->file_delete||v->media_info||v->gallery_full||v->save_search||v->save_panel||v->account_panel||
       (key&&v->saved&&v->save_control)||(key&&v->gallery&&(v->gallery_filter_nav||v->gallery_action_focus))||v->drive_rename_open||v->cloud_account_open||v->cloud_inspect||
       v->lan_ip_open||v->lan_detail_open||v->target||ui_update_sheet(v)||update_view()->phase==UPDATE_READY)return t;
    size_t row=hit>=0?(size_t)hit:SIZE_MAX;
    if(v->resting){
        if(key||hit!=UI_REST_ORDER_OPEN||v->rest_rockola||v->rest_volume_open||v->rest_seek_open||v->rest_order_phase||
            v->rest_display.phase!=REST_DISPLAY_LIVE||!audio_has_tracks()||!audio_music_output_available())return t;
        t.kind=CC_FOCUS_ORDER;t.row=0;t.short_hit=UI_REST_ORDER_OPEN;t.identity=0xCCA1u;
        concentration_add(&t,MUSIC_ORDER_SEQUENTIAL,CC_TX_ORDER_SEQUENTIAL,true);
        concentration_add(&t,MUSIC_ORDER_SHUFFLE,CC_TX_ORDER_SHUFFLE,true);
        concentration_add(&t,MUSIC_ORDER_MANUAL,CC_TX_ORDER_MANUAL,true);
        return t;
    }
    if(v->settings_open){
        if(v->settings_page==2&&!v->cache_page&&(key?v->settings_selected==12:row==12)&&audio_has_tracks()&&audio_music_output_available()){
            t.kind=CC_FOCUS_ORDER;t.row=12;t.short_hit=12;t.identity=0xCCA2u;
            concentration_add(&t,MUSIC_ORDER_SEQUENTIAL,CC_TX_ORDER_SEQUENTIAL,true);
            concentration_add(&t,MUSIC_ORDER_SHUFFLE,CC_TX_ORDER_SHUFFLE,true);
            concentration_add(&t,MUSIC_ORDER_MANUAL,CC_TX_ORDER_MANUAL,true);return t;
        }
        if(v->settings_page!=UI_EFFECTS_PAGE||v->cache_page)return t;
        if(key)row=v->settings_selected;
        if(row<1||row>=2+SOUND_REST_POUR)return t;
        t.kind=CC_FOCUS_EFFECT;t.row=row;t.identity=row+1;
        if(row==1){for(unsigned i=0;i<4;++i)concentration_add(&t,(int)i,(int)i+1,true);}
        else for(unsigned i=0;i<AUDIO_EFFECT_CHOICE_COUNT;++i)concentration_add(&t,(int)i,(int)i,true);
    }else if(v->files_open&&!v->file_storage&&(!key||!v->file_storage_focus)){
        const BrowserView *b=file_browser_view();if(key)row=v->files_selected;
        if(b->loading||row>=b->count)return t;
        const BrowserEntry *e=&b->entries[row];
        t.kind=CC_FOCUS_FILE;t.row=row;t.identity=cc_focus_number(cc_focus_number(cc_focus_hash(cc_focus_hash(0,b->path),e->name),e->date),e->size);
        t.identity=cc_focus_number(t.identity,e->kind|(e->folder?256:0));if(snprintf(t.stable,sizeof(t.stable),"%s/%s",b->path,e->name)>=(int)sizeof(t.stable))return (CcFocusTarget){0};snprintf(t.title,sizeof(t.title),"%.159s",e->name);
        concentration_add(&t,UI_FILES_OPEN,CC_TX_OPEN_0119,file_browser_entry_openable(e));
        concentration_add(&t,UI_FILES_DELETE,CC_TX_DELETE_0217,e->removable&&!drive_view()->busy&&!lan_transfer_active());
    }else if(v->gallery&&!v->media_detail&&!v->media_multi&&!media_folder_view()){
        if(key)row=media_selected();if(media_loading()||row>=media_count())return t;
        const MediaItem *m=media_item(row);if(!m||!m->path[0])return t;
        t.kind=CC_FOCUS_MEDIA;t.row=row;t.identity=cc_focus_number(cc_focus_number(cc_focus_hash(cc_focus_hash(0,m->path),m->drc_path),m->date),m->bytes);
        snprintf(t.title,sizeof(t.title),"%.159s",m->name);snprintf(t.stable,sizeof(t.stable),"%s",m->path);
        concentration_add(&t,(int)row,CC_TX_OPEN_0119,true);
        concentration_add(&t,UI_MEDIA_INFO,CC_TX_DETAILS_0368,true);
        concentration_add(&t,UI_MEDIA_MARK,CC_TX_MARK_0594,true);
        concentration_add(&t,UI_MEDIA_SEND,CC_TX_CHOOSE_LAN_DESTINATION_0394,true);
        concentration_add(&t,UI_MEDIA_CLOUD,CC_TX_UPLOAD_TO_CLOUD_1004,drive_view()->linked&&!drive_view()->busy&&!drive_view()->transfer);
        concentration_add(&t,UI_MEDIA_TRASH,CC_TX_DELETE_0217,!drive_view()->transfer);
    }else if(v->cloud&&v->cloud_workspace&&drive_view()->page==DRIVE_CLOUD){
        const DriveView *d=drive_view();if(key){if(v->cloud_column!=CLOUD_FOCUS_FILES)return t;row=d->selected;}
        if(d->busy||d->transfer||!d->linked||d->list_error||d->auth_error||drive_cloud_loading()||ui_cloud_entrance_active(v)||row>=d->count)return t;
        const char *id=drive_cloud_item_id(row);if(!id||!*id)return t;
        t.kind=CC_FOCUS_CLOUD;t.row=row;t.identity=cc_focus_hash(0,id);snprintf(t.stable,sizeof(t.stable),"%s",id);snprintf(t.title,sizeof(t.title),"%.159s",d->files[row]);
        const unsigned kind=d->kinds[row];
        concentration_add(&t,UI_DRIVE,kind==DRIVE_FOLDER||kind==DRIVE_SAVE_FOLDER?CC_TX_OPEN_0119:CC_TX_DOWNLOAD_0356,kind!=DRIVE_FILE);
        concentration_add(&t,UI_CLOUD_INSPECT,CC_TX_DETAILS_0368,true);
        concentration_add(&t,UI_DRIVE_RENAME,CC_TX_RENAME_0879,!drive_cloud_media()&&drive_cloud_item_can_rename(row));
        concentration_add(&t,UI_DRIVE_TRASH,CC_TX_TRASH_0742,drive_cloud_item_can_trash(row));
    }else if(v->connections_open&&!v->target){
        if(key){if(v->lan_action)return t;row=v->connection_selected;}
        if(row>=v->connection_count)return t; /* discovered, disconnected rows have only Connect */
        const LanServer *p=&v->connections[row].device;
        t.kind=CC_FOCUS_PEER;t.row=row;t.identity=cc_focus_number(cc_focus_number(cc_focus_hash(cc_focus_hash(0,p->host),p->name),p->port),v->connections[row].connected_since);snprintf(t.stable,sizeof(t.stable),"%s:%u/%s",p->host,p->port,p->name);
        snprintf(t.title,sizeof(t.title),"%.159s",p->name);
        concentration_add(&t,(int)row,CC_TX_DETAILS_0368,true);
        concentration_add(&t,UI_TEST_LINK,CC_TX_A_TEST_CONNECTION_0077,true);
        concentration_add(&t,UI_LAN_PEER_IP0,CC_TX_SHOW_IP_1046,!v->lan_private_ips);
        concentration_add(&t,UI_DROP_LINK,CC_TX_DISCONNECT_DEVICE_0360,true);
    }else if(v->saved&&!v->multi&&(!v->account_games||(!v->save_detail&&!v->save_accounts))&&!saves_loading()&&!saves_filter_busy()){
        if(v->save_accounts){
            uint32_t ids[12];char names[12][64];size_t n=saves_accounts(ids,names);
            if(key)row=v->account_selected;if(row>=n)return t;
            t.kind=CC_FOCUS_ACCOUNT;t.row=row;t.identity=cc_focus_number(cc_focus_hash(0,names[row]),ids[row]);
            snprintf(t.title,sizeof(t.title),"%.159s",names[row]);
            concentration_add(&t,UI_TRANSFER,CC_TX_ACCOUNT_ACTIONS_0124,true);
            concentration_add(&t,UI_ACCOUNT_FAVORITE,saves_favorite_account()==ids[row]?CC_TX_REMOVE_FROM_FAVORITES_0823:CC_TX_ADD_TO_FAVORITES_0487,true);
        }else if(v->save_detail){
            if(key)row=v->profile_selected;uint32_t id=0;const char *name=NULL;
            if(row>=saves_profile_count()||!saves_export_profile(row,&id,&name))return t;
            const SaveItem *p=saves_profile(row);if(!p)return t;
            t.kind=CC_FOCUS_PROFILE;t.row=row;t.identity=cc_focus_number(cc_focus_hash(0,p->name),id);
            SaveExport game={0};if(!saves_export_info(v->game_selected,&game))return (CcFocusTarget){0};t.identity=cc_focus_number(t.identity,game.title_id^(game.usb?1ull<<63:0));
            snprintf(t.title,sizeof(t.title),"%.159s",p->name);
            concentration_add(&t,UI_TRANSFER,CC_TX_COPY_AND_SEND_0322,true);
            concentration_add(&t,UI_MARK,CC_TX_MARK_0594,true);
            concentration_add(&t,UI_PROFILE_BACKUP,CC_TX_BACKUP_ACTIONS_0127,id!=0);
        }else {
            if(key)row=v->game_selected;SaveExport s={0};if(row>=saves_game_count()||!saves_export_info(row,&s))return t;
            t.kind=CC_FOCUS_GAME;t.row=row;t.identity=cc_focus_number(cc_focus_number(cc_focus_hash(0,s.game),s.title_id),s.usb);
            snprintf(t.title,sizeof(t.title),"%.159s",s.game);
            for(unsigned layer=0;layer<SAVE_CONTEXT_LAYERS;++layer){
                const int *actions;unsigned count=ui_save_actions(layer,&actions);
                for(unsigned i=0;i<count;++i){
                    UiSaveAction a=ui_save_action(row,actions[i],v->account_games);
                    concentration_add(&t,a.command,(int)a.label,a.enabled);
                }
            }
        }
    }
    t.short_hit=(int)t.row;return t;
}
static CcFocusTarget concentration_revalidate(const UiView *v,CcFocusTarget original){
    CcFocusTarget current=concentration_target(v,original.short_hit,false);
    if(!cc_focus_same(original,current))return (CcFocusTarget){0};return current;
}
static bool concentration_open_source(UiView *v,CcFocusTarget t,CcFocusRect r,uint64_t now){
    if(v->concentration.target.kind||!cc_focus_available(t)||r.w<8||r.h<8)return false;
    v->concentration=(CcFocusModal){.target=t,.source=r,.opened=now,.wait_first_paint=true};
    if(t.kind==CC_FOCUS_EFFECT)v->concentration.selected=t.row==1?audio_effect_bank():audio_effect_choice((SoundCue)(t.row-2));
    else if(t.kind==CC_FOCUS_ORDER)v->concentration.selected=(unsigned)audio_music_order();
    else if(!t.actions[0].enabled)v->concentration.selected=cc_focus_step(t,0,1);
    ui_scroll_abort(1);ui_scroll_abort(2);audio_play(SOUND_OPEN);return true;
}
static bool concentration_open(UiView *v,CcFocusTarget t,int x,int y,uint64_t now){
    CcFocusRect r={0};if(!ui_concentration_rect(v,t.short_hit,x,y,&r))return false;
    return concentration_open_source(v,t,r,now);
}
static unsigned concentration_poll(UiView *v,CcFocusHold *h,CcFocusTarget t,bool begin,bool down,bool blocked,int x,int y,uint64_t now,bool *dirty){
    const bool start=!h->active&&begin&&down&&cc_focus_available(t);
    CcFocusRect source={0};
    if(start&&!blocked)(void)ui_concentration_rect(v,t.short_hit,x,y,&source);
    /* Lock identity and actual rectangle at contact start, not a later transient
       scroll-hit or IR jitter sample. Genuine drag/chord/lost contact cancels. */
    if(h->active){
        t=concentration_revalidate(v,h->target);
        if(x>=0&&h->source.w>0){
            CcFocusRect safe={h->source.x-4,h->source.y-4,h->source.w+8,h->source.h+8};
            if(!cc_focus_contains(safe,x,y))blocked=true;
        }
    }
    unsigned result=cc_focus_hold(h,t,begin,down,blocked||v->concentration.target.kind,x,y,now);
    if(start&&h->active){h->source=source;h->slop=h==&concentration_ir?CC_FOCUS_IR_SLOP:CC_FOCUS_SLOP;}
    if(result==CC_FOCUS_LONG){
        if(concentration_open_source(v,h->target,h->source,now))*dirty=true;
        else h->consumed=true; /* Never leak a failed long press as a short action. */
    }
    return result;
}
static bool concentration_execute(UiView *v,unsigned choice,int *hit){
    CcFocusModal *m=&v->concentration;CcFocusTarget t=concentration_revalidate(v,m->target);
    if(!t.kind||choice>=t.count||!t.actions[choice].enabled||m->target.actions[choice].command!=t.actions[choice].command)return false;
    const int action=t.actions[choice].command;
    if(t.kind==CC_FOCUS_EFFECT){
        bool accepted=t.row==1?audio_choose_global_effect_bank((unsigned)action):audio_choose_effect_bank((SoundCue)(t.row-2),(unsigned)action);
        if(t.row!=1)audio_preview_cue((SoundCue)(t.row-2));
        else audio_preview_cue(SOUND_MOVE);
        m->selected=t.row==1?audio_effect_bank():audio_effect_choice((SoundCue)(t.row-2));
        if(!accepted&&m->selected!=choice)audio_play(SOUND_ERROR);return true;
    }
    if(t.kind==CC_FOCUS_ORDER){
        const bool saved=audio_set_music_order((MusicOrder)action);
        if(!saved){char *notice=v->resting?v->rest_music_notice:v->settings_notice;
            size_t capacity=v->resting?sizeof(v->rest_music_notice):sizeof(v->settings_notice);
            snprintf(notice,capacity,"%s",cc_text(CC_TX_COULD_NOT_SAVE_PREFERENCE_0677));}
        audio_play(saved?SOUND_TAB:SOUND_ERROR);v->concentration=(CcFocusModal){0};return true;
    }
    v->concentration=(CcFocusModal){0};
    switch(t.kind){
        case CC_FOCUS_GAME:v->game_selected=t.row;v->save_control=0;
            /* Enter the same contextual action dispatch at its real layer and
               focused row. Parent return therefore preserves the true action. */
            v->save_panel=true;v->save_panel_start=OSGetSystemTime();v->save_panel_choice=v->save_panel_layer=0;
            for(unsigned layer=0;layer<SAVE_CONTEXT_LAYERS;++layer){
                const int *commands;unsigned n=ui_save_actions(layer,&commands);
                for(unsigned j=0;j<n;++j)if(commands[j]==action){v->save_panel_layer=layer;v->save_panel_choice=j;}
            }
            break;
        case CC_FOCUS_PROFILE:v->profile_selected=t.row;break;
        case CC_FOCUS_ACCOUNT:v->account_selected=t.row;v->account_favorite_pending=false;break;
        case CC_FOCUS_MEDIA:media_select(t.row);break;
        case CC_FOCUS_CLOUD:drive_choose(t.row);v->cloud_column=CLOUD_FOCUS_FILES;break;
        case CC_FOCUS_FILE:v->files_selected=t.row;v->file_storage_focus=false;break;
        case CC_FOCUS_PEER:v->connection_selected=t.row;v->lan_action=0;break;
        default:return false;
    }
    *hit=action==UI_LAN_PEER_IP0?UI_LAN_PEER_IP0-(int)(t.row%6):action;
    return true;
}

static CcFocusClick focus_touch_click,focus_ir_click;
static int concentration_click(CcFocusClick *c,const UiView *v,bool begin,bool down,bool blocked,int x,int y){
    const uint64_t modal=v->concentration.target.kind?(v->concentration.opened?v->concentration.opened:1):0;
    return cc_focus_click(c,modal,begin,down,blocked,x,y,modal?ui_touch(x,y,v):UI_NONE,UI_NONE);
}
