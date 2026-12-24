/* Full-screen operation and persistent terminal receipt. The only visible
 * action is real (and uses the same rectangle for touch and Wii Remote). */
static void draw_online_export(const UiView *view)
{
    for(int y=0;y<HEIGHT;++y)horizontal(0,y,WIDTH,background);
    card((Rect){48,52,758,394},border,cream);
    const unsigned stage=view->online_export_phase;
    const bool finished=online_terminal(stage);
    const bool pending=view->online_export_cancel_requested&&!finished;
    const bool ready=stage==ONLINE_OK&&view->online_export_receipt.valid;
    const bool canceled=stage==ONLINE_CANCELED;
    const uint32_t status=ready?green:finished&&!canceled?theme_error():accent;
    const CcTextId current[]={CC_TX_ONLINE_PHASE_PREPARE,CC_TX_ONLINE_PHASE_COPY,
        CC_TX_ONLINE_PHASE_VERIFY,CC_TX_ONLINE_PHASE_SAVE};
    const CcTextId labels[]={CC_TX_ONLINE_STEP_PREPARE,CC_TX_ONLINE_STEP_COPY,
        CC_TX_ONLINE_STEP_VERIFY,CC_TX_ONLINE_STEP_SAVE};
    pill((Rect){74,78,50,50},12,beige);action_icon(88,91,3,ICON_SAVE,accent);
    fit_label(140,77,634,3,ink,cc_text(CC_TX_ONLINE_MODAL_TITLE));
    fit_label(140,111,634,1,muted,cc_text(CC_TX_ONLINE_LOCAL_CAPTION));

    if(finished){
        card((Rect){74,143,706,95},status,icon_mix(cream,status,24));
        pill((Rect){91,158,64,64},25,icon_mix(cream,status,72));
        action_icon(105,172,4,ready?ICON_CHECK:canceled?ICON_STOP:ICON_INFO,status);
        fit_label(173,158,585,3,ink,cc_text(ready?CC_TX_ONLINE_RESULT_READY:
            canceled?CC_TX_ONLINE_RESULT_CANCELED:CC_TX_ONLINE_RESULT_FAILED));
        cloud_wrap(174,192,583,1,ink,cc_text(ready?CC_TX_ONLINE_RESULT_SAVED:
            canceled?CC_TX_ONLINE_CANCEL_SUMMARY:CC_TX_ONLINE_FAIL_SUMMARY),2);
        if(ready){
            card((Rect){74,246,706,105},border,cream);
            action_icon(91,261,3,ICON_FOLDER,accent);
            fit_label(129,258,636,2,ink,cc_text(CC_TX_ONLINE_DESTINATION));
            fit_label(89,287,669,1,muted,ONLINE_DESTINATION_DIR);
            fit_label(89,307,669,2,ink,view->online_export_receipt.name);
            fit_label(89,333,669,1,muted,cc_text(view->online_export_receipt.active_account?
                CC_TX_ONLINE_SOURCE_ACTIVE:CC_TX_ONLINE_SOURCE_DUMPLING));
            cloud_wrap(76,358,696,1,muted,cc_text(CC_TX_ONLINE_SENSITIVE),2);
        }else{
            card((Rect){74,246,706,105},border,cream);
            fit_label(89,260,665,2,ink,cc_text(CC_TX_ONLINE_RESULT_DETAIL));
            cloud_wrap(89,291,665,1,muted,view->online_export_message,3);
            fit_label(89,333,665,1,muted,cc_text(CC_TX_ONLINE_NO_NEW_COPY));
            fit_label(76,364,696,1,muted,cc_text(CC_TX_ONLINE_ORIGINAL_SAFE));
        }
        fit_label(76,408,432,1,muted,cc_text(CC_TX_ONLINE_CLOSE_HINT));
        shortcut_id(online_export_action_box,CC_TX_ONLINE_DONE_ACTION);
    }else{
        const unsigned step=(stage>=ONLINE_PREPARE&&stage<=ONLINE_PUBLISH)?stage-1:0;
        card((Rect){74,143,706,90},status,cream);
        action_icon(91,156,3,pending?ICON_STOP:ICON_SAVE,status);
        fit_label(132,152,632,3,ink,cc_text(pending?CC_TX_ONLINE_CANCELING:current[step]));
        fit_label(91,188,672,1,muted,cc_text(pending?CC_TX_ONLINE_CANCEL_PENDING:
            CC_TX_ONLINE_REAL_PROGRESS));
        activity_line(91,211,672);
        for(unsigned i=0;i<4;++i){
            const int x=74+(int)i*179;
            const uint32_t tone=i<step?green:i==step?accent:muted;
            const bool active=i==step;
            card((Rect){x,247,169,74},active?accent:border,active?beige:cream);
            pill((Rect){x+11,257,26,26},13,icon_mix(cream,tone,61));
            if(i<step)action_icon(x+16,262,2,ICON_CHECK,tone);
            else {char number[4];snprintf(number,sizeof(number),"%u",i+1);fit_label(x+21,264,12,1,tone,number);}
            fit_label(x+45,260,118,1,ink,cc_text(labels[i]));
            fit_label(x+12,294,147,1,tone,cc_text(i<step?CC_TX_ONLINE_STEP_DONE:active?
                pending?CC_TX_ONLINE_STEP_STOPPING:CC_TX_ONLINE_STEP_WORKING:CC_TX_ONLINE_STEP_WAIT));
        }
        char size[32],amount[100];
        if(view->online_export_bytes){
            file_browser_size(size,sizeof(size),view->online_export_bytes);
            snprintf(amount,sizeof(amount),cc_text(CC_TX_ONLINE_EXPORT_BYTES),size);
            fit_label(76,336,696,2,ink,amount);
        }else fit_label(76,336,696,2,muted,cc_text(CC_TX_ONLINE_SIZE_PENDING));
        cloud_wrap(76,360,697,1,muted,cc_text(CC_TX_ONLINE_SENSITIVE),2);
        if(online_cancel_allowed(stage,pending))
            shortcut_id(online_export_action_box,CC_TX_B_CANCEL_0202);
        else if(stage==ONLINE_PUBLISH&&!pending)
            fit_label(76,408,702,1,muted,cc_text(CC_TX_ONLINE_FINISHING_LOCK));
        else if(pending)
            fit_label(76,408,702,1,muted,cc_text(CC_TX_ONLINE_CANCEL_PENDING));
    }
}
