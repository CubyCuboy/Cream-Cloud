/* This modal occupies the complete logical GamePad canvas, independent of
 * the workspace gutter; TV and DRC scale the same scene. Its receipt remains
 * present until the user deliberately dismisses it. */
static uint32_t online_export_tone(const UiView *view)
{
    const unsigned stage=view->online_export_phase;
    return stage==ONLINE_OK&&view->online_export_receipt.valid?green:
        online_terminal(stage)&&stage!=ONLINE_CANCELED?theme_error():accent;
}
static void draw_online_export(const UiView *view)
{
    for(int y=0;y<HEIGHT;++y)horizontal(0,y,WIDTH,background);
    card(online_export_window,border,cream);
    const unsigned stage=view->online_export_phase;
    const bool finished=online_terminal(stage);
    const bool pending=view->online_export_cancel_requested&&!finished;
    const bool ready=stage==ONLINE_OK&&view->online_export_receipt.valid;
    const bool canceled=stage==ONLINE_CANCELED;
    const uint32_t status=online_export_tone(view);
    const CcTextId current[]={CC_TX_ONLINE_PHASE_PREPARE,CC_TX_ONLINE_PHASE_COPY,
        CC_TX_ONLINE_PHASE_VERIFY,CC_TX_ONLINE_PHASE_SAVE};
    const CcTextId labels[]={CC_TX_ONLINE_STEP_PREPARE,CC_TX_ONLINE_STEP_COPY,
        CC_TX_ONLINE_STEP_VERIFY,CC_TX_ONLINE_STEP_SAVE};
    pill((Rect){42,31,48,48},12,beige);action_icon(55,44,3,ICON_SAVE,accent);
    fit_label(104,31,694,3,ink,cc_text(CC_TX_ONLINE_MODAL_TITLE));
    fit_label(104,65,694,1,muted,cc_text(CC_TX_ONLINE_LOCAL_CAPTION));

    if(finished){
        card(online_export_hero,status,icon_mix(cream,status,24));
        pill((Rect){67,115,68,68},26,icon_mix(cream,status,72));
        action_icon(82,130,4,ready?ICON_CHECK:canceled?ICON_STOP:ICON_INFO,status);
        fit_label(154,114,635,3,ink,cc_text(ready?(view->online_export_receipt.manual_export?CC_TX_ONLINE_MANUAL_READY:CC_TX_ONLINE_RESULT_READY):
            canceled?CC_TX_ONLINE_RESULT_CANCELED:CC_TX_ONLINE_RESULT_FAILED));
        cloud_wrap(154,153,631,1,ink,cc_text(ready?CC_TX_ONLINE_RESULT_SAVED:
            canceled?CC_TX_ONLINE_CANCEL_SUMMARY:CC_TX_ONLINE_FAIL_SUMMARY),2);
        if(ready){
            card(online_export_detail,border,cream);
            action_icon(61,229,3,ICON_FOLDER,accent);
            fit_label(100,227,692,2,ink,cc_text(CC_TX_ONLINE_DESTINATION));
            fit_label(59,258,733,1,muted,ONLINE_DESTINATION_DIR);
            fit_label(59,281,733,2,ink,view->online_export_receipt.name);
            fit_label(59,313,733,1,muted,cc_text(view->online_export_receipt.active_account?
                CC_TX_ONLINE_SOURCE_ACTIVE:CC_TX_ONLINE_SOURCE_DUMPLING));
            char size[32],amount[100];
            file_browser_size(size,sizeof(size),view->online_export_receipt.verified_bytes);
            snprintf(amount,sizeof(amount),cc_text(CC_TX_ONLINE_VERIFIED_BYTES),size);
            fit_label(59,339,733,1,status,amount);
            cloud_wrap(44,376,766,1,muted,cc_text(CC_TX_ONLINE_SENSITIVE),2);
        }else{
            card(online_export_detail,border,cream);
            fit_label(60,229,732,2,ink,cc_text(CC_TX_ONLINE_RESULT_DETAIL));
            cloud_wrap(60,260,732,1,muted,view->online_export_message,3);
            fit_label(60,341,732,1,muted,cc_text(CC_TX_ONLINE_NO_NEW_COPY));
            cloud_wrap(44,376,766,1,muted,cc_text(CC_TX_ONLINE_ORIGINAL_SAFE),2);
        }
        fit_label(44,429,470,1,muted,cc_text(CC_TX_ONLINE_CLOSE_HINT));
        shortcut_id(online_export_action_box,CC_TX_ONLINE_DONE_ACTION);
    }else{
        const unsigned step=(stage>=ONLINE_PREPARE&&stage<=ONLINE_PUBLISH)?stage-1:0;
        card(online_export_hero,status,cream);
        action_icon(60,117,3,pending?ICON_STOP:ICON_SAVE,status);
        fit_label(103,112,690,3,ink,cc_text(pending?CC_TX_ONLINE_CANCELING:current[step]));
        fit_label(59,154,735,1,muted,cc_text(pending?CC_TX_ONLINE_CANCEL_PENDING:
            CC_TX_ONLINE_REAL_PROGRESS));
        /* Motion is composited only for this modal, never retained by the
           shared background motion array. */
        pill(online_export_busy_track,3,border);
        for(unsigned i=0;i<4;++i){
            const int x=42+(int)i*194;
            const uint32_t tone=i<step?green:i==step?accent:muted;
            const bool active=i==step;
            card((Rect){x,216,188,86},active?accent:border,active?beige:cream);
            pill((Rect){x+12,229,30,30},15,icon_mix(cream,tone,61));
            if(i<step)action_icon(x+19,236,2,ICON_CHECK,tone);
            else {char number[4];snprintf(number,sizeof(number),"%u",i+1);fit_label(x+23,238,15,1,tone,number);}
            fit_label(x+50,235,132,1,ink,cc_text(labels[i]));
            fit_label(x+13,275,161,1,tone,cc_text(i<step?CC_TX_ONLINE_STEP_DONE:active?
                pending?CC_TX_ONLINE_STEP_STOPPING:CC_TX_ONLINE_STEP_WORKING:CC_TX_ONLINE_STEP_WAIT));
        }
        card((Rect){42,316,770,47},border,cream);
        char size[32],amount[100];
        if(view->online_export_bytes){
            file_browser_size(size,sizeof(size),view->online_export_bytes);
            snprintf(amount,sizeof(amount),cc_text(CC_TX_ONLINE_EXPORT_BYTES),size);
            fit_label(59,329,730,2,ink,amount);
        }else fit_label(59,329,730,2,muted,cc_text(CC_TX_ONLINE_SIZE_PENDING));
        cloud_wrap(44,376,766,1,muted,cc_text(CC_TX_ONLINE_SENSITIVE),2);
        if(online_cancel_allowed(stage,pending))
            shortcut_id(online_export_action_box,CC_TX_B_CANCEL_0202);
        else if(stage==ONLINE_PUBLISH&&!pending)
            fit_label(44,429,766,1,muted,cc_text(CC_TX_ONLINE_FINISHING_LOCK));
        else if(pending)
            fit_label(44,429,766,1,muted,cc_text(CC_TX_ONLINE_CANCEL_PENDING));
    }
}
