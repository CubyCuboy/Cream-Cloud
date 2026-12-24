/* Only direct, updater-owned archives with a matching receipt AND a
 * still-downloadable exact release may be retired. No recursive scan; no
 * path from a receipt or catalog is ever used as a filesystem name. */
enum { CC_RECOVERY_KEEP=3, CC_RECOVERY_SCAN_MAX=128 };
typedef struct {
    char relative[128];
    UpdateOffer identity;
    Version parsed;
    bool protected,keep;
} RecoveryRetentionEntry;
static bool retention_hidden(const char *relative){
    char checked[128];
    return cc_update_archive_path(relative,checked,sizeof(checked))&&!strcmp(checked,relative);
}
static bool retention_paths(const char *relative,char payload[768],char receipt[800]){
    if(!mount_path[0]||!retention_hidden(relative))return false;
    int n=snprintf(payload,768,"%s/%s",mount_path,relative);
    if(n<=0||n>=768)return false;
    n=snprintf(receipt,800,"%s.meta",payload);
    return n>0&&n<800;
}
static bool retention_same(const UpdateOffer *a,const UpdateOffer *b){
    return a->bytes==b->bytes&&!strcmp(a->version,b->version)&&!memcmp(a->sha,b->sha,sizeof(a->sha));
}
static bool retention_downloadable(const UpdateCatalog *catalog,const UpdateOffer *identity){
    const CatalogRelease *entry=catalog_at(catalog,catalog_find(catalog,identity->version));
    return entry&&entry->asset.bytes&&retention_same(&entry->asset,identity);
}
static int retention_order(const void *a,const void *b){
    const RecoveryRetentionEntry *x=a,*y=b;
    if(x->protected!=y->protected)return x->protected?-1:1;
    int relation=compare_version(y->parsed,x->parsed);if(relation)return relation;
    return strcmp(x->relative,y->relative); /* Nonces are not wall-clock timestamps. */
}
static bool retention_reverify(const RecoveryRetentionEntry *entry){
    char payload[768],receipt[800];UpdateOffer now;
    return !atomic_load(&canceled)&&retention_paths(entry->relative,payload,receipt)&&
        recovery_receipt(receipt,&now)&&retention_same(&now,&entry->identity)&&apply_verify(payload,&now);
}
/* Called only after a verified complete swap (with its new rollback receipt)
 * or an explicit metadata check after a healthy boot. The anchor itself must
 * be a verified recoverable archive, even if it is absent from the catalog.
 * The other protected path is the prior boot journal, if still in use.
 * A NULL anchor is permitted only on the healthy manual, journal-free route:
 * choose the newest exact downloadable verified archive without creating a
 * trial receipt or claiming it was the previously installed package. */
static void retain_recovery(const UpdateCatalog *catalog,const char *anchor,const char *previous,const char *installed){
    char folder[512],anchor_path[768],anchor_receipt[800];struct stat st;UpdateOffer anchor_identity;
    const bool discover=anchor==NULL;
    if(!catalog||!catalog->count||atomic_load(&canceled))return;
    if(!discover&&(!retention_paths(anchor,anchor_path,anchor_receipt)||
       !recovery_receipt(anchor_receipt,&anchor_identity)||!apply_verify(anchor_path,&anchor_identity)))return;
    /* No create or traversal: the archive directory must already exist. */
    int n=snprintf(folder,sizeof(folder),"%s/" CC_UPDATE_ARCHIVE_DIR,mount_path);
    if(n<=0||n>=(int)sizeof(folder)||probe_path(folder,&st)!=0||!S_ISDIR(st.st_mode))return;
    char parent[352];n=snprintf(parent,sizeof(parent),"%s" CREAM_SD_DIR,mount_path);
    if(n<=0||n>=(int)sizeof(parent)||probe_path(parent,&st)!=0||!S_ISDIR(st.st_mode))return;
    RecoveryRetentionEntry *entries=calloc(CC_RECOVERY_SCAN_MAX,sizeof(*entries));
    if(!entries)return;
    DIR *dir=opendir(folder);unsigned count=0;bool safe=dir!=NULL,anchor_seen=false;
    while(safe&&!atomic_load(&canceled)){
        errno=0;struct dirent *item=readdir(dir);
        if(!item){if(errno)safe=false;break;}
        char relative[128],payload[768],receipt[800];UpdateOffer identity;Version parsed;
        int length=snprintf(relative,sizeof(relative),CC_UPDATE_ARCHIVE_DIR "/%s",item->d_name);
        if(length<=0||length>=(int)sizeof(relative)||!retention_paths(relative,payload,receipt))continue;
        const bool is_anchor=anchor&&!strcmp(relative,anchor);
        const bool protect=is_anchor||(previous&&*previous&&!strcmp(relative,previous))||
            !strcmp(payload,running_app)||!strcmp(payload,staged_app)||!strcmp(payload,recovery_candidate);
        /* No deletion of unreceipted legacy archives, unknown/private builds,
         * files without an exact available release, or invalid payloads. */
        if(!recovery_receipt(receipt,&identity)||!parse_version(identity.version,&parsed)||
            (!protect&&!retention_downloadable(catalog,&identity))||!apply_verify(payload,&identity))continue;
        if(is_anchor&&!retention_same(&anchor_identity,&identity)){safe=false;break;}
        if(count==CC_RECOVERY_SCAN_MAX){safe=false;break;} /* Incomplete inventory: never prune. */
        RecoveryRetentionEntry *entry=&entries[count++];
        snprintf(entry->relative,sizeof(entry->relative),"%s",relative);
        entry->identity=identity;entry->parsed=parsed;entry->protected=protect;
        anchor_seen|=is_anchor;
    }
    if(dir&&closedir(dir)!=0)safe=false;
    if(!safe||(!discover&&!anchor_seen)||atomic_load(&canceled)){free(entries);return;}
    qsort(entries,count,sizeof(*entries),retention_order);
    if(discover){
        /* The ordered inventory contains only receipt+SHA verified public
         * candidates, apart from protected paths. Never infer a prior version
         * from a filename, and never adopt the active/staged package. */
        for(unsigned i=0;i<count;i++)if(!entries[i].protected&&
            retention_downloadable(catalog,&entries[i].identity)&&
            (!installed||strcmp(entries[i].identity.version,installed)!=0)){
            entries[i].protected=true;anchor_seen=true;break;
        }
        if(!anchor_seen){free(entries);return;}
        qsort(entries,count,sizeof(*entries),retention_order);
    }
    unsigned kept=0;
    for(unsigned i=0;i<count;i++){
        RecoveryRetentionEntry *entry=&entries[i];bool duplicate=false;
        for(unsigned j=0;j<i;j++)if(entries[j].keep&&!strcmp(entries[j].identity.version,entry->identity.version)){duplicate=true;break;}
        /* Immediate rollback is always retained, even if it duplicates a
         * version or is newer than the installed version (after downgrade). */
        entry->keep=entry->protected||(!duplicate&&kept<CC_RECOVERY_KEEP&&
            (!installed||strcmp(entry->identity.version,installed)!=0));
        if(entry->keep){kept++;if(!retention_reverify(entry)){free(entries);return;}}
    }
    for(unsigned i=0;i<count&&!atomic_load(&canceled);i++){
        RecoveryRetentionEntry *entry=&entries[i];
        char payload[768],receipt[800];UpdateOffer now;
        if(entry->keep||entry->protected||!retention_downloadable(catalog,&entry->identity)||
           !retention_paths(entry->relative,payload,receipt)||!retention_reverify(entry))continue;
        /* Payload first: failed deletion keeps its receipt; interruption after
         * deletion may leave metadata, which is never treated as a backup. */
        if(!atomic_load(&canceled)&&unlink(payload)==0&&recovery_receipt(receipt,&now)&&
           retention_same(&now,&entry->identity))unlink(receipt);
    }
    free(entries);
}
