        if(view.settings_open && view.settings_page==UI_DEBUG_PAGE && !view.queue_open && !view.alerts_modal){
            CcDebugView *d=&view.debug;
            bool back=hit==UI_BACK || (buttons&VPAD_BUTTON_B);
            if(d->detail){
                if(back || (buttons&VPAD_BUTTON_A)){d->detail=false;dirty=true;}
            }else if(!d->state && back){
                if(d->preview){
                    d->preview=false;d->follow=d->follow_before_preview&&!d->previous;
                    d->focus=d->previous?DBG_UI_PREVIOUS:DBG_UI_CURRENT;d->offset=0;cc_debug_view(d);
                }else{view.settings_page=0;view.settings_selected=UI_DEBUG_SETTINGS_TILE;ui_settings_reveal(&view);}
                view.settings_notice[0]=0;audio_play(SOUND_BACK);dirty=true;
            }else if(!d->state){
                bool changed=false;
                const int dx=(buttons&VPAD_BUTTON_LEFT)?-1:(buttons&VPAD_BUTTON_RIGHT)?1:0;
                const int dy=(buttons&VPAD_BUTTON_UP)?-1:(buttons&VPAD_BUTTON_DOWN)?1:0;
                if(dx||dy){cc_debug_nav(d,dx,dy);changed=true;}
                if(buttons&VPAD_BUTTON_L){cc_debug_page(d,-1);changed=true;}
                if(buttons&VPAD_BUTTON_R){cc_debug_page(d,1);changed=true;}
                if(hit>=DBG_SCROLL_BASE){cc_debug_manual_offset(d,(unsigned)(hit-DBG_SCROLL_BASE));changed=true;}
                const bool partial=hit==DBG_UI_ROW+CC_DBG_ROWS&&d->window.has_next;
                const bool direct=hit>=0&&hit<DBG_SCROLL_BASE&&(cc_debug_control_enabled(d,(unsigned)hit)||partial);
                if(direct)d->focus=(unsigned)hit;
                if(direct || (buttons&VPAD_BUTTON_A) || ((buttons&VPAD_BUTTON_Y)&&d->window.count)){
                    unsigned i=d->focus;
                    if(buttons&VPAD_BUTTON_Y)i=i>=DBG_UI_ROW?i:DBG_UI_ROW;
                    if(cc_debug_control_enabled(d,i)||(partial&&i==DBG_UI_ROW+CC_DBG_ROWS)){
                        if(i>=DBG_UI_ROW){
                            d->selected_event=i-DBG_UI_ROW<d->window.count?d->window.rows[i-DBG_UI_ROW]:d->window.next;
                            ui_debug_scroll_reset();d->detail=true;
                        }
                        else if(d->preview){
                            if(cc_debug_export(i==DBG_UI_SD?1:i==DBG_UI_LAN?2:3)){d->state=1;snprintf(view.settings_notice,sizeof(view.settings_notice),"%s",cc_text(1824));}
                        }else if(i==DBG_UI_CURRENT||i==DBG_UI_PREVIOUS){
                            bool previous=i==DBG_UI_PREVIOUS;
                            if(d->previous!=previous){ui_debug_scroll_reset();d->previous=previous;d->follow=!previous;d->offset=0;view.settings_notice[0]=0;}
                        }else if(i==DBG_UI_ORDER){ui_debug_scroll_reset();d->oldest=!d->oldest;if(cc_debug_live(d))cc_debug_resume(d);else d->offset=0;}
                        else if(i==DBG_UI_FOLLOW){ui_debug_scroll_reset();cc_debug_resume(d);}
                        else if(i==DBG_UI_VERBOSE)cc_debug_set_verbose(!cc_debug_verbose());
                        else if(i>=DBG_UI_ALL&&i<=DBG_UI_ACTIVITY){ui_debug_scroll_reset();d->filter=i-DBG_UI_ALL;if(cc_debug_live(d))cc_debug_resume(d);else d->offset=0;view.settings_notice[0]=0;}
                        else if(i==DBG_UI_REVIEW){
                            if(cc_debug_freeze(d)){ui_debug_scroll_reset();view.settings_notice[0]=0;}
                            else snprintf(view.settings_notice,sizeof(view.settings_notice),"%s",cc_text(1821));
                        }
                        audio_play(SOUND_KEY);changed=true;
                    }
                }
                if(changed||d->generation!=cc_debug_generation()){
                    bool refreshed=cc_debug_view(d);dirty|=refreshed||changed;
                }
            }
            if(d->state){char path[600],name[100];int op=cc_debug_result(path,sizeof(path),name,sizeof(name));
                if(op){d->state=0;int msg=op<0?1826:1825;
                    if(op==2){
                        view.settings_open=false;
                        view.transfer=(UiTransfer){.page=TRANSFER_TARGETS,.multimedia=true};
                        snprintf(view.transfer.media_name,sizeof(view.transfer.media_name),"%s",name);
                        snprintf(view.transfer.media_path,sizeof(view.transfer.media_path),"%s",path);collect_receivers(nearby,nearby_count);
                    }else if(op==3)msg=drive_upload_debug(path,name)?1827:1828;
                    snprintf(view.settings_notice,sizeof(view.settings_notice),"%s",cc_text((CcTextId)msg));dirty=true;
                }}
            buttons=0;hit=UI_NONE;
        }

