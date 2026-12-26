        if(view.settings_open&&!view.cache_page&&view.settings_page==UI_DIAGNOSTICS_PAGE&&
           !view.queue_open&&!view.offer_open&&!view.alerts_modal&&!view.workspace_nav&&!view.resting&&!view.diagnostics.capture){
            bool changed=false;
            if(hit==UI_BACK||(buttons&VPAD_BUTTON_B)){
                view.settings_page=0;view.settings_selected=UI_DIAGNOSTICS_SETTINGS_TILE;view.settings_notice[0]=0;
                ui_settings_reveal(&view);audio_play(SOUND_BACK);changed=true;
            }else{
                unsigned i=(unsigned)view.settings_selected;
                if(i>=CC_DIAG_ACTIONS)i=0;
                if(buttons&VPAD_BUTTON_UP)i%=2;
                if(buttons&VPAD_BUTTON_DOWN)i=i%2+2;
                if(buttons&VPAD_BUTTON_LEFT)i&=~1u;
                if(buttons&VPAD_BUTTON_RIGHT)i|=1u;
                if(hit>=0&&hit<CC_DIAG_ACTIONS)i=(unsigned)hit;
                if(i!=view.settings_selected){view.settings_selected=i;changed=true;}
                if((hit>=0&&hit<CC_DIAG_ACTIONS)||(buttons&VPAD_BUTTON_A)){
                    view.settings_notice[0]=0;
                    if(i==CC_DIAG_KEYS){
                        view.diagnostics.capture=true;view.diagnostics.escape_since=0;
                        a_pending=gallery_a_pending=false;ir_hold_target=UI_NONE;ir_defer=false;
                        audio_play(SOUND_OPEN);
                    }else if(i==CC_DIAG_VIBRATE){
                        const int channel=active_controller_channel;
                        const bool live=active_controller_kind==CC_PAD_GAMEPAD?
                            cc_diag_fresh(gamepad_seen,controller_now,2500)&&error!=VPAD_READ_INVALID_CONTROLLER&&!rest_lcd_owned:
                            channel>=0&&channel<4&&active_controller_kind!=CC_PAD_UNKNOWN&&cc_diag_fresh(external_seen[channel],controller_now,2500)&&!pad_notices[channel].missing;
                        static const uint8_t pulse[]={0xff,0xf0};
                        if(live&&audio_level(2)>0){controller_rumble_pulse(pulse,12,(unsigned)audio_level(2));
                            snprintf(view.settings_notice,sizeof(view.settings_notice),"%s",cc_text(CC_TX_DIAG_VIB_SENT));}
                        else snprintf(view.settings_notice,sizeof(view.settings_notice),"%s",cc_text(CC_TX_DIAG_VIB_UNAVAILABLE));
                    }else if(i==CC_DIAG_NETWORK){
                        view.diagnostics.speed_return=true;view.settings_page=12;view.settings_selected=0;
                        speed_open(sd?WHBGetSdCardMountPath():NULL);lan_network_info(&view.lan_network);audio_play(SOUND_OPEN);
                    }else if(i==CC_DIAG_DRIVE){
                        if(!drive_diagnostic_start())snprintf(view.settings_notice,sizeof(view.settings_notice),"%s",cc_text(drive_view()->linked?CC_TX_DIAG_DRIVE_BUSY:CC_TX_DIAG_DRIVE_UNLINKED));
                        else audio_play(SOUND_START);
                    }
                    changed=true;
                }
            }
            if(changed){dirty=true;buttons=0;hit=UI_NONE;}
        }
