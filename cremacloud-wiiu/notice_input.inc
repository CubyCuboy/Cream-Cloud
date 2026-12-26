/* The inbox holds only record IDs; a sorted index never authorizes an action. */
static uint64_t inbox_hit_id(int hit){
    if(hit<=NB_ROW&&hit>NB_ROW-4*(ISSUE_LIMIT+1))return ui_inbox_painted((unsigned)(NB_ROW-hit)/4);
    if(hit<=UI_MODAL_ROW0&&hit>UI_MODAL_ROW0-(ISSUE_LIMIT+1))return ui_inbox_painted((unsigned)(UI_MODAL_ROW0-hit));
    return 0;
}
static int inbox_safe_release(int start,uint64_t start_id,int end){
    /* A repaint or a newly opened popup must never change what the press meant. */
    return start==end && start_id==inbox_hit_id(end)?end:UI_NONE;
}
static int inbox_find(const UiView *m,uint64_t id){
    if(!id)return -1;
    unsigned n=m->issue_count+m->offer_pending;
    for(unsigned i=0;i<n;++i)if(ui_inbox_row(m,i).id==id)return (int)i;
    return -1;
}
static bool inbox_match(const LanServer *a,const LanServer *b){
    return a&&b&&a->port&&same_device(a,b)&&!strcmp(a->name,b->name)&&!strcmp(a->type,b->type);
}
static const LanServer *inbox_peer(const LanServer *p,const LanServer *list,size_t n){
    for(size_t j=0;j<n;++j)if(inbox_match(p,&list[j]))return list+j;
    return NULL;
}
/* The sheet owns a snapshot of identity, never a row index. A successful
   heartbeat may heal/delete its inbox row while a manual test is still running. */
static void inbox_probe_begin(bool sim,const LanServer *peer){
    view.inbox_probe_peer=*peer;nc_probe_start(&view.inbox.probe,sim,OSTicksToMilliseconds(OSGetSystemTime()));
    view.inbox.popup=NP_PROBE;view.inbox.feedback=0;
}
static void inbox_probe_job(const LanServer *peer,bool finished,bool ok,int rtt){
    NoticeProbe *p=&view.inbox.probe;
    if(view.inbox.popup!=NP_PROBE||!nc_probe_active(p)||p->sim||!inbox_match(peer,&view.inbox_probe_peer))return;
    if(finished)nc_probe_finish(p,ok,rtt,OSTicksToMilliseconds(OSGetSystemTime()));else p->state=NPR_RUN;
}
static bool inbox_probe_tick(bool sim,OutboundLink *pool){
    NoticeNav *v=&view.inbox;NoticeProbe *p=&v->probe;
    if(!view.alerts_modal||v->popup!=NP_PROBE)return false;
    uint64_t now=OSTicksToMilliseconds(OSGetSystemTime());
    if(sim!=p->sim){v->popup=NP_NONE;return true;}
    if(p->state==NPR_OK&&now>=p->finished&&now-p->finished>=1600){v->popup=NP_NONE;v->feedback=0;return true;}
    if(!nc_probe_active(p)||(p->checked&&now-p->checked<70))return false;
    p->checked=now;
    if(sim){
        const UiView *m=ui_inbox_model(&view);const UiConnection *l=NULL;
        for(size_t j=0;j<m->connection_count;j++)if(inbox_match(&m->connections[j].device,&view.inbox_probe_peer)){l=m->connections+j;break;}
        if(!l || (view.notch_preview_disconnected&1u) || view.notch_preview_probe_peer!=0)
            nc_probe_finish(p,false,-1,now);
        else if(view.inbox_demo.retried&(1u<<SAMPLE_ERROR_LAN))
            nc_probe_finish(p,l->probe_ok&&l->probe_ended!=0,l->probe_ms,now);
    }else{
        bool present=false;
        for(size_t j=0;j<CONNECTION_LIMIT;j++)if(!pool[j].disconnected&&inbox_match(&pool[j].device,&view.inbox_probe_peer)){
            present=true;
            /* Do not adopt a previous heartbeat, RTT or an older probe. */
            if(p->state==NPR_WAIT&&!pool[j].manual_test&&!pool[j].client_test_start&&!pool[j].probe_reveal&&
               now>=p->since+1200)nc_probe_finish(p,false,-1,now);
            break;
        }
        if(!present)nc_probe_finish(p,false,-1,now);
    }
    return !nc_probe_active(p);
}
static void inbox_flag(bool sim,uint64_t id,bool select,bool value){
    if(sim){
        if(!id||id>14)return;
        unsigned bit=1u<<(id-1),*bits=select?&view.inbox_demo.selected:&view.inbox_demo.read;
        if(value)*bits|=bit;else *bits&=~bit;
    }else if(nc_offer_id(id)){
        if(view.offer_pending&&view.offer.serial==(unsigned)id)*(select?&view.offer_chosen:&view.offer_read)=value;
    }else for(unsigned j=0;j<view.issue_count;++j)if(view.issues[j].serial==id){
        if(!select&&view.issues[j].notice_kind==NC_UPDATE&&!update_notice_flag(view.issues[j].update_version,CC_UPDATE_NOTICE_READ,value)){view.inbox.feedback=CC_TX_UP_SAVE_ERROR;break;}
        *(select?&view.issues[j].chosen:&view.issues[j].read)=value;break;
    }
}
static void inbox_delete(bool sim){
    NoticeNav *nav=&view.inbox;
    /* Snapshot IDs and skip outstanding consent. We never cancel a request,
       remove a file or change the queue by deleting an inbox record. */
    const UiView *m=ui_inbox_model(&view);
    unsigned n=m->issue_count+m->offer_pending;bool deleted=false,failed=false;
    for(unsigned j=n;j--;){NoticeRow row=ui_inbox_row(m,j);
        if(row.kind==NC_IN||!nc_marked(row.id,nav->delete_ids,nav->delete_count))continue;
        if(sim){unsigned bit=1u<<(row.id-1);view.inbox_demo.deleted|=bit;view.inbox_demo.selected&=~bit;deleted=true;}
        else if(!nc_offer_id(row.id)){bool ok=remove_transfer_issue(j-m->offer_pending);deleted|=ok;failed|=!ok;}
    }
    const UiView *after=ui_inbox_model(&view);unsigned left=after->issue_count+after->offer_pending;
    if(!left){view.alerts_cursor=0;nav->footer=true;nav->foot_col=NC_BACK;}
    else if(view.alerts_cursor>=left)view.alerts_cursor=left-1;
    nav->target=0;nav->feedback=failed?CC_TX_UP_SAVE_ERROR:0;nav->delete_count=0;nav->exit_ms=nav->exit_frame=0;nav->popup=NP_NONE;if(deleted)audio_play(SOUND_ERASE);
}
static void inbox_start_delete(bool sim,uint64_t ms){
    NoticeNav *v=&view.inbox;v->popup=NP_NONE;
    if(ui_notice_reduced_motion()){inbox_delete(sim);return;}
    v->exit_sim=sim;v->exit_ms=ms?ms:1;v->exit_frame=1;
}
static bool inbox_delete_tick(uint64_t now,bool sim){
    NoticeNav *v=&view.inbox;if(!v->exit_ms)return false;
    if(sim!=v->exit_sim){v->exit_ms=v->delete_count=v->exit_frame=0;return true;}
    unsigned dt=(unsigned)(now>=v->exit_ms?now-v->exit_ms:0);
    if(dt>=192||!view.alerts_modal||ui_notice_reduced_motion()){inbox_delete(sim);return true;}
    unsigned frame=1+((dt/16)*8);
    if(frame==v->exit_frame)return false;v->exit_frame=frame;return true;
}
static unsigned inbox_capabilities(bool sim,NoticeRow row,const TransferIssue *e,
        const LanServer *nearby,size_t count){
    unsigned actions[3],len=nc_actions(row.kind,actions),caps=0;
    if(sim){
        if(row.kind==NC_LINK)return (view.notch_preview_disconnected&1u)?1u<<NA_CONNECT:(1u<<NA_TEST)|(1u<<NA_DROP);
        for(unsigned j=0;j<len;++j)if(actions[j]!=NA_INFO)caps|=1u<<actions[j];return caps;
    }
    if(row.kind==NC_IN){
        const LanOffer *o=lan_pending_offer();
        if(o&&o->serial==(unsigned)row.id)caps=(1u<<NA_ACCEPT)|(1u<<NA_DENY);
    }else if(e){
        if(row.kind==NC_UPDATE){caps=1u<<NA_UPDATE_LATER;
            if(!view.resting)caps|=(1u<<NA_UPDATE_DETAILS)|(1u<<NA_UPDATE_OPEN);return caps;}
        if(row.kind==NC_FILE&&e->media.path[0])caps|=1u<<NA_OPEN;
        if(row.kind==NC_DRIVE&&drive_can_retry_ticket(e->drive_ticket))caps|=1u<<NA_RETRY;
        if(row.kind==NC_LINK){
            if(inbox_peer(&e->notice_peer,view.links,view.link_count))caps|=(1u<<NA_TEST)|(1u<<NA_DROP);
            else if(inbox_peer(&e->notice_peer,nearby,count)&&!e->notice_peer.client_only)caps|=1u<<NA_CONNECT;
        }
        if(row.kind==NC_SEND_FAIL&&e->retry_batch)for(size_t j=0;j<queue_view.count;++j){
            const SendRow *q=queue_view.rows+j;
            if(q->batch!=e->retry_batch||q->target!=e->retry_target||q->attempts!=e->queue_attempt)continue;
            if(q->state==SEND_FAILED&&row.kind==NC_SEND_FAIL)caps|=1u<<NA_RETRY;
            break;
        }
    }
    return caps;
}
static bool inbox_run(bool sim,uint64_t id,unsigned action,OutboundLink *pool,const LanServer *nearby,size_t n,
                      LanServer *closing,size_t *closing_count){
    const UiView *m=ui_inbox_model(&view);int index=inbox_find(m,id);if(index<0)return false;
    NoticeRow row=ui_inbox_row(m,(unsigned)index);
    const TransferIssue *e=nc_offer_id(id)?NULL:&m->issues[index-m->offer_pending];
    if(!(inbox_capabilities(sim,row,e,nearby,n)&(1u<<action)))return false;
    if(sim){
        if(id==1&&(action==NA_ACCEPT||action==NA_DENY))view.demo_alert_outcome[0]=action==NA_ACCEPT?SAMPLE_ACCEPTED:SAMPLE_DENIED;
        else if(action==NA_RETRY)view.inbox_demo.retried|=1u<<(id-1);
        else if(row.kind==NC_LINK){
            /* Seeded diagnostic belongs to PC #0; never borrow the currently focused peer. */
            if(action==NA_DROP){demo_drop_open(0);return true;}
            else if(action==NA_TEST){if(view.notch_preview_disconnected&1u)return false;
                if(!m->connection_count)return false;
                view.notch_preview_probe_peer=0;view.notch_preview_probe=OSGetSystemTime();
                inbox_probe_begin(true,&m->connections[0].device);}
            else if(action==NA_CONNECT){view.notch_preview_disconnected&=~1u;view.inbox_demo.retried|=1u<<(id-1);}
            else return false;
            view.notch_preview_changed=OSGetSystemTime();
        }
        else return false;
        inbox_flag(true,id,false,true);return true;
    }
    if(row.kind==NC_IN){
        /* This popup intentionally grants only once, never persistent trust. */
        lan_resolve_offer(action==NA_ACCEPT?LAN_ONCE:LAN_DENY);return true;
    }
    if(row.kind==NC_UPDATE){
        if(action==NA_UPDATE_LATER)return update_notice_later(e->update_version);
        if((action!=NA_UPDATE_DETAILS&&action!=NA_UPDATE_OPEN)||view.resting)return false;
        if(action==NA_UPDATE_OPEN&&ui_music_custom_is_dirty(&view)){
            view.alerts_modal=false;return ui_music_custom_request_exit(&view,0);
        }
        char version[32];snprintf(version,sizeof(version),"%s",e->update_version);
        (void)update_notice_flag(version,CC_UPDATE_NOTICE_READ,true); /* reading notes remains available if SD is read-only */
        if(action==NA_UPDATE_DETAILS){
            /* The note reader is an overlay, not a destructive navigation.
               Keep the workspace and exact notice identity for B/Cancel. */
            snprintf(view.update_notice_return,sizeof(view.update_notice_return),"%s",version);
            snprintf(view.update_notice_previous_message,sizeof(view.update_notice_previous_message),"%s",view.settings_notice);
        }else{
            view.update_notice_return[0]=0;
            open_section(UI_SETTINGS);view.settings_open=true;view.settings_page=UI_UPDATE_PAGE;view.settings_selected=0;
        }
        view.alerts_modal=false;view.update_confirm=view.update_notes_full=view.update_notes_current=view.update_notes_from_offer=false;
        view.update_scroll=0;view.update_notice_notes=action==NA_UPDATE_DETAILS;view.update_notice_started=false;
        snprintf(view.update_notice_request,sizeof(view.update_notice_request),"%s",version);
        view.settings_notice[0]=0;return true;
    }
    if(action==NA_OPEN){
        if(ui_music_custom_is_dirty(&view)){view.alerts_modal=false;return ui_music_custom_request_exit(&view,0);}
        view.issue_action=*e;bool ok=issue_execute();if(ok)view.alerts_modal=false;return ok;
    }
    if(action==NA_RETRY){
        if(row.kind==NC_DRIVE)return drive_retry_snapshot(e->drive_ticket);
        return send_queue_retry_attempt(e->retry_batch,e->retry_target,e->queue_attempt);
    }
    const LanServer *p=action==NA_CONNECT?inbox_peer(&e->notice_peer,nearby,n):inbox_peer(&e->notice_peer,view.links,view.link_count);
    if(!p)return false;
    if(action==NA_CONNECT)return connection_request_link(pool,p,true);
    if(action==NA_TEST){if(!connection_queue_probe(pool,p,false))return false;inbox_probe_begin(false,p);return true;}
    if(action==NA_DROP){connection_request_drop(pool,p,closing,closing_count);return true;}
    return false;
}
static void inbox_input(int hit,uint32_t btn,bool sim,OutboundLink *pool,const LanServer *nearby,size_t npeer,
                        LanServer *closing,size_t *closing_count){
    NoticeNav *v=&view.inbox;const UiView *m=ui_inbox_model(&view);
    unsigned n=m->issue_count+m->offer_pending;bool back=hit==UI_BACK||!!(btn&VPAD_BUTTON_B);
    if(!n){
        view.alerts_cursor=0;
        /* A live connection test has its own result. An action/confirmation
           whose last notification vanished cannot accept another operation. */
        if(v->popup!=NP_PROBE){v->popup=NP_NONE;v->available=0;v->delete_count=0;}
    }else if(view.alerts_cursor>=n)view.alerts_cursor=n-1;
    if(v->exit_ms)return; /* Outgoing rows cannot intercept the incoming gesture. */
    if(view.alerts_motion_since&&!back)return; /* no targets until the sheet settles */
    if(v->popup==NP_PROBE){
        if(back){
            v->popup=NP_NONE;v->feedback=0;
            /* Errors can be replaced with a fresh record by the shared LAN
               reconciliation. Reopen options only for the same verified peer. */
            if(v->probe.state==NPR_ERR){
                for(unsigned j=0;j<n;j++){NoticeRow row=ui_inbox_row(m,j);
                    if(row.kind!=NC_LINK||j<m->offer_pending)continue;
                    const TransferIssue *e=m->issues+j-m->offer_pending;
                    if(sim?row.id!=v->target:!inbox_match(&view.inbox_probe_peer,&e->notice_peer))continue;
                    v->target=row.id;v->available=inbox_capabilities(sim,row,e,nearby,npeer);v->menu_index=1;v->popup=NP_ACTIONS;break;
                }
            }
        }
        return; /* no duplicate probe, no click-through on disappearing rows */
    }
    if(v->popup==NP_DELETE||v->popup==NP_DISCONNECT){
        if(btn&(VPAD_BUTTON_UP|VPAD_BUTTON_LEFT))v->yes=false;
        if(btn&(VPAD_BUTTON_DOWN|VPAD_BUTTON_RIGHT))v->yes=true;
        if(back||hit==NB_NO||(hit!=NB_YES&&(btn&VPAD_BUTTON_A)&&!v->yes)){v->popup=NP_NONE;v->delete_count=0;return;}
        if(hit==NB_YES||((btn&VPAD_BUTTON_A)&&v->yes)){
            if(v->popup==NP_DELETE)inbox_start_delete(sim,OSTicksToMilliseconds(OSGetSystemTime()));
            else {bool ok=inbox_run(sim,v->target,NA_DROP,pool,nearby,npeer,closing,closing_count);
                v->popup=NP_NONE;v->feedback=ok?CC_TX_NC_EXECUTED:CC_TX_NC_UNAVAILABLE;}
        }return;
    }
    if(v->popup==NP_ACTIONS){
        if(back){v->popup=NP_NONE;v->feedback=0;return;}
        int i=inbox_find(m,v->target);
        if(i<0){v->popup=NP_NONE;v->feedback=CC_TX_NC_UNAVAILABLE;return;}
        NoticeRow row=ui_inbox_row(m,(unsigned)i);
        unsigned arr[3],len=nc_actions(row.kind,arr);
        if(!len){v->popup=NP_NONE;return;}
        if(v->menu_index>=len)v->menu_index=0;
        if(btn&VPAD_BUTTON_DOWN)v->menu_index=(v->menu_index+1)%len;
        if(btn&VPAD_BUTTON_UP)v->menu_index=(v->menu_index+len-1)%len;
        bool tapped=hit<=NB_ACTION&&hit>NB_ACTION-(int)len;
        if(tapped)v->menu_index=(unsigned)(NB_ACTION-hit);
        if(!tapped&&!(btn&VPAD_BUTTON_A))return;
        unsigned action=arr[v->menu_index];
        const TransferIssue *e=nc_offer_id(row.id)?NULL:&m->issues[i-m->offer_pending];
        v->available=inbox_capabilities(sim,row,e,nearby,npeer);
        if(!(v->available&(1u<<action))){v->feedback=row.kind==NC_RECEIVE_FAIL?CC_TX_NC_SOURCE_RETRY:CC_TX_NC_UNAVAILABLE;return;}
        if(action==NA_DROP){
            bool opened=inbox_run(sim,row.id,action,pool,nearby,npeer,closing,closing_count);
            v->popup=NP_NONE;v->feedback=opened?0:CC_TX_NC_UNAVAILABLE;return;
        }
        bool ok=inbox_run(sim,row.id,action,pool,nearby,npeer,closing,closing_count);
        v->feedback=ok?CC_TX_NC_EXECUTED:CC_TX_NC_UNAVAILABLE;
        if(ok){if(action!=NA_TEST)v->popup=NP_NONE;else v->feedback=0;inbox_flag(sim,row.id,false,true);}
        audio_play(ok?SOUND_ACCEPT:SOUND_ERROR);return;
    }
    if(back){view.alerts_modal=false;audio_play(SOUND_BACK);return;}
    if(!n){
        /* The placeholder is never a selectable row: only its visible Close
           remains, with A/B available and no focus on nonexistent actions.
           A stale row/bulk tap is ignored rather than reinterpreted. */
        v->footer=true;v->foot_col=NC_BACK;
        if(hit==NB_FOOT-NC_BACK || (hit==UI_NONE&&(btn&VPAD_BUTTON_A))){
            view.alerts_modal=false;audio_play(SOUND_BACK);
        }
        return;
    }
    if(hit==UI_NONE&&!btn)return;
    v->feedback=0;
    if(btn&VPAD_BUTTON_UP){if(v->footer)v->footer=false;else if(view.alerts_cursor)--view.alerts_cursor;return;}
    if(btn&VPAD_BUTTON_DOWN){if(view.alerts_cursor+1<n&&!v->footer)++view.alerts_cursor;else v->footer=true;return;}
    if(btn&(VPAD_BUTTON_LEFT|VPAD_BUTTON_RIGHT)){
        unsigned *c=v->footer?&v->foot_col:&v->col;unsigned step=(btn&VPAD_BUTTON_RIGHT)?1:3;
        *c=(*c+step)%4;
        if(!v->footer&&n){unsigned i=view.alerts_cursor<n?view.alerts_cursor:n-1;
            NoticeRow row=ui_inbox_row(m,i);const TransferIssue *e=nc_offer_id(row.id)?NULL:&m->issues[i-m->offer_pending];
            unsigned mask=nc_row_buttons(row,inbox_capabilities(sim,row,e,nearby,npeer));
            for(unsigned j=0;j<NC_COLUMNS&&!(mask&(1u<<*c));++j)*c=(*c+step)%4;
        }return;
    }
    int tap=-1;bool trigger=!!(btn&VPAD_BUTTON_A);
    if(hit<=NB_FOOT&&hit>NB_FOOT-4){v->footer=true;v->foot_col=(unsigned)(NB_FOOT-hit);trigger=true;}
    else if(hit<=NB_ROW&&hit>NB_ROW-4*(ISSUE_LIMIT+1)){
        unsigned raw=(unsigned)(NB_ROW-hit);tap=(int)(raw/4);v->col=raw%4;trigger=true;v->footer=false;
    }else if(hit<=UI_MODAL_ROW0&&hit>UI_MODAL_ROW0-(ISSUE_LIMIT+1)){tap=UI_MODAL_ROW0-hit;v->footer=false;}
    if(tap>=0){int current=inbox_find(m,ui_inbox_painted((unsigned)tap));if(current<0)return;view.alerts_cursor=(unsigned)current;}
    if(v->footer&&trigger){
        if(v->foot_col==NC_BACK){view.alerts_modal=false;return;}
        unsigned chosen=0;for(unsigned j=0;j<n;++j)chosen+=ui_inbox_row(m,j).selected;
        v->delete_count=0;bool marked=false;
        for(unsigned j=0;j<n;++j){NoticeRow row=ui_inbox_row(m,j);
            if(v->foot_col==NC_ALL)inbox_flag(sim,row.id,true,chosen!=n);
            else if(row.selected && !row.read && v->foot_col==NC_BULK_READ){inbox_flag(sim,row.id,false,true);marked=true;}
            else if(row.selected&&row.kind!=NC_IN&&v->foot_col==NC_BULK_DELETE)v->delete_ids[v->delete_count++]=row.id;
        }
        if(marked)audio_play(SOUND_MARK);
        if(v->delete_count){v->popup=NP_DELETE;v->yes=false;}
        else if(v->foot_col==NC_BULK_DELETE)v->feedback=CC_TX_NC_DELETE_HELP;
        return;
    }
    if(!n||v->footer)return;
    if(btn&VPAD_BUTTON_Y){v->col=NC_CHOOSE;trigger=true;}
    if(btn&VPAD_BUTTON_X){v->col=NC_READ;trigger=true;}
    if(!trigger)return;
    /* Controller A is also tied to the identity on the last composed frame. */
    uint64_t id=tap>=0?ui_inbox_painted((unsigned)tap):ui_inbox_painted(view.alerts_cursor);
    int i=inbox_find(m,id);if(i<0)return;
    view.alerts_cursor=(unsigned)i;NoticeRow row=ui_inbox_row(m,(unsigned)i);
    const TransferIssue *entry=nc_offer_id(id)?NULL:&m->issues[i-m->offer_pending];
    unsigned row_caps=inbox_capabilities(sim,row,entry,nearby,npeer);
    if(!(nc_row_buttons(row,row_caps)&(1u<<v->col))){
        if(tap>=0)return; /* stale pointer target must not become another action */
        v->col=NC_READ;
    }
    if(v->col==NC_READ){inbox_flag(sim,id,false,!row.read);audio_play(row.read?SOUND_UNMARK:SOUND_MARK);}
    else if(v->col==NC_CHOOSE)inbox_flag(sim,id,true,!row.selected);
    else if(v->col==NC_DELETE){
        if(row.kind==NC_IN){v->feedback=CC_TX_NC_DELETE_HELP;return;}
        v->delete_ids[0]=id;v->delete_count=1;v->popup=NP_DELETE;v->yes=false;
    }else{
        if(row.kind==NC_OUT){v->col=NC_READ;return;}
        v->target=id;v->menu_index=0;v->popup=NP_ACTIONS;
        v->available=row_caps;
        if(!v->available&&row.kind!=NC_INFO)v->feedback=row.kind==NC_RECEIVE_FAIL?CC_TX_NC_SOURCE_RETRY:CC_TX_NC_UNAVAILABLE;
        audio_play(SOUND_OPEN);
    }
}
