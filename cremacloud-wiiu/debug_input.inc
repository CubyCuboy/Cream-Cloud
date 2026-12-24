if(view.settings_open && view.settings_page==UI_DEBUG_PAGE && !view.queue_open && !view.alerts_modal){
            CcDebugView *d=&view.debug;
            unsigned controls=d->preview?5:7;
            bool back=hit==UI_BACK || (buttons&VPAD_BUTTON_B);
            bool next=(buttons&VPAD_BUTTON_DOWN)!=0,prev=(buttons&VPAD_BUTTON_UP)!=0;
            if(d->detail){
                if(back || (buttons&VPAD_BUTTON_A)){d->detail=false;dirty=true;}
            }else if(!d->state && back){
                if(d->preview){d->preview=false;d->focus=d->offset=0;cc_debug_view(d);}
                else{view.settings_page=0;view.settings_selected=UI_DEBUG_SETTINGS_TILE;ui_settings_reveal(&view);}
                view.settings_notice[0]=0;audio_play(SOUND_BACK);dirty=true;
            }else if(!d->state){
                if(buttons&VPAD_BUTTON_LEFT)d->focus=d->focus?(d->focus-1):controls-1;
                if(buttons&VPAD_BUTTON_RIGHT)d->focus=(d->focus+1)%controls;
                if(hit>=0 && (unsigned)hit<controls)d->focus=(unsigned)hit;
                if((hit>=0 && (unsigned)hit<controls)||(buttons&VPAD_BUTTON_A)){
                    unsigned i=d->focus;
                    if(d->preview){
                        if(i<2){
                            const unsigned max=d->window.total>CC_DBG_ROWS?d->window.total-CC_DBG_ROWS:0;
                            d->offset=!i?(d->offset>CC_DBG_ROWS?d->offset-CC_DBG_ROWS:0):(d->offset+CC_DBG_ROWS<max?d->offset+CC_DBG_ROWS:max);
                            prev=next=false;
                        }
                        else if(cc_debug_export(i==2?1:i==3?2:3)){d->state=1;snprintf(view.settings_notice,sizeof(view.settings_notice),"%s",cc_text(1824));}
                    }else if(i<3){if(!i)d->previous=!d->previous;else if(i==1)d->filter=(d->filter+1)%4;else d->oldest=!d->oldest;
                        d->offset=0;view.settings_notice[0]=0;
                    }else if(i==3){cc_debug_set_verbose(!cc_debug_verbose());}
                    else if(i<6){
                        const unsigned max=d->window.total>CC_DBG_ROWS?d->window.total-CC_DBG_ROWS:0;
                        d->offset=i==4?(d->offset>CC_DBG_ROWS?d->offset-CC_DBG_ROWS:0):(d->offset+CC_DBG_ROWS<max?d->offset+CC_DBG_ROWS:max);
                        prev=next=false;
                    }
                    else if(cc_debug_freeze(d)){d->focus=0;view.settings_notice[0]=0;}
                    else snprintf(view.settings_notice,sizeof(view.settings_notice),"%s",cc_text(1821));
                    audio_play(SOUND_KEY);
                }
                if((hit>=20 && (unsigned)(hit-20)<d->window.count)||((buttons&VPAD_BUTTON_Y)&&d->window.count)){
                    d->selected_event=d->window.rows[hit>=20?(unsigned)(hit-20):0];d->detail=true;dirty=true;
                }
                if(hit>=DBG_SCROLL_BASE && d->window.total>CC_DBG_ROWS){
                    unsigned max=d->window.total-CC_DBG_ROWS,z=(unsigned)(hit-DBG_SCROLL_BASE);
                    d->offset=z>max?max:z;
                }
                if(next&&d->offset+CC_DBG_ROWS<d->window.total)d->offset++;
                if(prev&&d->offset)d->offset--;
                if(hit!=UI_NONE||buttons||d->generation!=cc_debug_generation())dirty=cc_debug_view(d)||dirty;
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

