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

    card(online_settings_info,border,cream);
    pill((Rect){181,151,38,38},10,beige);action_icon(188,158,3,ICON_INFO,accent);
    fit_label(232,148,591,2,ink,cc_text(CC_TX_ONLINE_PRIVATE_TITLE));
    cloud_wrap(232,171,591,1,muted,cc_text(CC_TX_ONLINE_PRIVATE_SUB),2);

    bool focus=view->settings_selected==0&&!view->workspace_nav;
    card(online_settings_export,focus?accent:border,focus?beige:cream);
    if(focus)focus_line(online_settings_export);
    pill((Rect){181,221,41,41},10,icon_mix(cream,accent,78));
    action_icon(187,227,3,ICON_SAVE,accent);
    fit_label(235,218,546,2,ink,cc_text(CC_TX_ONLINE_EXPORT_ACTION));
    cloud_wrap(235,244,546,1,muted,cc_text(CC_TX_ONLINE_EXPORT_OPTIONS),2);
    action_icon(802,232,2,ICON_PLAY,focus?accent:muted);

    focus=view->settings_selected==1&&!view->workspace_nav;
    card(online_settings_cache,focus?accent:border,focus?beige:cream);
    if(focus)focus_line(online_settings_cache);
    pill((Rect){182,292,36,36},8,beige);action_icon(188,298,3,ICON_TRASH,accent);
    fit_label(232,290,554,2,ink,cc_text(CC_TX_ONLINE_CACHE_TITLE));
    fit_label(232,314,574,1,muted,cc_text(CC_TX_CLEARING_THE_CACHE_PRESERVES_BACKUPS_A_0219));
    action_icon(802,303,2,ICON_PLAY,focus?accent:muted);

    unsigned phase=view->online_export_phase;
    const bool ready=phase==ONLINE_OK&&view->online_export_receipt.valid;
    const bool bad=phase==ONLINE_FAILED;
    const uint32_t tone=ready?green:bad?theme_error():muted;
    card(online_settings_status,ready?green:bad?theme_error():border,cream);
    pill((Rect){181,365,38,38},10,icon_mix(cream,tone,52));
    action_icon(188,372,3,ready?ICON_CHECK:bad?ICON_INFO:phase==ONLINE_CANCELED?ICON_STOP:ICON_FOLDER,tone);
    fit_label(232,357,592,2,ready||bad?tone:ink,cc_text(ready?CC_TX_ONLINE_LAST_READY:bad?CC_TX_ONLINE_LAST_FAILED:
        phase==ONLINE_CANCELED?CC_TX_ONLINE_LAST_CANCELED:CC_TX_ONLINE_DESTINATION));
    if(ready){
        fit_label(232,381,592,1,muted,ONLINE_DESTINATION_DIR);
        fit_label(232,400,592,1,ink,view->online_export_receipt.name);
    }else if(bad||phase==ONLINE_CANCELED){
        cloud_wrap(232,382,592,1,ink,view->online_export_message,2);
    }else{
        fit_label(232,384,592,1,ink,ONLINE_DESTINATION_DIR);
        fit_label(232,402,592,1,muted,cc_text(CC_TX_ONLINE_NO_RECEIPT));
    }
    shortcut_id(proto_settings_back,CC_TX_B_BACK_0208);
    fit_label(282,451,554,1,muted,view->settings_notice[0]?view->settings_notice:cc_text(CC_TX_PRESS_A_OR_TAP_AN_OPTION_0809));
#include "workspace_end.inc"
}
