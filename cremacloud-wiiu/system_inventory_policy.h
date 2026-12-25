#pragma once
#include "cream_paths.h"
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

/* Inventory of known SD backup names and sizes only: never enumerate live
 * console storage, read backup contents or mount another filesystem. */
#define SYS_SD_VOLUME "/vol/external01"
enum { SYS_PATH_CAP=192, SYS_LABEL_CAP=80, SYS_LIST_ROWS=5 };

typedef struct {const char *path;bool app;} SystemBackupGroup;
static const SystemBackupGroup sys_backup_groups[]={
    {"/nand",false},{"/nandbackup",false},{"/nanddumper",false},{"/system-backups",false},
    {"/Copias de seguridad del sistema",false},
    {CREAM_SD_DIR "/Copias de seguridad del sistema",false},
    {CREAM_SD_DIR "/Recovery",true},{"/wiiu/apps/CreamCloud-Recovery",true}
};
enum { SYS_BACKUP_GROUP_COUNT=sizeof(sys_backup_groups)/sizeof(sys_backup_groups[0]) };

static inline unsigned char sys_lower(unsigned char c){return c>='A'&&c<='Z'?(unsigned char)(c+32):c;}
static inline bool sys_prefix(const char *name,const char *prefix)
{
    for(;*prefix;++name,++prefix)if(!*name || sys_lower((unsigned char)*name)!=sys_lower((unsigned char)*prefix))return false;
    return true;
}
static inline bool sys_equal(const char *name,const char *match)
{
    return strlen(name)==strlen(match)&&sys_prefix(name,match);
}
static inline bool sys_component(const char *name,size_t cap)
{
    size_t i=0;
    for(;i<cap && name[i];++i){
        const unsigned char c=(unsigned char)name[i],lo=sys_lower(c);
        if(!((lo>='a'&&lo<='z')||(c>='0'&&c<='9')||c=='_'||c=='-'||c=='.'||c==' '))return false;
    }
    return i && i<cap && name[0]!='.' && name[0]!=' ' && name[i-1]!=' ' && name[i-1]!='.';
}
static inline bool sys_hex(const char *name,size_t length)
{
    for(size_t i=0;i<length;++i){
        const unsigned char c=sys_lower((unsigned char)name[i]);
        if(!((c>='0'&&c<='9')||(c>='a'&&c<='f')))return false;
    }
    return true;
}
static inline bool sys_backup_name(const char *name)
{
    if(!sys_component(name,SYS_LABEL_CAP))return false;
    if(sys_equal(name,"slc.bin")||sys_equal(name,"slccmpt.bin")||sys_equal(name,"mlc.bin")||
       sys_equal(name,"wiiu-nand.zip")||sys_equal(name,"nand-backup.zip")||
       sys_equal(name,"wiiu-nand.7z")||sys_equal(name,"nand-backup.7z"))return true;
    if(sys_prefix(name,"mlc.bin.part")){
        const char *tail=name+12;
        const size_t n=strlen(tail);
        if(n<1||n>4)return false;
        for(size_t i=0;i<n;++i)if(tail[i]<'0'||tail[i]>'9')return false;
        return true;
    }
    return false;
}
static inline bool sys_app_archive_name(const char *name)
{
    if(!sys_component(name,SYS_LABEL_CAP)||!sys_prefix(name,"Previous-"))return false;
    const char *dot=strchr(name,'.');
    if(!dot||dot<=name+9||dot>name+41||!sys_hex(name+9,(size_t)(dot-name-9)))return false;
    return sys_equal(dot,".bak")||sys_equal(dot,".wuhb");
}
static inline bool sys_path_join(char out[SYS_PATH_CAP],const char *parent,const char *name)
{
    if(!sys_component(name,SYS_LABEL_CAP))return false;
    int n=snprintf(out,SYS_PATH_CAP,"%s/%s",parent,name);
    return n>0&&n<SYS_PATH_CAP;
}
static inline bool sys_sd_mounted(const char *mount)
{
    if(!mount)return false;
    if(!strncmp(mount,"fs:",3))mount+=3;
    return !strcmp(mount,SYS_SD_VOLUME)||!strcmp(mount,SYS_SD_VOLUME "/");
}

/* Only canonical SD-local paths. A prefix comparison alone would accept
 * /vol/external01/../storage_mlc01 or a stale device-qualified component. */
static inline bool sys_sd_relative(const char *path)
{
    if(!path || *path!='/')return false;
    if(!path[1])return true;
    for(const char *part=path+1;*part;){
        const char *end=part;
        while(*end && *end!='/'){
            if(*end==':' || *end=='\\')return false;
            ++end;
        }
        const size_t n=(size_t)(end-part);
        if(!n || (n==1&&part[0]=='.') || (n==2&&part[0]=='.'&&part[1]=='.'))return false;
        if(!*end)return true;
        if(!end[1])return false;
        part=end+1;
    }
    return false;
}
static inline bool sys_sd_path(const char *path)
{
    const size_t n=sizeof(SYS_SD_VOLUME)-1;
    return path && !strncmp(path,SYS_SD_VOLUME,n) && (!path[n] || sys_sd_relative(path+n));
}
