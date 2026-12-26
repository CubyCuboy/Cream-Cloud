/* Native customization page: stationary preview + four compact document tabs.
 * Audio owns the actual sampled spectrum; this screen never invents beats. */
static void music_visualizer_preview(Rect viewport,const Palette *p,bool interaction);
static void music_custom_swatches(Rect r,const Palette *p,bool rainbow){
    static const uint32_t rainbow_tones[]={0xff427aff,0xffa751ff,0xffe66bff,0x58eb9aff,0x4cd6f2ff,0x9389ffff,0xe86affff};
    if(rainbow){int w=(r.w-6*3)/7;for(unsigned i=0;i<7;i++)pill((Rect){r.x+(int)i*(w+3),r.y,w,r.h},r.h/2,rainbow_tones[i]);}
    else{const uint32_t tones[]={p->secondary,p->primary,p->text};int w=(r.w-8)/3;for(unsigned i=0;i<3;i++)pill((Rect){r.x+(int)i*(w+4),r.y,w,r.h},r.h/2,tones[i]);}
}
static void draw_music_custom_settings(const UiView *v){
    if(sc_partial_rows)return;
    draw_proto_shell(v,7);draw_notch(v);
    const Palette *p=appearance_material_palette(music_draft_theme,true,MATERIAL_MUSICA);
    const Palette *control=appearance_material_palette(current_theme,true,MATERIAL_MUSICA);
    const uint32_t dim=icon_mix(control->base,control->outline,43);
    crisp_settings_heading(pane_rect(pane_wide,(Rect){169,73,624,23}),false,control->secondary,cc_text(CC_TX_MC_VISUAL_PACKAGE));
    crisp_settings_heading(pane_rect(pane_wide,(Rect){169,94,625,32}),true,control->text,cc_text(CC_TX_MC_TITLE));
    const CcTextId tabs[]={CC_TX_MC_TAB_VIS,CC_TX_MC_TAB_BOX,CC_TX_MC_TAB_INPUT,CC_TX_MC_TAB_PALETTE};
    for(unsigned i=0;i<MUSIC_CUSTOM_TABS;i++){
        Rect r=pane_rect(pane_wide,mc_tab(i));
        material_control(r,i==music_custom_tab?control->primary:control->outline,control->surface,control->panel,MATERIAL_MUSICA,true,i==music_custom_tab);
        setup_copy((Rect){r.x+4,r.y+4,r.w-8,r.h-8},1,i==music_custom_tab?control->primary:control->secondary,cc_text(tabs[i]),true);
    }
    Rect preview=pane_rect(pane_wide,mc_preview_panel()),panel=pane_rect(pane_wide,mc_controls_panel());
    material_control(preview,control->outline,control->surface,control->panel,MATERIAL_MUSICA,true,false);
    material_control(panel,control->outline,control->surface,control->panel,MATERIAL_MUSICA,true,false);
    fit_label(preview.x+10,preview.y+9,preview.w-20,2,control->primary,cc_text(CC_TX_PREVIEW_1083));
    Rect viewport=pane_rect(pane_wide,mc_preview_view());
    music_visualizer_preview(viewport,p,music_custom_tab==MUSIC_CUSTOM_INTERACTION);
    fit_label(preview.x+10,preview.y+203,preview.w-20,2,p->text,cc_text(music_draft.rainbow?CC_TX_MC_RAINBOW:p->name));
    fit_label(preview.x+10,preview.y+224,preview.w-20,1,p->secondary,cc_text(CC_TX_MC_LIVE_PREVIEW));
    music_custom_swatches((Rect){preview.x+10,preview.y+244,preview.w-20,7},p,music_draft.rainbow!=0);
    const CcTextId heads[]={CC_TX_MC_HEAD_VIS,CC_TX_MC_HEAD_BOX,CC_TX_MC_HEAD_INPUT,CC_TX_MC_HEAD_PALETTE};
    const CcTextId helps[]={CC_TX_MC_HELP_VIS,CC_TX_MC_HELP_BOX,CC_TX_MC_HELP_INPUT,CC_TX_MC_HELP_PALETTE};
    fit_label(panel.x+11,panel.y+7,panel.w-22,2,control->text,cc_text(heads[music_custom_tab]));
    fit_label(panel.x+11,panel.y+27,panel.w-22,1,control->secondary,cc_text(helps[music_custom_tab]));
    const CcTextId captions[]={CC_TX_MC_BAR_HEIGHT,CC_TX_MC_BAR_COUNT,CC_TX_MC_GLOW,CC_TX_MC_SPEED,CC_TX_MC_MICROBARS,
       CC_TX_MC_REACTIVE_COLOR,CC_TX_MC_TRANSPARENCY,CC_TX_MC_REACTIVE_INTENSITY,CC_TX_MC_BORDER_GLOW,CC_TX_MC_FOOTER_INTENSITY,
       CC_TX_MC_BUTTON,CC_TX_MC_BUTTON,CC_TX_MC_POINTER,CC_TX_MC_POINTER,CC_TX_MC_TOUCH,CC_TX_MC_TOUCH,CC_TX_MC_TRAIL,CC_TX_MC_TRAIL};
    if(music_custom_tab==MUSIC_CUSTOM_PALETTES){
        for(unsigned i=MC_PALETTE_FIRST;i<MC_FIELDS;i++){
            const bool rainbow=i==MC_PALETTE_RAINBOW,selected=rainbow?music_draft.rainbow:!music_draft.rainbow&&music_draft_theme==i-MC_PALETTE_FIRST;
            const Palette *pal=appearance_material_palette(rainbow?music_draft_theme:i-MC_PALETTE_FIRST,true,MATERIAL_MUSICA);
            Rect r=pane_rect(pane_wide,mc_row(i));const bool focus=v->settings_selected==i;
            material_control(r,selected?control->primary:control->outline,control->base,control->panel,MATERIAL_MUSICA,true,focus||selected);
            fit_label(r.x+8,r.y+5,r.w-34,1,pal->text,cc_text(rainbow?CC_TX_MC_RAINBOW:pal->name));
            if(selected)action_icon(r.x+r.w-22,r.y+5,2,ICON_CHECK,control->primary);
            music_custom_swatches((Rect){r.x+8,r.y+26,r.w-16,10},pal,rainbow);
        }
    }else for(unsigned id=mc_first(music_custom_tab);id<mc_end(music_custom_tab);id++){
        Rect r=pane_rect(pane_wide,mc_row(id));
        const bool focus=v->settings_selected==id;
        unsigned value=*mc_field(&music_draft,id);
        if(id>=MC_BUTTON_ENABLED){
            if(mc_switch(id)){
                const Rect toggle=pane_rect(pane_wide,mc_toggle(id));
                fit_label(r.x+4,r.y+4,r.w-65,1,focus?control->primary:control->text,cc_text(captions[id]));
                setting_switch_keyed(toggle,control,value!=0,true,CC_SWITCH_MUSIC_FIRST+1+(id-MC_BUTTON_ENABLED)/2);
            }else{
                const Rect track=pane_rect(pane_wide,mc_track(id));
                char number[12];snprintf(number,sizeof number,"%u%%",value);
                fit_label(r.x+5,r.y+27,track.x-r.x-12,1,focus?control->primary:control->secondary,cc_text(CC_TX_MC_INTENSITY));
                draw_audio_slider(track,mc_percent(id,value),focus,control->primary);
                setup_copy((Rect){track.x+track.w+7,r.y+27,r.x+r.w-track.x-track.w-9,20},1,control->primary,number,true);
                if(id+1<mc_end(music_custom_tab))horizontal(r.x+3,r.y+r.h,r.w-6,dim);
            }
        }else{
            fit_label(r.x+4,r.y+3,r.w-96,1,focus?control->primary:control->text,cc_text(captions[id]));
            if(mc_switch(id))setting_switch_keyed(pane_rect(pane_wide,mc_toggle(id)),control,value!=0,true,CC_SWITCH_MUSIC_FIRST);
            else{
                char number[28];
                if(id==MC_SPEED){const CcTextId speeds[]={CC_TX_MC_SPEED_LOW,CC_TX_MC_SPEED_MEDIUM,CC_TX_MC_SPEED_HIGH};snprintf(number,sizeof number,"%s",cc_text(speeds[value]));}
                else snprintf(number,sizeof number,id==MC_BAR_COUNT||id==MC_MICROBARS?"%u":"%u%%",value);
                setup_copy((Rect){r.x+r.w-83,r.y+1,78,23},1,control->primary,number,true);
                draw_audio_slider(pane_rect(pane_wide,mc_track(id)),mc_percent(id,value),focus,control->primary);
            }
            if(id+1<mc_end(music_custom_tab))horizontal(r.x+3,r.y+r.h,r.w-6,dim);
        }
    }
    shortcut_state(pane_rect(pane_wide,mc_back()),"B Volver",false);
    const Rect reset=pane_rect(pane_wide,mc_reset()),save=pane_rect(pane_wide,mc_save());
    material_control(reset,control->outline,control->base,control->panel,MATERIAL_MUSICA,true,false);
    material_control(save,control->primary,control->base,control->panel,MATERIAL_MUSICA,true,true);
    draw_pad_button(reset.x+6,reset.y+5,PAD_X,pad_colors(false));fit_label(reset.x+36,reset.y+8,reset.w-40,1,control->text,cc_text(CC_TX_MC_RESET));
    draw_pad_button(save.x+6,save.y+5,PAD_Y,pad_colors(false));fit_label(save.x+36,save.y+8,save.w-40,1,control->text,cc_text(CC_TX_MC_SAVE));
    Rect help=pane_rect(pane_wide,(Rect){270,442,328,32});
    fit_label(help.x,help.y+7,help.w,1,control->secondary,v->settings_notice[0]?v->settings_notice:cc_text(CC_TX_MC_CONTROLS));
    if(v->music_exit_prompt){
        const Rect box=pane_rect(pane_wide,mc_exit_panel());
        /* Opaque themed surface keeps the underlying controls visibly inert. */
        pill(box,16,control->surface);card(box,control->primary,control->surface);
        fit_label(box.x+20,box.y+18,box.w-40,2,control->text,cc_text(CC_TX_MC_EXIT_TITLE));
        cloud_wrap(box.x+20,box.y+50,box.w-40,1,control->secondary,
            v->settings_notice[0]?v->settings_notice:cc_text(CC_TX_MC_EXIT_BODY),2);
        const CcTextId choices[]={CC_TX_MC_SAVE,CC_TX_MC_EXIT_DISCARD,CC_TX_MC_EXIT_EDIT};
        for(unsigned i=0;i<3;i++){
            Rect r=pane_rect(pane_wide,mc_exit_button(i));const bool focus=i==v->music_exit_focus;
            material_control(r,focus?control->primary:control->outline,control->surface,control->panel,MATERIAL_MUSICA,true,focus);
            setup_copy((Rect){r.x+4,r.y+4,r.w-8,r.h-8},1,focus?control->primary:control->text,cc_text(choices[i]),true);
        }
    }
}
