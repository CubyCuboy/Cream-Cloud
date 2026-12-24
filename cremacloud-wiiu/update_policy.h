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
/* Monotonic deadlines never depend on a changed console wall clock. The
 * wall clock only evaluates persisted snooze or GitHub's reset epoch. */
enum { CC_UPDATE_POLL_MS=30000, CC_UPDATE_BACKOFF_MAX_MS=900000,
       CC_UPDATE_SEEN_MAX=31 };
typedef enum { CC_UPDATE_CHECK_OK, CC_UPDATE_CHECK_FAILED, CC_UPDATE_CHECK_CANCELLED } CcUpdateCheckResult;
typedef struct {
    uint64_t next_check_ms, server_until_ms;
    unsigned failures, seen_count;
    bool checking,offer_pending,resume_offer;
    char pending_version[32], visible_version[32], seen[CC_UPDATE_SEEN_MAX][32];
} CcUpdateSession;
static inline uint64_t cc_update_deadline(uint64_t now,uint64_t delay){
    return UINT64_MAX-now<delay?UINT64_MAX:now+delay;
}
static inline void cc_policy_finished(CcUpdateSession *s,uint64_t now,CcUpdateCheckResult result,uint64_t server_delay){
    s->checking=false;
    uint64_t delay=CC_UPDATE_POLL_MS;
    if(result==CC_UPDATE_CHECK_OK)s->failures=0;
    else if(result==CC_UPDATE_CHECK_FAILED){
        if(s->failures<6)++s->failures;
        delay=(uint64_t)CC_UPDATE_POLL_MS<<s->failures;
        if(delay>CC_UPDATE_BACKOFF_MAX_MS)delay=CC_UPDATE_BACKOFF_MAX_MS;
    }
    /* Do not shorten a rate-limit deadline on a cancellation or manual retry. */
    const uint64_t server=cc_update_deadline(now,server_delay);
    if(server_delay&&server>s->server_until_ms)s->server_until_ms=server;
    s->next_check_ms=cc_update_deadline(now,delay);
    if(s->next_check_ms<s->server_until_ms)s->next_check_ms=s->server_until_ms;
}
static inline void cc_policy_clear_offer(CcUpdateSession *s){
    s->offer_pending=s->resume_offer=false;
    s->pending_version[0]=s->visible_version[0]=0;
}
static inline bool cc_policy_seen(const CcUpdateSession *s,const char *v){
    for(unsigned i=0;i<s->seen_count;++i)if(!strcmp(v,s->seen[i]))return true;
    return false;
}
static inline void cc_policy_observe(CcUpdateSession *s,const char *v){
    if(v&&*v&&strlen(v)<sizeof(s->seen[0])&&s->seen_count<CC_UPDATE_SEEN_MAX&&!cc_policy_seen(s,v))
        snprintf(s->seen[s->seen_count++],sizeof(s->seen[0]),"%s",v);
}
static inline CcUpdatePolicy cc_policy_defaults(void){
    CcUpdatePolicy p={0};p.automatic=true;return p;
}
static inline bool cc_policy_start(CcUpdateSession *s,const CcUpdatePolicy *p,bool network,bool quiet,uint64_t now){
    if(s->checking||!p->automatic||!network||!quiet||
       now<s->next_check_ms||now<s->server_until_ms)return false;
    s->checking=true;return true;
}
static inline bool cc_policy_offer(const CcUpdatePolicy *p,const char *v,int64_t now){
    return v && *v && p->automatic && strcmp(p->skipped,v)!=0 &&
        !(p->snooze_until>now && strcmp(p->snoozed,v)==0);
}
/* One fresh notice per exact verified version in this session. Later
 * suppresses only that version; a newly published Fix may still appear.
 * An interrupted, unanswered visible notice may resume without a new cue. */
static inline void cc_policy_queue_offer(CcUpdateSession *s,const CcUpdatePolicy *p,const char *v,int64_t wall){
    if(!v||!*v){cc_policy_clear_offer(s);return;}
    if(s->offer_pending&&!strcmp(s->pending_version,v))return;
    s->offer_pending=s->resume_offer=false;s->pending_version[0]=0;
    if(!cc_policy_offer(p,v,wall)||strlen(v)>=sizeof(s->pending_version)||
       cc_policy_seen(s,v)||s->seen_count>=CC_UPDATE_SEEN_MAX)return;
    snprintf(s->pending_version,sizeof(s->pending_version),"%s",v);s->offer_pending=true;
}
static inline bool cc_policy_take_offer(CcUpdateSession *s,const CcUpdatePolicy *p,const char *v,int64_t wall,bool *resumed){
    if(resumed)*resumed=false;
    if(!s->offer_pending||strcmp(v,s->pending_version))return false;
    const bool resume=s->resume_offer;
    s->offer_pending=s->resume_offer=false;s->pending_version[0]=0;
    if(!cc_policy_offer(p,v,wall)||strlen(v)>=sizeof(s->visible_version))return false;
    if(!resume){
        if(s->seen_count>=CC_UPDATE_SEEN_MAX||cc_policy_seen(s,v))return false;
        cc_policy_observe(s,v);
    }
    snprintf(s->visible_version,sizeof(s->visible_version),"%s",v);
    if(resumed)*resumed=resume;
    return true;
}
static inline void cc_policy_defer_offer(CcUpdateSession *s,const char *v){
    if(*v&&strlen(v)<sizeof(s->pending_version)&&!strcmp(v,s->visible_version)){
        snprintf(s->pending_version,sizeof(s->pending_version),"%s",v);
        s->offer_pending=s->resume_offer=true;s->visible_version[0]=0;
    }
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
