/* Private online archives remain under the authorized local workspace.
 * Optional sharing only prepares an explicitly confirmed manual SD copy.
 * There is no recipient-bound encrypted route for these credentials. */
static void draw_online_plan(const UiView *view)
{
    dim_zone((Rect){0,0,WIDTH,HEIGHT},background,150);
    card(online_plan_window,accent,cream);
    fit_label(86,59,684,3,ink,cc_text(view->online_plan_stage==1?CC_TX_ONLINE_SCOPE_TITLE:CC_TX_ONLINE_CONFIRM_PRIVATE));
    fit_label(86,90,684,1,muted,cc_text(CC_TX_ONLINE_NO_DIRECT_UPLOAD));
    if(view->online_plan_stage==1){
        card(online_plan_dump,view->online_plan_cursor==0?accent:border,view->online_plan_cursor==0?beige:background);
        action_icon(103,133,2,ICON_FOLDER,accent);
        fit_label(140,125,610,2,ink,cc_text(CC_TX_ONLINE_SOURCE_DUMP));
        fit_label(140,151,610,1,muted,cc_text(CC_TX_ONLINE_SOURCE_DUMP_DETAIL));
        card(online_plan_active,view->online_plan_cursor==1?accent:border,view->online_plan_cursor==1?beige:background);
        action_icon(103,204,2,ICON_MII,accent);
        fit_label(140,196,610,2,ink,cc_text(CC_TX_ONLINE_ACTIVE_CHOICE));
        fit_label(140,222,610,1,muted,cc_text(CC_TX_ONLINE_ACTIVE_CHOICE_DETAIL));
        card(online_plan_target,view->online_sharing&&view->online_plan_cursor==2?accent:border,
            view->online_sharing&&view->online_plan_cursor==2?beige:background);
        action_icon(103,272,2,ICON_SAVE,accent);
        fit_label(140,267,610,2,ink,cc_text(view->online_plan.manual?CC_TX_ONLINE_TARGET_MANUAL:CC_TX_ONLINE_TARGET_SD));
        fit_label(140,290,610,1,muted,cc_text(view->online_sharing?CC_TX_ONLINE_TARGET_PICK:CC_TX_ONLINE_TARGET_LOCKED));
        if(view->settings_notice[0])fit_label(86,332,684,1,theme_error(),view->settings_notice);
        else fit_label(86,332,684,1,muted,cc_text(CC_TX_ONLINE_CHOOSE_THEN_CONFIRM));
    }else{
        const bool dump=view->online_plan.scope==ONLINE_SCOPE_DUMPLING;
        card((Rect){85,116,684,133},border,background);
        fit_label(104,128,646,2,ink,cc_text(dump?CC_TX_ONLINE_SOURCE_DUMP:CC_TX_ONLINE_ACTIVE_CHOICE));
        if(dump)cloud_wrap(104,155,646,1,muted,cc_text(CC_TX_ONLINE_SOURCE_DUMP_DETAIL),2);
        else{
            char name[128];snprintf(name,sizeof name,"%s (%08lx)",view->online_plan_profile[0]?view->online_plan_profile:cc_text(CC_TX_ONLINE_ACTIVE_CHOICE),
                (unsigned long)view->online_plan.profile);
            fit_label(104,155,646,2,accent,name);
            fit_label(104,184,646,1,muted,cc_text(CC_TX_ONLINE_ACTIVE_CHOICE_DETAIL));
        }
        fit_label(104,218,646,1,ink,cc_text(view->online_plan.manual?CC_TX_ONLINE_TARGET_MANUAL:CC_TX_ONLINE_TARGET_SD));
        pill((Rect){85,260,684,97},9,icon_mix(cream,theme_error(),20));
        action_icon(104,277,2,ICON_INFO,theme_error());
        fit_label(141,270,610,2,theme_error(),cc_text(CC_TX_ONLINE_SENSITIVE_TITLE));
        cloud_wrap(141,297,610,1,ink,cc_text(CC_TX_ONLINE_SENSITIVE_WARNING),3);
        card(online_plan_confirm,accent,beige);
        fit_label(online_plan_confirm.x+14,online_plan_confirm.y+11,online_plan_confirm.w-26,2,ink,cc_text(CC_TX_ONLINE_CONFIRM_SD));
    }
    shortcut_id(online_plan_back,CC_TX_B_BACK_0208);
}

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
    action_icon(190,188,2,ICON_INFO,accent);
    fit_label(226,182,591,1,ink,cc_text(CC_TX_ONLINE_NO_DIRECT_UPLOAD));
    fit_label(226,198,591,1,muted,cc_text(CC_TX_ONLINE_PRIVATE_SUB));

    bool focus=view->settings_selected==0&&!view->workspace_nav;
    settings_panel_row(pane_rect(pane_wide,online_settings_export),p,focus,true);
    pill((Rect){185,220,34,34},9,icon_mix(cream,accent,78));
    action_icon(193,228,2,ICON_SAVE,accent);
    fit_label(231,219,552,2,ink,cc_text(CC_TX_ONLINE_EXPORT_ACTION));
    fit_label(231,240,552,1,muted,cc_text(CC_TX_ONLINE_CHOOSE_THEN_CONFIRM));
    action_icon(797,230,2,ICON_PLAY,focus?accent:muted);

    focus=view->settings_selected==1&&!view->workspace_nav;
    Rect sharing=pane_rect(pane_wide,online_settings_share);
    settings_panel_row(sharing,p,focus,true);
    pill((Rect){185,268,34,34},9,beige);action_icon(193,276,2,ICON_INFO,accent);
    fit_label(231,265,490,2,ink,cc_text(CC_TX_ONLINE_ALLOW_SHARING));
    fit_label(231,287,490,1,muted,cc_text(CC_TX_ONLINE_ALLOW_SHARING_HINT));
    setting_switch((Rect){sharing.x+sharing.w-66,sharing.y+8,52,28},p,view->online_sharing,true);

    focus=view->settings_selected==2&&!view->workspace_nav;
    settings_panel_row(pane_rect(pane_wide,online_settings_cache),p,focus,false);
    pill((Rect){185,314,34,34},9,beige);action_icon(193,322,2,ICON_TRASH,accent);
    fit_label(231,313,552,2,ink,cc_text(CC_TX_ONLINE_CACHE_TITLE));
    fit_label(231,334,552,1,muted,cc_text(CC_TX_CLEARING_THE_CACHE_PRESERVES_BACKUPS_A_0219));
    action_icon(797,323,2,ICON_PLAY,focus?accent:muted);

    const unsigned phase=view->online_export_phase;
    const bool ready=phase==ONLINE_OK&&view->online_export_receipt.valid,bad=phase==ONLINE_FAILED;
    const uint32_t tone=ready?green:bad?theme_error():muted;
    fit_label(180,356,646,1,muted,cc_text(CC_TX_ONLINE_SECTION_RESULT));
    horizontal(section_x+119,364,section_w-127,p->outline);
    pill((Rect){185,382,34,34},9,icon_mix(cream,tone,52));
    action_icon(193,390,2,ready?ICON_CHECK:bad?ICON_INFO:phase==ONLINE_CANCELED?ICON_STOP:ICON_FOLDER,tone);
    fit_label(232,373,592,2,ready||bad?tone:ink,cc_text(ready?(view->online_export_receipt.manual_export?CC_TX_ONLINE_MANUAL_READY:CC_TX_ONLINE_LAST_READY):
        bad?CC_TX_ONLINE_LAST_FAILED:phase==ONLINE_CANCELED?CC_TX_ONLINE_LAST_CANCELED:CC_TX_ONLINE_DESTINATION));
    if(ready){
        fit_label(232,396,592,1,muted,ONLINE_DESTINATION_DIR);
        fit_label(232,414,592,1,ink,view->online_export_receipt.name);
    }else if(bad||phase==ONLINE_CANCELED){
        cloud_wrap(232,397,592,1,ink,view->online_export_message,2);
    }else{
        fit_label(232,396,592,1,ink,ONLINE_DESTINATION_DIR);
        fit_label(232,414,592,1,muted,cc_text(CC_TX_ONLINE_NO_RECEIPT));
    }
    shortcut_id(proto_settings_back,CC_TX_B_BACK_0208);
    fit_label(282,451,554,1,muted,view->settings_notice[0]?view->settings_notice:cc_text(CC_TX_PRESS_A_OR_TAP_AN_OPTION_0809));
#include "workspace_end.inc"
    if(view->online_plan_stage)draw_online_plan(view);
}
