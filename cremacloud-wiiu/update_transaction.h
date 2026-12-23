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
/* Only a locally generated SD-relative path may be displayed/recorded.
 * Never restore a file named in a journal without separate user action. */
static inline bool cc_update_backup_path(const char *s){
    const char prefix[]="wiiu/apps/CreamCloud-Recovery/Previous-";
    if(!s||strncmp(s,prefix,sizeof(prefix)-1))return false;
    const char *p=s+sizeof(prefix)-1;size_t n=strlen(p);
    if(n<6||n>21||strcmp(p+n-5,".wuhb"))return false;
    for(size_t i=0;i<n-5;i++)if(!((p[i]>='0'&&p[i]<='9')||(p[i]>='a'&&p[i]<='f')))return false;
    return true;
}
static inline bool cc_update_recovery_sibling(const char *target,const char *canonical,char *out,size_t n){
    char valid[352];
    if(!cc_update_app_path(target,valid,sizeof(valid))||strcmp(target,valid)||!cc_update_backup_path(canonical))return false;
    const char *last=strrchr(valid,'/'),*name=strrchr(canonical,'/');
    if(!last||!name)return false;
    int used=snprintf(out,n,"%.*s/CreamCloud-Recovery-%s",(int)(last-valid),valid,name+strlen("/Previous-"));
    return used>0&&(size_t)used<n;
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
