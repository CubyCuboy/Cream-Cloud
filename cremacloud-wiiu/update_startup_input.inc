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
        view.activity!=UI_IDLE||view.update_notes_full||(speed_view()->stage>=SPEED_LATENCY&&speed_view()->stage<=SPEED_UPLOAD)||
        video_status()==VIDEO_PLAYING||video_status()==VIDEO_LOADING||
        view.resting||view.media_detail||view.file_preview||view.online_exporting||view.online_plan_stage||view.rest_controller_menu||view.rest_sleep_prompt||view.transfer.page==TRANSFER_LAN_REVIEW||drive_view()->slot_chooser||view.now_playing||view.concentration.target.kind;
    update_background_pause(update_work||(!network&&!update_ready_probe_active()));
    if((!view.home||view.settings_open||view.update_notice_return[0])&&!view.update_notes_from_offer&&!view.update_layer)
        update_startup_abandon();
    /* A notification opens its exact verified release, or checks metadata
       first. The recovery option is only a selector for the nearest earlier
       verified published release; neither path calls install. */
    if(view.update_notice_request[0]||view.update_previous_request){
        int pending_tap=UI_NONE;
        if(graphics&&ir.visible&&ir.clicked&&!ir.grab_block)pending_tap=ui_touch(ir.x,ir.y,&view);
        if(graphics&&down&&!update_layer_touch&&ui_touch_enabled()){VPADTouchData pt={0};VPADGetTPCalibratedPointEx(VPAD_CHAN_0,VPAD_TP_854X480,&pt,&pad.tpNormal);pending_tap=ui_touch(pt.x,pt.y,&view);}
        if(pad_sample)update_layer_touch=down;
        const bool back=(pad_sample&&(pad.trigger&VPAD_BUTTON_B))||(external_buttons&VPAD_BUTTON_B)||pending_tap==UI_BACK||pending_tap==UI_UPDATE_CANCEL;
        if(back||(!view.update_notice_return[0]&&(!view.settings_open||view.settings_page!=UI_UPDATE_PAGE))){
            if(view.update_notice_started&&update_metadata_active())update_cancel();
            view.update_notice_request[0]=0;view.update_previous_request=view.update_notice_started=false;
            if(update_return_to_notice()){update_layer_drain=down||(ir.visible&&ir.held);touched=false;a_pending=false;}
            dirty=true;goto update_input_finished;
        }
        bool selected=view.update_previous_request?update_select_previous():update_notice_select(view.update_notice_request);
        if(selected){
            view.update_notes_full=!view.update_previous_request&&view.update_notice_notes;
            view.update_notes_current=view.update_confirm=false;view.update_notes_from_offer=false;view.update_scroll=0;
            if(!view.update_notice_return[0])view.settings_selected=0;
            view.update_notice_request[0]=0;view.update_previous_request=view.update_notice_started=false;view.settings_notice[0]=0;
            dirty=true;goto update_input_finished;
        }
        if(view.update_notice_started&&!update_metadata_active()){
            snprintf(view.settings_notice,sizeof(view.settings_notice),"%s",cc_text(CC_TX_NOTICE_VERSION_MISSING));
            view.update_notice_request[0]=0;view.update_previous_request=view.update_notice_started=false;dirty=true;goto update_input_finished;
        }
        if(!view.update_notice_started&&!update_work){
            if(!network)network=start_network(&ac);
            if(!network){snprintf(view.settings_notice,sizeof(view.settings_notice),"%s",cc_text(CC_TX_OFFLINE_CHECK_THE_WII_U_CONNECTION_AND_0965));
                view.update_notice_request[0]=0;view.update_previous_request=false;dirty=true;goto update_input_finished;}
            if(update_check())view.update_notice_started=true;
            else if(!update_metadata_active()){
                snprintf(view.settings_notice,sizeof(view.settings_notice),"%s",cc_text(CC_TX_COULD_NOT_START_SEARCH_0683));
                view.update_notice_request[0]=0;view.update_previous_request=false;dirty=true;goto update_input_finished;}
        }
        const char *state=cc_text(update_work?CC_TX_WAIT_FOR_TASKS_TO_FINISH_BEFORE_EXITIN_0439:CC_TX_NOTICE_VERSION_CHECK);
        if(strcmp(view.settings_notice,state)){snprintf(view.settings_notice,sizeof(view.settings_notice),"%s",state);dirty=true;}
        goto update_input_finished;
    }
    const bool foreground_update=view.settings_open&&view.settings_page==UI_UPDATE_PAGE&&!view.update_layer;
    if(foreground_update&&!update_work&&update_promote_background())dirty=true;
    if(foreground_update&&!view.update_notes_full&&!view.update_notice_return[0]&&!view.alerts_modal&&update_ready_available())update_open_ready();
    if(graphics && update_first_draw && scroll_now>=update_poll_at){
        update_poll_at=scroll_now+1000;
        if(!update_mark_attempted){update_mark_attempted=true;update_mark_foreground_ready();}
        /* Metadata may check in an idle workspace. Present the full-screen
           offer only at a safe home frame, never on top of user work. */
        const bool quiet=!update_work&&!foreground_update&&!view.setup.active&&!view.queue_open&&!view.workspace_nav&&
            !view.alerts_modal&&!view.alerts_motion_closing&&!view.alerts_motion_drain&&!view.offer_open&&!view.offer_pending&&!view.drop_plan&&!view.delete_dialog&&
            !view.target&&!view.update_notice_return[0]&&view.transfer.page==TRANSFER_NONE&&!view.update_layer&&!view.lan_incoming&&
            !down&&!touched&&!external_buttons&&!(ir.visible&&ir.held)&&!(pad_sample&&(pad.hold||pad.trigger));
        bool resumed=false;
        if(update_take_ready_prompt(quiet&&view.home&&!view.settings_open&&!view.gallery&&!view.files_open)){
            view.update_layer=UPDATE_LAYER_READY;view.update_choice=1;view.update_save_error=false;
            update_layer_touch=down;ui_scroll_abort(1);ui_scroll_abort(2);audio_play(SOUND_RESULTS);
            dirty=true;goto update_input_finished;
        }
        if(update_take_prompt(quiet&&view.home&&!view.settings_open&&!view.gallery&&!view.files_open,&resumed)){
            view.update_layer=UPDATE_LAYER_OFFER;view.update_choice=1;view.update_save_error=false;
            update_layer_touch=down;ui_scroll_abort(1);ui_scroll_abort(2);
            if(!resumed)audio_play(SOUND_RESULTS);
            dirty=true;goto update_input_finished;
        }
        update_startup_poll(network,quiet&&!view.toast_started,scroll_now);
    }
    if(view.update_layer==UPDATE_LAYER_OFFER&&(view.offer_pending||view.offer_open||view.lan_incoming||update_work)){
        update_defer_prompt();view.update_layer=0;dirty=true;
    }
    uint32_t keys=(pad_sample?pad.trigger:0)|(ir.visible?(external_buttons&~VPAD_BUTTON_A):external_buttons);
    int tap=UI_NONE;
    const bool settings_update=view.settings_open && view.settings_page==UI_UPDATE_PAGE && !view.queue_open &&
        !view.now_playing && !view.concentration.target.kind && !view.update_notice_return[0] && !view.alerts_modal && !view.offer_open && !view.delete_dialog && !view.update_notes_full && !view.update_confirm;
    if((view.update_layer||settings_update) && !update_ready_fence()){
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
            unsigned count=view.update_layer==UPDATE_LAYER_OFFER?(update_has_selected_notes(update_view())?5u:4u):4u;
            if(view.update_layer==UPDATE_LAYER_READY)count=2u;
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
            if(keys&VPAD_BUTTON_B)act=view.update_layer==UPDATE_LAYER_OFFER||view.update_layer==UPDATE_LAYER_READY?1:2;
            if(act>=0){
                bool ok=true;
                if(view.update_layer==UPDATE_LAYER_READY){
                    if(!act){view.home=false;view.settings_open=true;view.settings_page=UI_UPDATE_PAGE;
                        view.queue_open=view.workspace_nav=view.update_confirm=false;view.settings_notice[0]=0;update_open_ready();}
                    else ok=update_park_ready();
                    view.update_layer=0;
                }else if(view.update_layer==UPDATE_LAYER_OFFER){
                    if(!act||act==4){view.home=false;view.settings_open=true;view.settings_page=UI_UPDATE_PAGE;
                        view.workspace_nav=false;view.update_confirm=false;
                        view.update_notes_current=false;view.update_notes_full=view.update_notes_from_offer=act==4;
                        view.settings_notice[0]=0;view.update_scroll=0;view.settings_selected=0;}
                    if(act!=4)ok=update_offer_action((UpdateOfferAction)act);
                    /* A removable SD failure must not trap the user in the offer. */
                    if(ok||(keys&VPAD_BUTTON_B)){if(!ok)update_startup_abandon();view.update_layer=0;}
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
                    else if(update_legacy_backup_name()[0]){ok=update_enable_legacy_backup();view.update_choice=0;}
                    else{view.update_previous_request=true;view.update_notice_started=false;view.update_layer=0;view.settings_notice[0]=0;ok=true;}
                }
                else view.update_layer=0;
                view.update_save_error=!ok;dirty=true;audio_play(!ok?SOUND_ERROR:act==2?SOUND_BACK:SOUND_ACCEPT);
                if(!view.update_layer){update_layer_drain=down||(ir.visible&&ir.held);touched=false;a_pending=false;}
            }
            goto update_input_finished;
        }
    }
}
