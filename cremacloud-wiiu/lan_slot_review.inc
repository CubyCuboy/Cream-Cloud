/* Foreground transfer review: the worker receives only an immutable selection
 * and verified destination snapshots. No ZIP or send begins before review. */
static bool save_scope_valid(const UiTransfer *t);
typedef struct{
    pthread_t thread;
    bool active,has_scope,received;
    BackupInfo received_selection;bool received_partial;char received_path[600];
    atomic_bool stop,done;
    CcSlotScope scope;
    unsigned checked;size_t count;
    LanServer targets[QUEUE_MAX_TARGETS];
    atomic_uint states[QUEUE_MAX_TARGETS],matches[QUEUE_MAX_TARGETS];
} LanSlotReview;
static LanSlotReview slot_review;
static bool slot_review_running(void){return !atomic_load(&slot_review.stop);}
static void *slot_review_run(void *unused){
    (void)unused;
    for(size_t i=0;i<slot_review.count&&slot_review_running();++i){
        if(!(slot_review.checked&(1u<<i)))continue;
        CcSlotLookup result=slot_review.has_scope?lan_slot_query(&slot_review.targets[i],&slot_review.scope,slot_review_running):
            (CcSlotLookup){CC_SLOT_UNAVAILABLE,0};
        atomic_store(&slot_review.matches[i],result.matches);
        atomic_store(&slot_review.states[i],result.status);
    }
    atomic_store(&slot_review.done,true);return NULL;
}
static void slot_review_stop(void){
    if(slot_review.active){
        atomic_store(&slot_review.stop,true);
        pthread_join(slot_review.thread,NULL);slot_review.active=false;
    }
}
static bool build_lan_slot_scope(const UiTransfer *t,CcSlotScope *s){
    *s=(CcSlotScope){0};
    if(t->account){
        if(!account_scope_valid(t)||!account_online_valid(t->account_online))return false;
        s->kind=CC_SLOT_ACCOUNT;s->online=t->account_online==ACCOUNT_ONLINE_INCLUDE;
        if(t->account_scope_selection>=t->account_scope_count){
            for(size_t i=0;i<t->account_scope_count;++i)if(!cc_slot_add(s,t->account_scope_ids[i]))return false;
        }else if(!cc_slot_add(s,t->account_scope_ids[t->account_scope_selection]))return false;
        return s->count>0;
    }
    if(t->received){
        BackupInfo info;bool partial=drive_get_selection(&info);
        if(!partial)info=drive_view()->backup;
        if(info.game_count!=1||info.multiple_games||!info.count||!info.title_id)return false;
        s->kind=CC_SLOT_GAME;s->title=info.title_id;
        for(size_t i=0;i<info.count;++i)if(!cc_slot_add(s,info.profiles[i].id))return false;
        return s->count>0;
    }
    if(t->profile_backup||(t->selection&&!view.save_detail)||!save_scope_valid(t))return false;
    SaveExport save;
    if(!saves_export_info(view.game_selected,&save)||!save.title_id)return false;
    s->kind=CC_SLOT_GAME;s->title=save.title_id;
    for(size_t i=0;i<saves_profile_count();++i){
        if(t->selection?!view.marked_profiles[i]:!t->all&&i!=view.profile_selected)continue;
        uint32_t id;const char *name;
        if(!saves_export_profile(i,&id,&name)||!cc_slot_add(s,id))return false;
    }
    return s->count>0;
}
static bool begin_lan_slot_review(UiTransfer *t){
    if(slot_review.active&&!atomic_load(&slot_review.done)){atomic_store(&slot_review.stop,true);return false;}
    slot_review_stop();
    slot_review.received=t->received;
    slot_review.received_path[0]=0;slot_review.received_partial=false;
    if(t->received){const char *path=drive_opened_path();if(!path||!*path||strlen(path)>=sizeof(slot_review.received_path))return false;
        snprintf(slot_review.received_path,sizeof slot_review.received_path,"%s",path);
        slot_review.received_partial=drive_get_selection(&slot_review.received_selection);
        if(!slot_review.received_partial)slot_review.received_selection=drive_view()->backup;
    }
    slot_review.has_scope=build_lan_slot_scope(t,&slot_review.scope);
    slot_review.checked=t->checked;slot_review.count=t->count;
    memcpy(slot_review.targets,t->devices,t->count*sizeof(t->devices[0]));
    atomic_store(&slot_review.stop,false);atomic_store(&slot_review.done,false);
    t->lan_slot_first=0;t->lan_slot_ready=false;t->lan_slot_approved=false;t->lan_slot_painted=false;
    for(size_t i=0;i<t->count;i++){
        atomic_store(&slot_review.states[i],CC_SLOT_PENDING);atomic_store(&slot_review.matches[i],0);
        t->lan_slot_state[i]=CC_SLOT_PENDING;t->lan_slot_matches[i]=0;
    }
    if(pthread_create(&slot_review.thread,NULL,slot_review_run,NULL)){
        for(size_t i=0;i<t->count;i++)atomic_store(&slot_review.states[i],CC_SLOT_UNAVAILABLE);
        atomic_store(&slot_review.done,true);
    }else slot_review.active=true;
    t->page=TRANSFER_LAN_REVIEW;return true;
}
static bool slot_review_poll(UiTransfer *t){
    bool changed=false;bool done=atomic_load(&slot_review.done);
    for(size_t i=0;i<t->count;i++){
        if(!(t->checked&(1u<<i)))continue;
        unsigned state=atomic_load(&slot_review.states[i]),matches=atomic_load(&slot_review.matches[i]);
        if(state==CC_SLOT_PENDING&&done)state=CC_SLOT_UNAVAILABLE;
        if(state!=t->lan_slot_state[i]||matches!=t->lan_slot_matches[i]){
            t->lan_slot_state[i]=state;t->lan_slot_matches[i]=matches;changed=true;
        }
    }
    if(done&&slot_review.active){pthread_join(slot_review.thread,NULL);slot_review.active=false;}
    if(t->lan_slot_ready!=done){t->lan_slot_ready=done;changed=true;}
    return changed;
}
static bool slot_review_unchanged(const UiTransfer *t){
    if(!t->lan_slot_ready||!t->lan_slot_painted||slot_review.checked!=t->checked||slot_review.count!=t->count||slot_review.received!=t->received)return false;
    if(t->received){
        const char *p=drive_opened_path();BackupInfo b;bool partial=drive_get_selection(&b);if(!partial)b=drive_view()->backup;
        const BackupInfo *a=&slot_review.received_selection;
        if(!p||strcmp(p,slot_review.received_path)||partial!=slot_review.received_partial||b.title_id!=a->title_id||b.count!=a->count||b.game_count!=a->game_count||b.multiple_games!=a->multiple_games||b.count>BACKUP_PROFILES||b.game_count>BACKUP_GAMES||memcmp(b.games,a->games,b.game_count*sizeof(b.games[0])))return false;
        for(size_t i=0;i<b.count;i++)if(b.profiles[i].id!=a->profiles[i].id)return false;
    }
    for(size_t i=0;i<t->count;++i)if(t->checked&(1u<<i)){
        const LanServer *a=&slot_review.targets[i],*b=&t->devices[i];
        if(a->port!=b->port||a->client_only!=b->client_only||strcmp(a->host,b->host)||strcmp(a->name,b->name)||strcmp(a->type,b->type)||
            !includes_device(view.links,view.link_count,b))return false;
        bool live=false;for(size_t k=0;k<view.link_count;k++){const LanServer *d=&view.links[k];
            if(d->port==b->port&&d->client_only==b->client_only&&!strcmp(d->host,b->host)&&!strcmp(d->name,b->name)&&!strcmp(d->type,b->type)){live=true;break;}}
        if(!live)return false;
    }
    CcSlotScope current;bool supported=build_lan_slot_scope(t,&current);
    if(supported!=slot_review.has_scope)return false;
    if(supported){char a[65],b[65];if(!lan_slot_scope_hash(&current,a)||!lan_slot_scope_hash(&slot_review.scope,b)||strcmp(a,b))return false;}
    return t->account?account_scope_valid(t)&&account_online_valid(t->account_online):save_scope_valid(t);
}
