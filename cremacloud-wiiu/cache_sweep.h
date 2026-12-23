#pragma once
/* Bounded, non-recursive SD maintenance. The caller supplies ONLY its private
 * cache directories. No path, prefix or pattern originates from user input. */
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <dirent.h>
#include <sys/stat.h>
#include <stdio.h>
#include <string.h>
#include <errno.h>
typedef struct CcCacheSweep {
    DIR *dir;
    bool started,done,ok;
    size_t files[5],removed,visited;
    uint64_t bytes[5],freed;
} CcCacheSweep;
enum {CC_CACHE_GROUPS=5,CC_CACHE_INVENTORY=-1};
static inline bool cc_cache_hex(const char *s,size_t n)
{
    for(size_t i=0;i<n;++i)
        if(!(s[i]>='0' && s[i]<='9') && !(s[i]>='a' && s[i]<='f') && !(s[i]>='A' && s[i]<='F'))return false;
    return true;
}
static inline int cc_cache_kind(const char *n)
{
    size_t z=strlen(n);
    if(!strcmp(n,"drive-avatar-v1.bin"))return 1; /* Derived portrait; never credentials. */
    if(z==16 && !strncmp(n,"mii-",4) && cc_cache_hex(n+4,8) && !strcmp(n+12,".bin"))return 1;
    if(z>=27 && z<=29 && !strncmp(n,"game-",5) && cc_cache_hex(n+5,16) && n[21]=='-' && !strcmp(n+z-4,".bin")){
        for(size_t k=22;k<z-4;++k)if(n[k]<'0'||n[k]>'9')return -1;
        if(z>27 && n[22]=='0')return -1;
        return 0;
    }
    if(!strcmp(n,"search-v1.bin")||!strcmp(n,"catalog-v1.bin")||!strcmp(n,"catalog-v2.bin")||
       (z==15 && !strncmp(n,"search-v2-",10) && n[10]>='0' && n[10]<='7' && !strcmp(n+11,".bin")))return 2;
    return -1;
}
static inline void cc_cache_sweep_close(CcCacheSweep *s)
{
    if(s->dir)closedir(s->dir);
    s->dir=NULL;s->done=true;
}
static inline void cc_cache_sweep_step(CcCacheSweep *s,const char *directory,int requested,
                                       int (*classify)(const char *),unsigned budget)
{
    if(s->done)return;
    if(!s->started){
        s->started=true;s->ok=true;
        if(!directory || !*directory || !classify){s->done=true;s->ok=false;return;}
        s->dir=opendir(directory);
        if(!s->dir){s->ok=errno==ENOENT;s->done=true;return;}
    }
    while(budget--){
        errno=0;struct dirent *e=readdir(s->dir);
        if(!e){if(errno)s->ok=false;cc_cache_sweep_close(s);return;}
        s->visited++;
        int k=classify(e->d_name);
        if(k<0 || k>=CC_CACHE_GROUPS || (requested!=CC_CACHE_INVENTORY && requested!=k && !(requested==3 && k<=1)))continue;
        char p[800];struct stat st;
        int z=snprintf(p,sizeof(p),"%s/%s",directory,e->d_name);
        if(z<=0 || (size_t)z>=sizeof(p)){s->ok=false;continue;}
        if(stat(p,&st)){if(errno!=ENOENT)s->ok=false;continue;}
        if(!S_ISREG(st.st_mode) || st.st_size<0)continue;
        ++s->files[k];s->bytes[k]+=(uint64_t)st.st_size;
        if(requested!=CC_CACHE_INVENTORY){
            if(remove(p)){if(errno!=ENOENT)s->ok=false;continue;}
            ++s->removed;s->freed+=(uint64_t)st.st_size;
        }
    }
}
