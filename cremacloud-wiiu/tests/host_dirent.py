"""Small MSVC directory adapter, only for temporary fixture trees."""
windows_shim=r'''
#pragma once
#include <io.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <stdio.h>
#include <sys/stat.h>
#ifndef S_ISREG
#define S_ISREG(m) (((m) & _S_IFMT)==_S_IFREG)
#endif
struct dirent{char d_name[300];};
typedef struct{intptr_t h;int first;struct _finddata_t d;struct dirent out;} DIR;
static DIR *opendir(const char *name){
    DIR *r=calloc(1,sizeof *r);if(!r)return NULL;
    char p[512];snprintf(p,sizeof p,"%s/*",name);
    r->h=_findfirst(p,&r->d);if(r->h==-1){free(r);return NULL;}r->first=1;return r;
}
static struct dirent *readdir(DIR *r){
    if(!r->first && _findnext(r->h,&r->d)){if(errno==ENOENT)errno=0;return NULL;}
    r->first=0;snprintf(r->out.d_name,sizeof(r->out.d_name),"%s",r->d.name);return &r->out;
}
static int closedir(DIR *r){int result=_findclose(r->h);free(r);return result;}
'''
