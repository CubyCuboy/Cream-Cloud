/* A genuine fixed-height settings document: no list viewport or extra
 * scrollbar. Both navigation styles share the same layout and hit boxes. */
static void draw_online_settings(const UiView *view)
{
#include "workspace_begin.inc"
    draw_proto_shell(view,7);draw_notch(view);
    label(169,81,648,1,muted,cc_text(CC_TX_ONLINE_SETTINGS_BREADCRUMB));
    fit_label(169,101,512,3,ink,cc_text(CC_TX_ONLINE_FILES_0189));
    pill((Rect){695,102,142,25},12,beige);
    fit_label(710,109,113,1,accent,cc_text(CC_TX_ONLINE_ONLY_SD));

    const Palette *p=appearance_material_palette(current_theme,dark_mode,solid_style);
    const int section_x=pane_x(pane_wide,180),section_w=pane_x(pane_wide,826)-section_x;
    card(online_settings_panel,border,cream);
    settings_panel_heading(section_x,140,section_w,p,cc_text(CC_TX_ONLINE_SECTION_ACTIONS));
    pill((Rect){185,187,30,30},8,beige);action_icon(192,194,2,ICON_INFO,accent);
    fit_label(226,184,591,2,ink,cc_text(CC_TX_ONLINE_PRIVATE_TITLE));
    fit_label(226,205,591,1,muted,cc_text(CC_TX_ONLINE_PRIVATE_SUB));

    bool focus=view->settings_selected==0&&!view->workspace_nav;
    settings_panel_row(pane_rect(pane_wide,online_settings_export),p,focus,true);
    pill((Rect){185,230,34,34},9,icon_mix(cream,accent,78));
    action_icon(193,238,2,ICON_SAVE,accent);
    fit_label(231,228,552,2,ink,cc_text(CC_TX_ONLINE_EXPORT_ACTION));
    fit_label(231,249,552,1,muted,cc_text(CC_TX_ONLINE_EXPORT_OPTIONS));
    action_icon(797,239,2,ICON_PLAY,focus?accent:muted);

    focus=view->settings_selected==1&&!view->workspace_nav;
    settings_panel_row(pane_rect(pane_wide,online_settings_cache),p,focus,false);
    pill((Rect){185,278,34,34},9,beige);action_icon(193,286,2,ICON_TRASH,accent);
    fit_label(231,276,552,2,ink,cc_text(CC_TX_ONLINE_CACHE_TITLE));
    fit_label(231,297,552,1,muted,cc_text(CC_TX_CLEARING_THE_CACHE_PRESERVES_BACKUPS_A_0219));
    action_icon(797,287,2,ICON_PLAY,focus?accent:muted);
    settings_panel_heading(section_x,325,section_w,p,cc_text(CC_TX_ONLINE_SECTION_RESULT));

    unsigned phase=view->online_export_phase;
    const bool ready=phase==ONLINE_OK&&view->online_export_receipt.valid;
    const bool bad=phase==ONLINE_FAILED;
    const uint32_t tone=ready?green:bad?theme_error():muted;
    pill((Rect){185,381,34,34},9,icon_mix(cream,tone,52));
    action_icon(193,389,2,ready?ICON_CHECK:bad?ICON_INFO:phase==ONLINE_CANCELED?ICON_STOP:ICON_FOLDER,tone);
    fit_label(232,369,592,2,ready||bad?tone:ink,cc_text(ready?CC_TX_ONLINE_LAST_READY:bad?CC_TX_ONLINE_LAST_FAILED:
        phase==ONLINE_CANCELED?CC_TX_ONLINE_LAST_CANCELED:CC_TX_ONLINE_DESTINATION));
    if(ready){
        fit_label(232,393,592,1,muted,ONLINE_DESTINATION_DIR);
        fit_label(232,411,592,1,ink,view->online_export_receipt.name);
    }else if(bad||phase==ONLINE_CANCELED){
        cloud_wrap(232,393,592,1,ink,view->online_export_message,2);
    }else{
        fit_label(232,393,592,1,ink,ONLINE_DESTINATION_DIR);
        fit_label(232,411,592,1,muted,cc_text(CC_TX_ONLINE_NO_RECEIPT));
    }
    shortcut_id(proto_settings_back,CC_TX_B_BACK_0208);
    fit_label(282,451,554,1,muted,view->settings_notice[0]?view->settings_notice:cc_text(CC_TX_PRESS_A_OR_TAP_AN_OPTION_0809));
#include "workspace_end.inc"
}
