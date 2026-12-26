#pragma once
#include "cream_paths.h"
#include <stdbool.h>
#include <stdio.h>
#include <string.h>
/* Only date and local generated safe basename may choose the passive
   destination directory. Never treat a report as a save/account. */
static inline bool cc_dbg_name(const char *name,char day[11]){
    if(!name||strncmp(name,"CCDebug-",8))return false;
    const char *s=name+8;if(strlen(s)<23||strlen(s)>40)return false;
    for(unsigned i=0;i<17;++i){
        if(i==4||i==7||i==10){if(s[i]!='-')return false;}
        else if(s[i]<'0'||s[i]>'9')return false;
    }
    if(s[17]!='-'||s[18]<'0'||s[18]>'9')return false;
    const char *q=s+18;while(*q>='0'&&*q<='9')++q;if(strcmp(q,".txt"))return false;
    memcpy(day,s,10);day[10]=0;return true;
}
static inline const char *cc_dbg_packet(const char *path,const char *name,char date[11]){
    if(!path||!cc_dbg_name(name,date))return NULL;
    char expected[196];snprintf(expected,sizeof(expected),CREAM_SD_DIR "/Debug/%s/%s",date,name);
    size_t n=strlen(path),k=strlen(expected);return n>=k&&!strcmp(path+n-k,expected)?path+n-k:NULL;
}

