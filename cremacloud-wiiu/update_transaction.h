#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>
#include <string.h>
#include <stdint.h>

/* Aroma supplies this path; never accept a destination from release metadata. */
static inline bool cc_update_app_path(const char *input,char *out,size_t capacity)
{
    if(!input||!out||!capacity)return false;
    if(!strncmp(input,"sd:/",4))input+=4;
    if(*input=='/')++input;
    const size_t n=strlen(input);
    if(n<15||n>=capacity||strncmp(input,"wiiu/apps/",10)||strstr(input,"..")||strstr(input,"//"))return false;
    for(size_t i=0;i<n;++i) {
        unsigned char c=(unsigned char)input[i];
        if(c<32||c==127||c==':'||c=='\\')return false;
    }
    const char *name=strrchr(input,'/');if(!name)return false;++name;
    size_t len=strlen(name);
    if(len<6||strcmp(name+len-5,".wuhb"))return false;
    /* Restrict updates to CreamCloud packages, even if an unexpected executable path is returned. */
    if(strcmp(name,"Cream_Cloud.wuhb")&&strcmp(name,"Cream Cloud.wuhb")&&
       strcmp(name,"cremacloud.wuhb")&&strncmp(name,"Cream-Cloud-WiiU-",17))return false;
    memcpy(out,input,n+1);return true;
}
/* The old release directory was indexed by Aroma. Permanent archives now
 * live outside wiiu/apps, have a non-launchable extension, and contain the
 * original WUHB bytes. Accept legacy journals so interrupted updates survive. */
#define CC_UPDATE_LEGACY_DIR "wiiu/apps/CreamCloud-Recovery"
#define CC_UPDATE_ARCHIVE_DIR "CreamCloud SD/Recovery"
static inline bool cc_update_nonce(const char *s,const char *prefix,const char *suffix,char nonce[17]){
    if(!s||strncmp(s,prefix,strlen(prefix)))return false;
    const char *p=s+strlen(prefix);size_t n=strlen(p),tail=strlen(suffix);
    if(n<=tail||n-tail>16||strcmp(p+n-tail,suffix))return false;
    for(size_t i=0;i<n-tail;i++)if(!((p[i]>='0'&&p[i]<='9')||(p[i]>='a'&&p[i]<='f')))return false;
    memcpy(nonce,p,n-tail);nonce[n-tail]=0;return true;
}
static inline bool cc_update_backup_nonce(const char *s,char nonce[17]){
    return cc_update_nonce(s,CC_UPDATE_LEGACY_DIR "/Previous-",".wuhb",nonce)||
        cc_update_nonce(s,CC_UPDATE_ARCHIVE_DIR "/Previous-",".bak",nonce);
}
static inline bool cc_update_backup_path(const char *s){
    char nonce[17];return cc_update_backup_nonce(s,nonce);
}
static inline bool cc_update_archive_path(const char *canonical,char *out,size_t n){
    char nonce[17];if(!cc_update_backup_nonce(canonical,nonce))return false;
    const int used=snprintf(out,n,CC_UPDATE_ARCHIVE_DIR "/Previous-%s.bak",nonce);
    return used>0&&(size_t)used<n;
}
static inline bool cc_update_recovery_sibling(const char *target,const char *canonical,char *out,size_t n){
    char valid[352],nonce[17];
    if(!cc_update_app_path(target,valid,sizeof(valid))||strcmp(target,valid)||!cc_update_backup_nonce(canonical,nonce))return false;
    const char *last=strrchr(valid,'/');if(!last)return false;
    int used=snprintf(out,n,"%.*s/CreamCloud-Recovery-%s.wuhb",(int)(last-valid),valid,nonce);
    return used>0&&(size_t)used<n;
}
static inline bool cc_update_sibling_archive(const char *target,const char *sibling,char *out,size_t n){
    const char *name=sibling?strrchr(sibling,'/'):NULL;char nonce[17],canonical[128],expected[448];
    if(!name||!cc_update_nonce(name,"/CreamCloud-Recovery-",".wuhb",nonce))return false;
    snprintf(canonical,sizeof(canonical),CC_UPDATE_ARCHIVE_DIR "/Previous-%s.bak",nonce);
    if(!cc_update_recovery_sibling(target,canonical,expected,sizeof(expected))||strcmp(sibling,expected))return false;
    const int used=snprintf(out,n,"%s",canonical);return used>0&&(size_t)used<n;
}
typedef enum {
    CC_UPDATE_APPLY_NOT_STAGED=0, CC_UPDATE_APPLY_OK=1, CC_UPDATE_APPLY_RECOVERY_VISIBLE=2,
    CC_UPDATE_APPLY_UNMOUNT_FAILED=-1, CC_UPDATE_APPLY_BAD_STAGE=-2,
    CC_UPDATE_APPLY_MOVE_OLD_FAILED=-3, CC_UPDATE_APPLY_ROLLED_BACK=-4,
    CC_UPDATE_APPLY_RECOVERY_REQUIRED=-5
} CcUpdateApplyResult;
typedef struct {
    bool (*is_file)(const char *);
    bool (*is_absent)(const char *);
    bool (*verify)(const char *,void *);
    int (*move)(const char *,const char *);
} CcUpdateFs;

/* A verified same-volume archive rename has no destructive copy/delete window.
 * If post-rename verification fails, restore the original pathname when safe.
 * If that rename also fails, keep the bytes at their new deterministic path;
 * boot recovery resolves both names. Never overwrite either location. */
static inline bool cc_update_hide_backup(const CcUpdateFs *fs,const char *old,const char *hidden,void *identity){
    if(!strcmp(old,hidden)||!fs->is_file(old)||!fs->is_absent(hidden)||!fs->verify(old,identity))return false;
    if(fs->move(old,hidden)!=0)return false;
    if(fs->verify(hidden,identity))return true;
    if(fs->is_absent(old))fs->move(hidden,old);
    return false;
}

/* Recovery stays launchable across the rename window. Never overwrite a
 * pre-existing recovery/backup, never delete the current or previous package. */
static inline CcUpdateApplyResult cc_update_swap(const CcUpdateFs *fs,const char *current,
    const char *stage,const char *recovery,const char *backup,void *offer)
{
    if(!fs->is_file(current)||!fs->is_file(stage)||!fs->is_absent(recovery)||
       !fs->is_absent(backup)||!fs->verify(stage,offer))return CC_UPDATE_APPLY_BAD_STAGE;
    if(fs->move(current,recovery)!=0)return CC_UPDATE_APPLY_MOVE_OLD_FAILED;
    if(fs->move(stage,current)!=0) {
        return fs->is_absent(current)&&fs->move(recovery,current)==0?
            CC_UPDATE_APPLY_ROLLED_BACK:CC_UPDATE_APPLY_RECOVERY_REQUIRED;
    }
    if(!fs->verify(current,offer)) {
        if(!fs->is_absent(stage)||fs->move(current,stage)!=0)
            return CC_UPDATE_APPLY_RECOVERY_REQUIRED;
        return fs->move(recovery,current)==0?CC_UPDATE_APPLY_ROLLED_BACK:CC_UPDATE_APPLY_RECOVERY_REQUIRED;
    }
    return fs->move(recovery,backup)==0?CC_UPDATE_APPLY_OK:CC_UPDATE_APPLY_RECOVERY_VISIBLE;
}
