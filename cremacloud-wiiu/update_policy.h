#pragma once
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
/* Small, bounded SD journal. An interrupted write to the inactive slot
 * cannot invalidate the last committed options. Never contains peer data. */
typedef struct {
    uint32_t sequence;
    bool automatic;
    int64_t checked,snooze_until;
    char skipped[32],snoozed[32],failure[192];
} CcUpdatePolicy;
typedef struct { bool session_checked,offer_pending; } CcUpdateSession;
static inline CcUpdatePolicy cc_policy_defaults(void){
    CcUpdatePolicy p={0};p.automatic=true;return p;
}
static inline bool cc_policy_start(CcUpdateSession *s,const CcUpdatePolicy *p,bool network,bool quiet){
    if(s->session_checked||!p->automatic||!network||!quiet)return false;
    s->session_checked=true;return true;
}
static inline bool cc_policy_offer(const CcUpdatePolicy *p,const char *v,int64_t now){
    return v && *v && p->automatic && strcmp(p->skipped,v)!=0 &&
        !(p->snooze_until>now && strcmp(p->snoozed,v)==0);
}
static inline bool cc_policy_field(FILE *f,char *s,size_t n){
    if(!fgets(s,(int)n,f))return false;
    char *e=strchr(s,'\n');if(!e)return false;*e=0;return true;
}
static inline bool cc_policy_decode(FILE *f,CcUpdatePolicy *p){
    unsigned seq=0,enabled=0;long long checked=0,snooze=0;char buf[256],skip[34],later[34],failure[194],end[8],extra;
    if(!f||!cc_policy_field(f,buf,sizeof(buf))||
        sscanf(buf,"CCUP1 %u %u %lld %lld %c",&seq,&enabled,&checked,&snooze,&extra)!=4||
        !seq||enabled>1||checked<0||snooze<0||!cc_policy_field(f,skip,sizeof(skip))||
        !cc_policy_field(f,later,sizeof(later))||!cc_policy_field(f,failure,sizeof(failure))||
        !cc_policy_field(f,end,sizeof(end))||strcmp(end,"END")||fgetc(f)!=EOF||
        strlen(skip)>=sizeof(p->skipped)||strlen(later)>=sizeof(p->snoozed)||strlen(failure)>=sizeof(p->failure))return false;
    *p=cc_policy_defaults();p->sequence=seq;p->automatic=enabled!=0;p->checked=checked;p->snooze_until=snooze;
    memcpy(p->skipped,skip,strlen(skip)+1);memcpy(p->snoozed,later,strlen(later)+1);memcpy(p->failure,failure,strlen(failure)+1);return true;
}
static inline bool cc_policy_encode(FILE *f,const CcUpdatePolicy *p,uint32_t seq){
    return f && fprintf(f,"CCUP1 %u %u %lld %lld\n%s\n%s\n%s\nEND\n",seq,p->automatic?1:0,
        (long long)p->checked,(long long)p->snooze_until,p->skipped,p->snoozed,p->failure)>0;
}
