/* Input fence: while first-run setup is active, only system HOME and wizard controls
   participate. LAN/renderer/Drive polling continue through the normal frame tail. */
if(view.setup.active){
    SetupWizard *w=&view.setup;
    view.controller_pointer=ir;const uint64_t ms=OSTicksToMilliseconds(OSGetSystemTime());
    bool down=pad_sample && pad.tpNormal.touched;
    int choice=UI_NONE;unsigned keys=(pad_sample?pad.trigger:0)|(ir.visible?external_buttons&~VPAD_BUTTON_A:external_buttons);
    if(ir.visible && (ir.clicked || (w->scroll_grip&&ir.held)) && !ir.grab_block)choice=ui_touch(ir.x,ir.y,&view);
    if(down && (!w->contact||w->scroll_grip) && ui_touch_enabled()){
        VPADTouchData point={0};VPADGetTPCalibratedPointEx(VPAD_CHAN_0,VPAD_TP_854X480,&point,&pad.tpNormal);
        choice=ui_touch(point.x,point.y,&view);
    }
    if(pad_sample)w->contact=down;
    if(!down && !(ir.visible&&ir.held))w->scroll_grip=false;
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
    if((w->step==SETUP_CONTROLS||w->step==SETUP_APPEARANCE) && choice>=100){
        if(w->step==SETUP_CONTROLS && choice<=100+CONTROL_DOC_RANGE)w->control_scroll=choice-100;
        if(w->step==SETUP_APPEARANCE && choice<=100+SETUP_APPEARANCE_RANGE)w->appearance_scroll=choice-100;
        setup_focus_visible(w);w->scroll_grip=true;dirty=true;goto update_input_finished;
    }
    if(w->scroll_grip && (down||(ir.visible&&ir.held)))goto update_input_finished;
    bool changed=false;unsigned n=setup_rows(w->step),count=setup_items(w);
    if(keys&VPAD_BUTTON_UP){w->focus=(w->focus+count-1)%count;dirty=true;}
    if(keys&VPAD_BUTTON_DOWN){w->focus=(w->focus+1)%count;dirty=true;}
    /* Left/right or shoulders operate steps, never alter an option. UP/DOWN moves the
       option focus; A or an explicit tap chooses it. Review requires A/tap. */
    if(choice==UI_NONE && (keys&(VPAD_BUTTON_L|VPAD_BUTTON_LEFT)) && w->step){choice=(int)n+1;keys&=~VPAD_BUTTON_A;}
    if(choice==UI_NONE && (keys&(VPAD_BUTTON_R|VPAD_BUTTON_RIGHT)) && w->step<SETUP_PAGES-1){choice=(int)n;keys&=~VPAD_BUTTON_A;}
    if(keys&VPAD_BUTTON_B){
        if(!w->first){(void)drive_setup_finish(false);w->active=false;view.settings_notice[0]=0;audio_play(SOUND_BACK);dirty=true;goto update_input_finished;}
        if(w->step){w->step--;w->focus=0;w->control_scroll=w->appearance_scroll=0;w->scroll_grip=false;changed=true;}
    }else if(choice>=0 || (keys&VPAD_BUTTON_A)){
        unsigned i=choice>=0?(unsigned)choice:w->focus;w->focus=i;dirty=true;
        if(i<n){
            if(w->step==SETUP_DRIVE&&i==0){const DriveView *d=drive_view();
                if(!drive_setup_ready()&&!d->pending&&!d->busy){w->auth_attempt=true;w->error=mount && drive_setup_begin()?0:3;audio_play(w->error?SOUND_ERROR:SOUND_OPEN);}
            }else {changed=setup_edit(w,i,1);audio_play(SOUND_KEY);}
        }else if(i==n){
            if(w->step==SETUP_PAGES-1){
                /* Reapply the persisted draft if an interrupted first-run commit is retried.
                   No staged option changes the application's settings merely by previewing it. */
                bool ok=ui_setup_apply(mount,w->prefs);
                bool lang_ok=cc_language_set((CcLanguageMode)w->prefs.lang);
                bool lan_ok=lan_save_connection_prefs(w->prefs.private_ips!=0,w->prefs.live!=0);
                view.lan_private_ips=w->prefs.private_ips!=0;view.lan_live_status=w->prefs.live!=0;
                if(view.lan_private_ips){view.lan_show_ip=view.dock_show_ip=view.lan_rules_show_ip=false;
                    view.lan_peer_ip_host[0]=0;view.lan_peer_ip_port=0;memset(view.activity_ips,0,sizeof view.activity_ips);}
                if(!mount || (ok && lang_ok && lan_ok && drive_setup_finish(true) && setup_store(mount,w,true))){
                    w->step=SETUP_WELCOME;w->welcome_at=ms;w->welcome_frame=0;w->error=0;audio_play(SOUND_SUCCESS);
                }else{w->error=1;audio_play(SOUND_ERROR);}
            }else{++w->step;w->focus=0;w->control_scroll=w->appearance_scroll=0;w->scroll_grip=false;changed=true;audio_play(SOUND_OPEN);}
        }else if(i==n+1 && w->step){--w->step;w->focus=0;w->control_scroll=w->appearance_scroll=0;w->scroll_grip=false;changed=true;audio_play(SOUND_BACK);}
        else if(!w->first){(void)drive_setup_finish(false);w->active=false;audio_play(SOUND_BACK);}
    }
    if(w->step==SETUP_APPEARANCE && (keys&(VPAD_BUTTON_UP|VPAD_BUTTON_DOWN)))setup_reveal_appearance(w);
    if(w->step==SETUP_CONTROLS){
        /* Keep the selected card fully visible using the same document geometry. */
        if(keys&(VPAD_BUTTON_UP|VPAD_BUTTON_DOWN))setup_reveal_control(w);
    }
    if(changed){
        w->error=!mount?2:w->first && !setup_store(mount,w,false)?1:0;dirty=true;
    }
    goto update_input_finished;
}
