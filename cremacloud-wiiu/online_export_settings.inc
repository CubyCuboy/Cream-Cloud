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
    if(!sc_partial_rows){
        draw_proto_shell(view,7);draw_notch(view);
        label(169,81,648,1,muted,cc_text(CC_TX_ONLINE_SETTINGS_BREADCRUMB));
        fit_label(169,101,512,3,ink,cc_text(CC_TX_ONLINE_FILES_0189));
        pill((Rect){695,102,142,25},12,beige);
        fit_label(710,109,113,1,accent,cc_text(CC_TX_ONLINE_ONLY_SD));
        card(online_settings_panel,border,cream);
    }
    if(online_doc_last!=view->settings_selected){
        online_doc_pos=settings_document_reveal(online_doc_pos,online_setting_row((unsigned)view->settings_selected),
            ONLINE_DOC_TOP,ONLINE_DOC_H,ONLINE_DOC_RANGE);online_doc_last=view->settings_selected;
    }
    online_doc_pos=(int)sc_open(SC_SETTINGS_OTHER,online_settings_viewport,1,1,ONLINE_DOC_H,0,ONLINE_DOC_H+ONLINE_DOC_RANGE,(size_t)online_doc_pos);
    if(!sc_paint)sc_clip=pane_rect(pane_wide,online_settings_viewport);
    const unsigned panel_clip=material_content_begin(pane_rect(pane_wide,online_settings_panel),solid_style,false,false,0);
    const Palette *p=appearance_material_palette(current_theme,dark_mode,solid_style);
    const int sx=pane_x(pane_wide,180),sw=pane_x(pane_wide,810)-sx;
    const int dy=-online_doc_pos;
    if(140+dy>=ONLINE_DOC_TOP&&140+dy+SETTINGS_SECTION_H<=ONLINE_DOC_TOP+ONLINE_DOC_H)
        settings_panel_heading(sx,140+dy,sw,p,cc_text(CC_TX_ONLINE_SECTION_ACTIONS));
    Rect info=settings_document_row(online_settings_info,online_doc_pos);
    if(settings_document_visible(info,ONLINE_DOC_TOP,ONLINE_DOC_H)){
        action_icon(190,192+dy,2,ICON_INFO,accent);
        fit_label(226,184+dy,577,1,ink,cc_text(CC_TX_ONLINE_NO_DIRECT_UPLOAD));
        fit_label(226,202+dy,577,1,muted,cc_text(CC_TX_ONLINE_PRIVATE_SUB));
    }
    for(unsigned i=0;i<3;i++){
        Rect row=settings_document_row(online_setting_row(i),online_doc_pos);
        if(!settings_document_visible(row,ONLINE_DOC_TOP,ONLINE_DOC_H))continue;
        const bool focus=view->settings_selected==i&&!view->workspace_nav;
        Rect physical=pane_rect(pane_wide,row);
        settings_panel_row(physical,p,focus,i<2);
        pill((Rect){row.x+10,row.y+10,36,36},9,beige);
        action_icon(row.x+19,row.y+19,2,i==0?ICON_SAVE:i==1?ICON_INFO:ICON_TRASH,accent);
        const CcTextId titles[]={CC_TX_ONLINE_EXPORT_ACTION,CC_TX_ONLINE_ALLOW_SHARING,CC_TX_ONLINE_CACHE_TITLE};
        const CcTextId details[]={CC_TX_ONLINE_CHOOSE_THEN_CONFIRM,CC_TX_ONLINE_ALLOW_SHARING_HINT,CC_TX_CLEARING_THE_CACHE_PRESERVES_BACKUPS_A_0219};
        fit_label(row.x+59,row.y+7,row.w-(i==1?145:110),2,ink,cc_text(titles[i]));
        fit_label(row.x+59,row.y+32,row.w-(i==1?145:110),1,muted,cc_text(details[i]));
        if(i==1)setting_switch((Rect){physical.x+physical.w-66,physical.y+15,52,28},p,view->online_sharing,true);
        else action_icon(row.x+row.w-40,row.y+22,2,ICON_PLAY,focus?accent:muted);
    }
    if(437+dy>=ONLINE_DOC_TOP&&437+dy+SETTINGS_SECTION_H<=ONLINE_DOC_TOP+ONLINE_DOC_H)
        settings_panel_heading(sx,437+dy,sw,p,cc_text(CC_TX_ONLINE_SECTION_RESULT));
    Rect status=settings_document_row(online_settings_status,online_doc_pos);
    if(settings_document_visible(status,ONLINE_DOC_TOP,ONLINE_DOC_H)){
        const unsigned phase=view->online_export_phase;
        const bool ready=phase==ONLINE_OK&&view->online_export_receipt.valid,bad=phase==ONLINE_FAILED;
        const uint32_t tone=ready?green:bad?theme_error():muted;
        pill((Rect){status.x+10,status.y+12,36,36},9,icon_mix(cream,tone,52));
        action_icon(status.x+19,status.y+21,2,ready?ICON_CHECK:bad?ICON_INFO:phase==ONLINE_CANCELED?ICON_STOP:ICON_FOLDER,tone);
        fit_label(status.x+59,status.y+2,status.w-71,2,ready||bad?tone:ink,cc_text(ready?(view->online_export_receipt.manual_export?CC_TX_ONLINE_MANUAL_READY:CC_TX_ONLINE_LAST_READY):
            bad?CC_TX_ONLINE_LAST_FAILED:phase==ONLINE_CANCELED?CC_TX_ONLINE_LAST_CANCELED:CC_TX_ONLINE_DESTINATION));
        if(ready){
            fit_label(status.x+59,status.y+25,status.w-71,1,muted,ONLINE_DESTINATION_DIR);
            fit_label(status.x+59,status.y+43,status.w-71,1,ink,view->online_export_receipt.name);
        }else if(bad||phase==ONLINE_CANCELED)cloud_wrap(status.x+59,status.y+28,status.w-71,1,ink,view->online_export_message,2);
        else{
            fit_label(status.x+59,status.y+25,status.w-71,1,ink,ONLINE_DESTINATION_DIR);
            fit_label(status.x+59,status.y+43,status.w-71,1,muted,cc_text(CC_TX_ONLINE_NO_RECEIPT));
        }
    }
    material_content_end(panel_clip);sc_close();
    if(sc_partial_rows)return;
    shortcut_id(proto_settings_back,CC_TX_B_BACK_0208);
    fit_label(282,451,554,1,muted,view->settings_notice[0]?view->settings_notice:cc_text(CC_TX_PRESS_A_OR_TAP_AN_OPTION_0809));
#include "workspace_end.inc"
    if(view->online_plan_stage)draw_online_plan(view);
}
