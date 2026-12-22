#pragma once
/* Worker-only admission for pre-existing named .bin files. Reads never write
 * mtime. Keep old oversized libraries readable rather than purging them. */
#include "cache_sweep.h"
#ifndef CC_COVER_DISK_MAX
#define CC_COVER_DISK_MAX 512
#endif
typedef struct {
    struct {char name[32];uint64_t age;} items[CC_COVER_DISK_MAX];
    size_t count;uint64_t clock;bool scanned,frozen;
} CcDiskCovers;
static inline bool cc_disk_index(CcDiskCovers *p,const char *dir)
{
    if(p->scanned)return !p->frozen;
    DIR *d=opendir(dir);if(!d)return false;
    p->count=0;p->clock=0;p->frozen=false;
    for(;;){
        errno=0;struct dirent *e=readdir(d);
        if(!e){p->frozen=errno!=0;break;}
        if(cc_cache_kind(e->d_name)!=0)continue;
        if(p->count==CC_COVER_DISK_MAX){p->frozen=true;break;}
        size_t i=p->count++;snprintf(p->items[i].name,sizeof(p->items[i].name),"%s",e->d_name);
        p->items[i].age=++p->clock;
    }
    closedir(d);p->scanned=true;return !p->frozen;
}
static inline void cc_disk_hit(CcDiskCovers *p,const char *name)
{
    /* No directory traversal on a read hit; populate index on first miss. */
    if(!p->scanned)return;
    for(size_t i=0;i<p->count;++i)if(!strcmp(p->items[i].name,name)){p->items[i].age=++p->clock;return;}
}
/* A file with the expected name but the wrong magic might be a user's
 * file. Neither replacement nor capacity eviction may touch it. */
static inline bool cc_disk_owned_or_absent(const char *path,size_t exact_size)
{
    struct stat st;
    if(stat(path,&st))return errno==ENOENT;
    if(!S_ISREG(st.st_mode) || st.st_size<0 || (uint64_t)st.st_size!=exact_size)return false;
    FILE *f=fopen(path,"rb");uint32_t magic=0;if(!f)return false;
    bool own=fread(&magic,sizeof(magic),1,f)==1 && magic==UINT32_C(0x43434931);fclose(f);
    return own;
}
static inline bool cc_disk_admit(CcDiskCovers *p,const char *dir,const char *name,size_t exact_size)
{
    if(!dir || !*dir || !name || cc_cache_kind(name)!=0 || !cc_disk_index(p,dir))return false;
    char target[384];int pathlen=snprintf(target,sizeof(target),"%s/%s",dir,name);
    if(pathlen<=0 || (size_t)pathlen>=sizeof(target) || !cc_disk_owned_or_absent(target,exact_size))return false;
    for(size_t i=0;i<p->count;++i)if(!strcmp(p->items[i].name,name)){p->items[i].age=++p->clock;return true;}
    size_t i=p->count;
    if(i==CC_COVER_DISK_MAX){
        i=0;for(size_t j=1;j<p->count;++j)if(p->items[j].age<p->items[i].age)i=j;
        /* Never evict an unknown file, nested directory, capture, save,
         * or picture from outside this app's private cover cache. */
        char path[384];int l=snprintf(path,sizeof(path),"%s/%s",dir,p->items[i].name);
        if(l<=0 || (size_t)l>=sizeof(path) || cc_cache_kind(p->items[i].name)!=0)return false;
        struct stat st;
        if(stat(path,&st)){if(errno!=ENOENT)return false;}
        else{
            if(!S_ISREG(st.st_mode) || st.st_size<0 || (uint64_t)st.st_size!=exact_size)return false;
            FILE *f=fopen(path,"rb");uint32_t magic=0;if(!f)return false;
            bool owned=fread(&magic,sizeof(magic),1,f)==1 && magic==UINT32_C(0x43434931);fclose(f);
            if(!owned || remove(path)!=0)return false;
        }
    }else ++p->count;
    snprintf(p->items[i].name,sizeof(p->items[i].name),"%s",name);
    p->items[i].age=++p->clock;return true;
}
