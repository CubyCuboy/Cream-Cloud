#pragma once
#include "cream_paths.h"
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

/* This is intentionally not a general NAND file browser. Only these titles
 * roots (+ exact, validated entries beneath them) and known SD backup paths
 * can be enumerated. Caller still must honor the OS filesystem permissions. */
#define SYS_SD_VOLUME "/vol/external01"
#define SYS_USER_TITLES "/vol/storage_mlc01/usr/title"
#define SYS_CORE_TITLES "/vol/storage_mlc01/sys/title"
enum { SYS_PATH_CAP=192, SYS_LABEL_CAP=80, SYS_TITLE_DEPTH=3, SYS_LIST_ROWS=5 };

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
static inline bool sys_title_component(unsigned depth,const char *name)
{
    if(!sys_component(name,16))return false;
    if(depth<2)return strlen(name)==8 && sys_hex(name,8);
    return depth==2 && (sys_equal(name,"content")||sys_equal(name,"meta"));
}
static inline bool sys_title_metadata_file(const char *name)
{
    if(!sys_component(name,SYS_LABEL_CAP))return false;
    if(sys_equal(name,"meta.xml")||sys_equal(name,"iconTex.tga")||sys_equal(name,"bootTvTex.tga")||
       sys_equal(name,"bootDrcTex.tga")||sys_equal(name,"bootLogoTex.tga"))return true;
    const char *dot=strchr(name,'.');
    return dot && (size_t)(dot-name)==8 && sys_hex(name,8) && (sys_equal(dot,".app")||sys_equal(dot,".h3"));
}
static inline bool sys_title_path(char out[SYS_PATH_CAP],bool core,unsigned depth,
                                  const char components[SYS_TITLE_DEPTH][16])
{
    if(depth>SYS_TITLE_DEPTH)return false;
    int used=snprintf(out,SYS_PATH_CAP,"%s",core?SYS_CORE_TITLES:SYS_USER_TITLES);
    if(used<0||used>=SYS_PATH_CAP)return false;
    for(unsigned i=0;i<depth;++i){
        if(!sys_title_component(i,components[i]))return false;
        const int wrote=snprintf(out+used,SYS_PATH_CAP-used,"/%s",components[i]);
        if(wrote<0||wrote>=SYS_PATH_CAP-used)return false;
        used+=wrote;
    }
    return true;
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
