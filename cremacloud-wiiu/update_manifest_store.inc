/* Dual-slot persistent replay floor, separate from user update preferences so
 * an older app/settings rewrite cannot accidentally overwrite this receipt. */
#include "update_manifest_checkpoint.h"
static CcManifestFloor manifest_floor;
static char manifest_floor_paths[2][448];
static int manifest_floor_slot;
static bool manifest_floor_blocked;
typedef enum{MF_SLOT_MISSING,MF_SLOT_VALID,MF_SLOT_INVALID} ManifestFloorSlot;
static ManifestFloorSlot manifest_floor_read(const char *path,CcManifestFloor *record){
    struct stat st;
    if(!path||!*path)return MF_SLOT_INVALID;
    if(probe_path(path,&st)!=0)return errno==ENOENT?MF_SLOT_MISSING:MF_SLOT_INVALID;
    if(!S_ISREG(st.st_mode)||st.st_size<=0||st.st_size>=160)return MF_SLOT_INVALID;
    FILE *f=fopen(path,"rb");if(!f)return MF_SLOT_INVALID;
    bool ok=cc_manifest_floor_decode(f,cc_update_key_id,record);if(fclose(f)!=0)ok=false;
    return ok?MF_SLOT_VALID:MF_SLOT_INVALID;
}
static void manifest_floor_load(const char *mount){
    manifest_floor=(CcManifestFloor){0};manifest_floor_slot=-1;manifest_floor_blocked=false;
    bool invalid=false;
    for(int i=0;i<2;i++){
        manifest_floor_paths[i][0]=0;
        if(!mount||!*mount){invalid=true;continue;}
        int n=snprintf(manifest_floor_paths[i],sizeof(manifest_floor_paths[i]),"%s" CREAM_CONFIG_DIR "/update-feed-%d.cfg",mount,i);
        if(n<=0||n>=(int)sizeof(manifest_floor_paths[i])){manifest_floor_paths[i][0]=0;invalid=true;continue;}
        CcManifestFloor record;ManifestFloorSlot status=manifest_floor_read(manifest_floor_paths[i],&record);
        if(status==MF_SLOT_INVALID)invalid=true;
        if(status!=MF_SLOT_VALID)continue;
        if(record.sequence==manifest_floor.sequence&&memcmp(record.hash,manifest_floor.hash,sizeof(record.hash))){manifest_floor_blocked=true;continue;}
        if(record.sequence>manifest_floor.sequence){manifest_floor=record;manifest_floor_slot=i;}
    }
    /* Missing both on a new installation is valid. Corruption without any
     * surviving valid checkpoint is not silently reinterpreted as first boot. */
    manifest_floor_blocked|=invalid&&manifest_floor_slot<0;
}
static CcManifestFloorResult manifest_floor_accept(const CcManifest *manifest){
    if(manifest_floor_blocked)return CC_MANIFEST_FLOOR_UNAVAILABLE;
    CcManifestFloorResult check=cc_manifest_floor_check(&manifest_floor,manifest);
    if(check!=CC_MANIFEST_FLOOR_ADVANCE)return check;
    int slot=manifest_floor_slot==0?1:0;const char *path=manifest_floor_paths[slot];
    struct stat st;
    if(!path[0])return CC_MANIFEST_FLOOR_UNAVAILABLE;
    if(probe_path(path,&st)==0){if(!S_ISREG(st.st_mode))return CC_MANIFEST_FLOOR_UNAVAILABLE;}
    else if(errno!=ENOENT)return CC_MANIFEST_FLOOR_UNAVAILABLE;
    CcManifestFloor next={.sequence=manifest->sequence};memcpy(next.hash,manifest->fingerprint,sizeof(next.hash));
    FILE *f=fopen(path,"wb");if(!f)return CC_MANIFEST_FLOOR_UNAVAILABLE;
    bool ok=cc_manifest_floor_encode(f,cc_update_key_id,&next)&&flush_file(f);
    if(fclose(f)!=0)ok=false;
    CcManifestFloor confirmed;
    if(!ok||manifest_floor_read(path,&confirmed)!=MF_SLOT_VALID||confirmed.sequence!=next.sequence||
       memcmp(confirmed.hash,next.hash,sizeof(next.hash)))return CC_MANIFEST_FLOOR_UNAVAILABLE;
    manifest_floor=next;manifest_floor_slot=slot;return CC_MANIFEST_FLOOR_OK;
}
