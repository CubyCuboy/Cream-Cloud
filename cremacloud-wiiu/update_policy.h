#pragma once
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
/* Small, bounded SD journal. An interrupted write to the inactive slot
 * cannot invalidate the last committed options. Never contains peer data. */
enum { CC_UPDATE_NOTICE_MAX=8,CC_UPDATE_NOTICE_READ=1,CC_UPDATE_NOTICE_DISMISSED=2 };
typedef struct {char version[32];unsigned flags;} CcUpdateNotice;
typedef struct {
    uint32_t sequence;
    bool automatic,popups;
    int64_t checked,snooze_until;
    char skipped[32],snoozed[32],failure[192];
    unsigned notice_count;CcUpdateNotice notices[CC_UPDATE_NOTICE_MAX];
} CcUpdatePolicy;
/* Monotonic deadlines never depend on a changed console wall clock. The
 * wall clock only evaluates persisted snooze or GitHub's reset epoch. */
enum { CC_UPDATE_POLL_MS=30000, CC_UPDATE_BACKOFF_MAX_MS=900000,
       CC_UPDATE_SEEN_MAX=31 };
typedef enum { CC_UPDATE_CHECK_OK, CC_UPDATE_CHECK_FAILED, CC_UPDATE_CHECK_CANCELLED } CcUpdateCheckResult;
typedef struct {
    uint64_t next_check_ms, server_until_ms;
    unsigned failures, seen_count;
    bool checking,offer_pending,resume_offer,startup_resolved;
    char pending_version[32], visible_version[32], toast_version[32], seen[CC_UPDATE_SEEN_MAX][32];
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
    CcUpdatePolicy p={0};p.automatic=p.popups=true;return p;
}
static inline bool cc_policy_start(CcUpdateSession *s,const CcUpdatePolicy *p,bool network,bool quiet,uint64_t now){
    if(s->checking||!p->automatic||!network||!quiet||
       now<s->next_check_ms||now<s->server_until_ms)return false;
    s->checking=true;return true;
}
static inline bool cc_policy_offer(const CcUpdatePolicy *p,const char *v,int64_t now){
    for(unsigned i=0;v&&i<p->notice_count&&i<CC_UPDATE_NOTICE_MAX;++i)if((p->notices[i].flags&CC_UPDATE_NOTICE_DISMISSED)&&!strcmp(p->notices[i].version,v))return false;
    return v && *v && p->automatic && strcmp(p->skipped,v)!=0 &&
        !(p->snooze_until>now && strcmp(p->snoozed,v)==0);
}
/* One startup offer per session. Later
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
/* Journal stores bounded exact release identities and user state, not URLs or
 * executable data. A deleted record is a tombstone, preventing re-insertion. */
static inline int cc_policy_notice_index(const CcUpdatePolicy *p,const char *v){
    if(!v||!*v)return -1;for(unsigned i=0;i<p->notice_count&&i<CC_UPDATE_NOTICE_MAX;i++)if(!strcmp(p->notices[i].version,v))return (int)i;return -1;
}
static inline bool cc_policy_notice_version(const char *v){
    if(!v||!*v||strlen(v)>=32)return false;
    for(unsigned part=0;part<3;part++){
        if(*v<'0'||*v>'9'||(*v=='0'&&v[1]>='0'&&v[1]<='9'))return false;
        unsigned n=0;while(*v>='0'&&*v<='9'){if(++n>8)return false;++v;}
        if(part<2&&*v++!='.')return false;
    }
    if(!*v)return true;if(strncmp(v,"-fix",4))return false;v+=4;
    if(*v<'1'||*v>'9')return false;unsigned n=0;while(*v>='0'&&*v<='9'){if(++n>3)return false;++v;}return !*v;
}
static inline bool cc_policy_notice_record(CcUpdatePolicy *p,const char *v){
    if(!cc_policy_notice_version(v)||!strcmp(p->skipped,v)||cc_policy_notice_index(p,v)>=0)return false;
    if(p->notice_count>=CC_UPDATE_NOTICE_MAX){memmove(p->notices,p->notices+1,(CC_UPDATE_NOTICE_MAX-1)*sizeof(p->notices[0]));p->notice_count=CC_UPDATE_NOTICE_MAX-1;}
    CcUpdateNotice *n=&p->notices[p->notice_count++];*n=(CcUpdateNotice){0};snprintf(n->version,sizeof(n->version),"%s",v);return true;
}
static inline bool cc_policy_decode(FILE *f,CcUpdatePolicy *p){
    unsigned seq=0,enabled=0,popups=1,count=0;long long checked=0,snooze=0;char buf[256],skip[34],later[34],failure[194],end[8],extra;
    if(!f||!cc_policy_field(f,buf,sizeof(buf)))return false;
    bool old=!strncmp(buf,"CCUP1 ",6);
    if(old){if(sscanf(buf,"CCUP1 %u %u %lld %lld %c",&seq,&enabled,&checked,&snooze,&extra)!=4)return false;}
    else if(sscanf(buf,"CCUP2 %u %u %u %lld %lld %u %c",&seq,&enabled,&popups,&checked,&snooze,&count,&extra)!=6)return false;
    if(!seq||enabled>1||popups>1||count>CC_UPDATE_NOTICE_MAX||checked<0||snooze<0||!cc_policy_field(f,skip,sizeof(skip))||
       !cc_policy_field(f,later,sizeof(later))||!cc_policy_field(f,failure,sizeof(failure))||strlen(skip)>=sizeof(p->skipped)||
       strlen(later)>=sizeof(p->snoozed)||strlen(failure)>=sizeof(p->failure))return false;
    CcUpdatePolicy next=cc_policy_defaults();next.sequence=seq;next.automatic=enabled!=0;next.popups=popups!=0;next.checked=checked;next.snooze_until=snooze;
    memcpy(next.skipped,skip,strlen(skip)+1);memcpy(next.snoozed,later,strlen(later)+1);memcpy(next.failure,failure,strlen(failure)+1);
    for(unsigned i=0;i<count;i++){
        char v[32];unsigned flags;if(!cc_policy_field(f,buf,sizeof(buf))||sscanf(buf,"%u %31s %c",&flags,v,&extra)!=2||
           flags>3||!cc_policy_notice_version(v)||cc_policy_notice_index(&next,v)>=0)return false;
        CcUpdateNotice *n=&next.notices[next.notice_count++];n->flags=flags;snprintf(n->version,sizeof(n->version),"%s",v);
    }
    if(!cc_policy_field(f,end,sizeof(end))||strcmp(end,"END")||fgetc(f)!=EOF)return false;*p=next;return true;
}
static inline bool cc_policy_encode(FILE *f,const CcUpdatePolicy *p,uint32_t seq){
    if(!f||p->notice_count>CC_UPDATE_NOTICE_MAX||fprintf(f,"CCUP2 %u %u %u %lld %lld %u\n%s\n%s\n%s\n",seq,p->automatic?1:0,p->popups?1:0,
        (long long)p->checked,(long long)p->snooze_until,p->notice_count,p->skipped,p->snoozed,p->failure)<=0)return false;
    for(unsigned i=0;i<p->notice_count;i++)if(!cc_policy_notice_version(p->notices[i].version)||p->notices[i].flags>3||
        fprintf(f,"%u %s\n",p->notices[i].flags,p->notices[i].version)<=0)return false;
    return fputs("END\n",f)>=0;
}
