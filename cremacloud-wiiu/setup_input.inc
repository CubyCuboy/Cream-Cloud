/* Input fence: while first-run setup is active, only system HOME and wizard controls
   participate. LAN/renderer/Drive polling continue through the normal frame tail. */
if(view.setup.active){
    SetupWizard *w=&view.setup;
    ui_setup_refresh_notices(&w->prefs);
    view.controller_pointer=ir;const uint64_t ms=OSTicksToMilliseconds(OSGetSystemTime());
    bool down=pad_sample && pad.tpNormal.touched,was_down=w->contact;
    const bool scroll_page=w->step==SETUP_CONTROLS||w->step==SETUP_APPEARANCE;
    int choice=UI_NONE;unsigned keys=(pad_sample?pad.trigger:0)|(ir.visible?external_buttons&~VPAD_BUTTON_A:external_buttons);
    const uint32_t arrows=VPAD_BUTTON_UP|VPAD_BUTTON_DOWN|VPAD_BUTTON_LEFT|VPAD_BUTTON_RIGHT;
    if(pad_sample){
        const uint32_t stick=stick_navigation(pad.leftStick.x,pad.leftStick.y,&setup_stick);
        uint32_t held=(pad.hold&~pad.release)&arrows;
        if(!held){held=setup_stick;keys|=stick;}
        keys|=nav_repeat(&setup_nav_repeat,held,keys,ms,true);
    }
    if(ui_scroll_frame(&view,ms,!!(keys&arrows)&&!w->scroll_grip))dirty=true;
    VPADTouchData point={0};
    if(down&&ui_touch_enabled())VPADGetTPCalibratedPointEx(VPAD_CHAN_0,VPAD_TP_854X480,&point,&pad.tpNormal);
    if(scroll_page){
        if(down&&!was_down&&ui_touch_enabled()){
            w->tap_choice=ui_touch(point.x,point.y,&view);
            if(ui_scroll_at(&view,point.x,point.y)&&ui_scroll_begin(&view,1,point.x,point.y,ms)){
                w->scroll_source=1;w->scroll_grip=true;
            }else choice=w->tap_choice;
        }
        if(w->scroll_source==1){
            if(down)ui_scroll_drag(1,point.x,point.y,ms);
            else if(pad_sample){
                bool dragged=ui_scroll_release(1,ms,w->prefs.reduce);
                if(!dragged)choice=w->tap_choice;
                w->scroll_source=0;w->scroll_grip=false;w->tap_choice=UI_NONE;ui_setup_scroll_sync(&view);
            }
        }
        if(!down&&ir.visible){
            if(ir.grabbing&&ir.grab_block){
                if(w->scroll_source!=2){
                    w->tap_choice=UI_NONE;
                    if(ui_scroll_begin(&view,2,ir.x,ir.y,ms)){w->scroll_source=2;w->scroll_grip=true;}
                }
            }else if(ir.clicked&&!ir.grab_block&&!w->scroll_source){
                w->tap_choice=ui_touch(ir.x,ir.y,&view);
                if(ui_scroll_handle_at(&view,ir.x,ir.y)&&ui_scroll_begin(&view,2,ir.x,ir.y,ms)){
                    w->scroll_source=2;w->scroll_grip=true;w->tap_choice=UI_NONE;
                }else if(ui_scroll_at(&view,ir.x,ir.y))w->scroll_source=3; /* A-only tap; wait for chord */
                else {choice=w->tap_choice;w->tap_choice=UI_NONE;}
            }
            if(w->scroll_source==2){
                if(ir.grabbing||ir.held){
                    ui_scroll_lock_pointer(2,&ir.x,&ir.y);ui_scroll_drag(2,ir.x,ir.y,ms);
                    view.controller_pointer=ir;view.controller_pointer.grabbing=true;
                }else if(!ir.grab_block){
                    ui_scroll_release(2,ms,w->prefs.reduce);w->scroll_source=0;w->scroll_grip=false;ui_setup_scroll_sync(&view);
                }
            }else if(w->scroll_source==3){
                if(ir.grab_block){w->scroll_source=0;w->tap_choice=UI_NONE;}
                else if(!ir.held){
                    /* The released target must still be visible under the
                       cursor, not a different row reached during kinetic scroll. */
                    const int current=ui_touch(ir.x,ir.y,&view);
                    if(current==w->tap_choice)choice=current;
                    w->tap_choice=UI_NONE;w->scroll_source=0;
                }
            }
        }else if(w->scroll_source>=2){
            if(w->scroll_source==2)ui_scroll_abort(2);
            w->scroll_source=0;w->scroll_grip=false;w->tap_choice=UI_NONE;
        }
        if(w->scroll_source||ir.grab_block)keys&=~(VPAD_BUTTON_A|VPAD_BUTTON_B);
        if(w->scroll_grip){dirty|=ui_scroll_draw_due(ms);if(pad_sample)w->contact=down;goto update_input_finished;}
    }else{
        if(ir.visible&&ir.clicked&&!ir.grab_block)choice=ui_touch(ir.x,ir.y,&view);
        if(down&&!was_down&&ui_touch_enabled())choice=ui_touch(point.x,point.y,&view);
    }
    if(pad_sample)w->contact=down;
    const char *mount=sd?WHBGetSdCardMountPath():NULL;
    if(w->step==SETUP_WELCOME){
        unsigned frame=w->prefs.reduce?17:(unsigned)((ms-w->welcome_at)/37);
        if(frame>17)frame=17;
        if(w->welcome_frame!=frame){w->welcome_frame=frame;dirty=true;}
        if(ms-w->welcome_at>=(w->prefs.reduce?230u:830u) && !w->contact && !(ir.visible && ir.held) && !(pad_sample && pad.hold&VPAD_BUTTON_A)){
            w->active=false;view.settings_notice[0]=0;dirty=true;ui_settings_reveal(&view);
        }
        goto update_input_finished;
    }
    bool changed=false;unsigned n=setup_rows(w->step),previous_step=w->step;
    /* Remote +/- were translated to L/R by the wizard-specific physical
       ingress. Shoulders operate pages; all four arrows move actual focus.
       Review always requires an explicit A or a tap, never next-page. */
    const unsigned page_keys=keys&(VPAD_BUTTON_L|VPAD_BUTTON_R);
    if(choice==UI_NONE&&page_keys){
        keys&=~(arrows|VPAD_BUTTON_A);
        if(page_keys==VPAD_BUTTON_L&&w->step)choice=(int)n+1;
        else if(page_keys==VPAD_BUTTON_R&&w->step<SETUP_PAGES-1)choice=(int)n;
    }else if(choice==UI_NONE&&(keys&arrows)){
        const int dx=!!(keys&VPAD_BUTTON_RIGHT)-!!(keys&VPAD_BUTTON_LEFT);
        const int dy=!!(keys&VPAD_BUTTON_DOWN)-!!(keys&VPAD_BUTTON_UP);
        const unsigned next=ui_setup_move(w,dx,dy);
        if(next!=w->focus){w->focus=next;audio_play(SOUND_KEY);dirty=true;}
    }
    if(keys&VPAD_BUTTON_B){
        if(!w->first){setup_lan_cancel();(void)drive_setup_finish(false);w->active=false;view.settings_notice[0]=0;audio_play(SOUND_BACK);dirty=true;goto update_input_finished;}
        if(w->step){w->step--;w->focus=0;w->control_scroll=w->appearance_scroll=0;w->scroll_grip=false;w->scroll_source=0;w->tap_choice=UI_NONE;changed=true;}
    }else if(choice>=0 || (keys&VPAD_BUTTON_A)){
        unsigned i=choice>=0?(unsigned)choice:w->focus;w->focus=i;dirty=true;
        if(i<n){
            if(w->step==SETUP_DRIVE&&i==0){const DriveView *d=drive_view();
                if(!drive_setup_ready()&&!d->pending&&!d->busy){w->auth_attempt=true;w->error=mount && drive_setup_begin()?0:3;audio_play(w->error?SOUND_ERROR:SOUND_OPEN);}
            }else if(w->step==SETUP_LAN){
                setup_lan_choose(w,i,&network,&ac);dirty=true;
            }else if(w->step==SETUP_REVIEW){
                w->step=i;w->focus=0;w->control_scroll=w->appearance_scroll=0;changed=true;audio_play(SOUND_OPEN);
            }else if(w->step==SETUP_CONTROLS&&control_document_order[i]==CONTROL_TOUCH_OPTION&&
                !(down||was_down||((pad_sample)&&(pad.trigger&VPAD_BUTTON_A)))){
                audio_play(SOUND_KEY);
            }else {changed=setup_edit(w,i,1);audio_play(SOUND_KEY);}
        }else if(i==n){
            if(w->step==SETUP_PAGES-1){
                /* Reapply the persisted draft if an interrupted first-run commit is retried.
                   No staged option changes the application's settings merely by previewing it. */
                setup_lan_cancel();
                bool ok=ui_setup_apply(mount,w->prefs);
                bool lang_ok=cc_language_set((CcLanguageMode)w->prefs.lang);
                bool lan_ok=lan_save_connection_prefs(w->prefs.private_ips!=0,w->prefs.live!=0);
                view.lan_private_ips=w->prefs.private_ips!=0;view.lan_live_status=w->prefs.live!=0;
                if(view.lan_private_ips){view.lan_show_ip=view.dock_show_ip=view.lan_rules_show_ip=false;
                    view.lan_peer_ip_host[0]=0;view.lan_peer_ip_port=0;memset(view.activity_ips,0,sizeof view.activity_ips);}
                if(!mount || (ok && lang_ok && lan_ok && drive_setup_finish(true) && setup_store(mount,w,true))){
                    w->step=SETUP_WELCOME;w->welcome_at=ms;w->welcome_frame=0;w->error=0;audio_play(SOUND_SUCCESS);
                }else{w->error=1;audio_play(SOUND_ERROR);}
            }else{++w->step;w->focus=w->step==SETUP_REVIEW?setup_rows(SETUP_REVIEW):0;w->control_scroll=w->appearance_scroll=0;w->scroll_grip=false;w->scroll_source=0;w->tap_choice=UI_NONE;changed=true;audio_play(SOUND_OPEN);}
        }else if(i==n+1 && w->step){--w->step;w->focus=0;w->control_scroll=w->appearance_scroll=0;w->scroll_grip=false;w->scroll_source=0;w->tap_choice=UI_NONE;changed=true;audio_play(SOUND_BACK);}
        else if(!w->first){setup_lan_cancel();(void)drive_setup_finish(false);w->active=false;audio_play(SOUND_BACK);}
    }
    if(previous_step==SETUP_LAN&&w->step!=SETUP_LAN&&(w->lan_state==SETUP_LAN_SCANNING||w->lan_state==SETUP_LAN_PINGING)){
        setup_lan_cancel();w->lan_state=w->lan_count?SETUP_LAN_FOUND:SETUP_LAN_IDLE;
    }
    if(w->step==SETUP_APPEARANCE && (keys&arrows))setup_reveal_appearance(w);
    if(w->step==SETUP_CONTROLS){
        /* Keep the selected card fully visible using the same document geometry. */
        if(keys&arrows)setup_reveal_control(w);
    }
    if(changed){
        w->error=!mount?2:w->first && !setup_store(mount,w,false)?1:0;dirty=true;
    }
    goto update_input_finished;
}
