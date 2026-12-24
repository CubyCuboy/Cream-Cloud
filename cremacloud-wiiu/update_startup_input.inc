/* Only the foreground loop owns this policy. The query merely fetches GitHub
 * metadata; installing remains a separate, explicit in-app confirmation. */
{
    bool down=pad_sample && pad.tpNormal.touched!=0;
    if(update_layer_drain){
        if(pad_sample&&!down && !(ir.visible&&ir.held))update_layer_drain=false;
        else if((pad_sample&&down)||(ir.visible&&ir.held)){view.controller_pointer=ir;goto update_input_finished;}
        else if(!pad_sample&&!ir.visible)update_layer_drain=false;
    }
    const bool update_work=drive_view()->busy||drive_view()->restoring||
        lan_transfer_active()||send_queue_busy()||media_work_active()||media_loading()||
        file_browser_view()->loading||file_browser_view()->scanning||saves_background_busy()||
        audio_picker_busy()||audio_picker_scanning()||discovery.started||link_job.active||online_job.active||
        view.activity!=UI_IDLE||(speed_view()->stage>=SPEED_LATENCY&&speed_view()->stage<=SPEED_UPLOAD)||
        video_status()==VIDEO_PLAYING||video_status()==VIDEO_LOADING||
        view.resting||view.media_detail||view.file_preview||view.online_exporting||view.online_plan_stage||view.rest_controller_menu||view.now_playing||view.concentration.target.kind;
    update_background_pause(update_work||!network);
    const bool foreground_update=view.settings_open&&view.settings_page==UI_UPDATE_PAGE&&!view.update_layer;
    if(foreground_update&&!update_work&&update_promote_background())dirty=true;
    if(graphics && update_first_draw && scroll_now>=update_poll_at){
        update_poll_at=scroll_now+1000;
        if(!update_mark_attempted){update_mark_attempted=true;update_mark_foreground_ready();}
        /* Metadata may check in an idle workspace. Present the full-screen
           offer only at a safe home frame, never on top of user work. */
        const bool quiet=!update_work&&!foreground_update&&!view.setup.active&&!view.queue_open&&!view.workspace_nav&&
            !view.alerts_modal&&!view.offer_open&&!view.offer_pending&&!view.drop_plan&&!view.delete_dialog&&
            !view.target&&!view.toast_started&&view.transfer.page==TRANSFER_NONE&&!view.update_layer&&!view.lan_incoming&&
            !down&&!touched&&!external_buttons&&!(ir.visible&&ir.held)&&!(pad_sample&&(pad.hold||pad.trigger));
        bool resumed=false;
        if(update_take_prompt(quiet&&view.home&&!view.settings_open&&!view.gallery&&!view.files_open,&resumed)){
            view.update_layer=UPDATE_LAYER_OFFER;view.update_choice=1;view.update_save_error=false;
            update_layer_touch=down;ui_scroll_abort(1);ui_scroll_abort(2);
            if(!resumed)audio_play(SOUND_RESULTS);
            dirty=true;goto update_input_finished;
        }
        update_startup_poll(network,quiet,scroll_now);
    }
    if(view.update_layer==UPDATE_LAYER_OFFER&&(view.offer_pending||view.offer_open||view.lan_incoming||update_work)){
        update_defer_prompt();view.update_layer=0;dirty=true;
    }
    uint32_t keys=(pad_sample?pad.trigger:0)|(ir.visible?(external_buttons&~VPAD_BUTTON_A):external_buttons);
    int tap=UI_NONE;
    const bool settings_update=view.settings_open && view.settings_page==UI_UPDATE_PAGE && !view.queue_open &&
        !view.now_playing && !view.concentration.target.kind && !view.alerts_modal && !view.offer_open && !view.delete_dialog && !view.update_notes_full && !view.update_confirm;
    if((view.update_layer||settings_update) && update_view()->phase!=UPDATE_READY){
        if(graphics&&ir.visible&&ir.clicked&&!ir.grab_block)tap=ui_touch(ir.x,ir.y,&view);
        if(graphics&&down&&!update_layer_touch&&ui_touch_enabled()){
            VPADTouchData pt={0};VPADGetTPCalibratedPointEx(VPAD_CHAN_0,VPAD_TP_854X480,&pt,&pad.tpNormal);
            tap=ui_touch(pt.x,pt.y,&view);
        }
        if(pad_sample)update_layer_touch=down;
        if(!view.update_layer && settings_update && !update_staging(update_view()->phase) && update_view()->phase!=UPDATE_CHECKING &&
             ((keys&VPAD_BUTTON_Y)||tap==UI_UP_DIAG)){
            update_find_legacy_backup();view.update_layer=UPDATE_LAYER_DIAGNOSTICS;view.update_choice=0;
            view.update_save_error=false;audio_play(SOUND_OPEN);dirty=true;goto update_input_finished;
        }
        if(view.update_layer){
            /* This modal exits before the regular controller-selection pass.
               Keep its key hints current on the physical controller used. */
            bool remote_hint=view.wiimote_control;
            if(pad_sample&&(pad.trigger||down))remote_hint=false;
            else if(external_action_channel>=0 && external_action_channel<4)
                remote_hint=external_battery[external_action_channel].kind==CC_PAD_REMOTE;
            else if(ir.visible&&(ir.clicked||!view.controller_pointer.visible||
                ir.x!=view.controller_pointer.x||ir.y!=view.controller_pointer.y))remote_hint=true;
            if(remote_hint!=view.wiimote_control){view.wiimote_control=remote_hint;dirty=true;}
            view.controller_pointer=ir;
            unsigned count=view.update_layer==UPDATE_LAYER_OFFER?(update_has_selected_notes(update_view())?5u:4u):(update_recovery_available()||update_legacy_backup_name()[0])?4u:3u;
            if(view.update_layer==UPDATE_LAYER_RECOVERY)count=4u;
            unsigned old=view.update_choice;
            if(keys&VPAD_BUTTON_RIGHT)view.update_choice=(view.update_choice+1)%count;
            else if(keys&VPAD_BUTTON_LEFT)view.update_choice=(view.update_choice+count-1)%count;
            else if(keys&(VPAD_BUTTON_UP|VPAD_BUTTON_DOWN))view.update_choice=(view.update_choice+2)%count;
            if(view.update_layer==UPDATE_LAYER_RECOVERY && view.update_choice<2)view.update_choice=2;
            if(old!=view.update_choice){audio_play(SOUND_MOVE);dirty=true;}
            int act=tap<=UI_UP_ACTION0&&tap>UI_UP_ACTION0-(int)count?UI_UP_ACTION0-tap:-1;
            if((keys&VPAD_BUTTON_A)&&act<0)act=(int)view.update_choice;
            /* The detected offer addresses the same selected notes with R
               (physical Remote 2) or an explicit pointer/touch tile. */
            if(view.update_layer==UPDATE_LAYER_OFFER && count==5 && (keys&VPAD_BUTTON_R))act=4;
            if(keys&VPAD_BUTTON_B)act=view.update_layer==UPDATE_LAYER_OFFER?1:2;
            if(act>=0){
                bool ok=true;
                if(view.update_layer==UPDATE_LAYER_OFFER){
                    if(!act||act==4){view.home=false;view.settings_open=true;view.settings_page=UI_UPDATE_PAGE;
                        view.workspace_nav=false;view.update_confirm=false;
                        view.update_notes_current=false;view.update_notes_full=view.update_notes_from_offer=act==4;
                        view.settings_notice[0]=0;view.update_scroll=0;view.settings_selected=0;}
                    if(act!=4)ok=update_offer_action((UpdateOfferAction)act);
                    /* A removable SD failure must not trap the user in the offer. */
                    if(ok||(keys&VPAD_BUTTON_B))view.update_layer=0;
                }else if(view.update_layer==UPDATE_LAYER_RECOVERY){
                    if(act==3){
                        if(!network)network=start_network(&ac);
                        ok=network&&update_recovery_prepare();
                        if(ok){view.update_layer=0;view.settings_notice[0]=0;}
                    }else view.update_layer=UPDATE_LAYER_DIAGNOSTICS;
                }else if(act==0)ok=update_set_automatic(!update_policy()->automatic);
                else if(act==1){
                    if(!network)network=start_network(&ac);
                    ok=network&&update_check();
                    if(ok){view.settings_notice[0]=0;view.update_layer=0;}
                    else if(!network){view.update_layer=0;snprintf(view.settings_notice,sizeof(view.settings_notice),"%s",cc_text(CC_TX_OFFLINE_CHECK_THE_WII_U_CONNECTION_AND_0965));}
                }else if(act==3){
                    if(update_recovery_available()){view.update_layer=UPDATE_LAYER_RECOVERY;view.update_choice=2;}
                    else{ok=update_enable_legacy_backup();view.update_choice=0;}
                }
                else view.update_layer=0;
                view.update_save_error=!ok;dirty=true;audio_play(!ok?SOUND_ERROR:act==2?SOUND_BACK:SOUND_ACCEPT);
                if(!view.update_layer){update_layer_drain=down||(ir.visible&&ir.held);touched=false;a_pending=false;}
            }
            goto update_input_finished;
        }
    }
}
