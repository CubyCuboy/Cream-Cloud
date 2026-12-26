static void draw_diagnostics(const UiView *v){
#include "workspace_begin.inc"
    draw_proto_shell(v,7);draw_notch(v);
    fit_label(169,81,620,1,muted,cc_text(CC_TX_SETTINGS_0154));
    action_icon(170,103,3,ICON_CONTROLLER,accent);
    fit_label(208,101,618,3,ink,cc_text(CC_TX_DIAG_TITLE));
    card((Rect){168,137,671,180},border,cream);
    for(unsigned i=0;i<5;++i){
        const CcDiagPad pad=v->diagnostics.pads[i];
        const int y=143+(int)i*33;
        char name[70],status[70],keys[100];
        const char *kind=pad.battery.kind==CC_PAD_PRO?"Pro Controller":pad.battery.kind==CC_PAD_CLASSIC?"Classic Controller":
            pad.battery.kind==CC_PAD_REMOTE?(pad.nunchuk?"Wiimote + Nunchuk":"Wiimote"):pad.battery.kind==CC_PAD_GAMEPAD?"GamePad":"WPAD";
        if(!i)snprintf(name,sizeof(name),"Wii U GamePad");
        else if(pad.live)snprintf(name,sizeof(name),"%u · %s",i,kind);
        else snprintf(name,sizeof(name),"WPAD %u",i);
        if(!pad.live)snprintf(status,sizeof(status),"%s",cc_text(CC_TX_DIAG_UNSEEN));
        else if(pad.battery.charging)snprintf(status,sizeof(status),"%s",cc_text(CC_TX_DIAG_CHARGING));
        else if(pad.battery.valid)snprintf(status,sizeof(status),"%s %u/%u",cc_text(CC_TX_DIAG_BATTERY),pad.battery.level,pad.battery.max);
        else snprintf(status,sizeof(status),"%s: —",cc_text(CC_TX_DIAG_BATTERY));
        cc_diag_buttons(keys,sizeof(keys),pad);
        fit_label(180,y+7,214,1,pad.live?ink:muted,name);
        fit_label(398,y+7,176,1,pad.live?ink:muted,status);
        fit_label(574,y+7,253,1,accent,*keys?keys:"—");
        if(i<4)horizontal(pane_x(pane_wide,179),y+29,pane_x(pane_wide,827)-pane_x(pane_wide,179),border);
    }
    char line[180];
    const CcDiagPerformance perf=v->diagnostics.perf;
    if(perf.interval_ms)snprintf(line,sizeof(line),cc_text(CC_TX_DIAG_PERF),perf.frames,perf.interval_ms,perf.max_us,perf.slow_frames);
    else snprintf(line,sizeof(line),"%s: %s",ui_backend(),cc_text(CC_TX_NOT_MEASURED_0953));
    fit_label(172,320,661,1,muted,line);
    if(v->diagnostics.capture){
        card((Rect){168,339,668,82},accent,cream);
        fit_label(181,365,641,1,ink,cc_text(CC_TX_DIAG_ESCAPE));
    }else{
        const CcTextId names[]={CC_TX_DIAG_KEYS,CC_TX_DIAG_VIBRATE,CC_TX_DIAG_NETWORK,CC_TX_DIAG_DRIVE};
        for(unsigned i=0;i<CC_DIAG_ACTIONS;++i)
            shortcut_state(diagnostics_action(i),cc_text(names[i]),v->settings_selected==i&&!v->workspace_nav);
        const unsigned dr=drive_diagnostic_state();
        const CcTextId result=!drive_view()->linked?CC_TX_DIAG_DRIVE_UNLINKED:dr==DRIVE_DIAG_RUNNING?CC_TX_DIAG_DRIVE_RUNNING:
            dr==DRIVE_DIAG_OK?CC_TX_DIAG_DRIVE_OK:dr==DRIVE_DIAG_FAILED?CC_TX_DIAG_DRIVE_FAILED:CC_TX_DIAG_DRIVE_UNTESTED;
        fit_label(171,427,662,1,dr==DRIVE_DIAG_FAILED?muted:ink,cc_text(result));
    }
    shortcut_id(proto_settings_back,CC_TX_B_BACK_0208);
    if(v->settings_notice[0])fit_label(280,450,550,1,muted,v->settings_notice);
    else if(!v->diagnostics.capture){
        const char *type=v->lan_network.kind==LAN_NETWORK_WIFI?"Wi-Fi":v->lan_network.kind==LAN_NETWORK_ETHERNET?"Ethernet":"—";
        snprintf(line,sizeof(line),"LAN: %s · %zu",type,v->link_count);fit_label(280,450,550,1,muted,line);
    }
#include "workspace_end.inc"
}
