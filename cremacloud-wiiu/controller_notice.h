#pragma once
#include "controller_status.h"

/* Independent from input focus: every physically observed controller gets
 * one alert per low-charge episode and one per confirmed disconnect. A
 * missing/invalid sample is never interpreted as an empty battery. */
enum { CC_PAD_NOTICE_LOW=1, CC_PAD_NOTICE_LOST, CC_PAD_NOTICE_SAMPLE_MS=1000,
       CC_PAD_NOTICE_ABSENT_MS=1000, CC_PAD_NOTICE_INTENT_MS=3000, CC_PAD_NOTICE_PRESENT_MS=250 };
typedef struct {
    unsigned kind,low_reads,healthy_reads;
    uint64_t battery_at,absent_at,intent_at,first_seen;
    bool known,connected,low_alerted,sampled,missing,intentional,witnessing;
} CcPadNotice;

static inline unsigned cc_pad_notice_family(unsigned kind)
{return kind==CC_PAD_CLASSIC?CC_PAD_REMOTE:kind;}
static inline void cc_pad_notice_suspend(CcPadNotice *p){
    /* No observations while HOME/background or a deliberately dark LCD.
       Preserve the already-notified low episode, not an old connection. */
    p->connected=p->missing=p->sampled=p->intentional=p->witnessing=false;
    p->low_reads=p->healthy_reads=0;
}
static inline void cc_pad_notice_intent(CcPadNotice *p,uint64_t now){
    *p=(CcPadNotice){.intentional=true,.intent_at=now};
}
static inline bool cc_pad_notice_seen(CcPadNotice *p,unsigned kind,uint64_t now){
    if(kind>=CC_PAD_UNKNOWN)return false;
    if(p->intentional){
        if(now<p->intent_at||now-p->intent_at<CC_PAD_NOTICE_INTENT_MS)return false;
        /* A requested disconnect which never completed must not mute the
           controller indefinitely. Arm it as a new observation. */
        *p=(CcPadNotice){0};
    }
    if(p->known&&cc_pad_notice_family(p->kind)!=cc_pad_notice_family(kind))*p=(CcPadNotice){0};
    p->known=true;p->kind=kind;p->missing=false;
    if(!p->connected){
        if(!p->witnessing||now<p->first_seen){p->witnessing=true;p->first_seen=now;return false;}
        if(now-p->first_seen<CC_PAD_NOTICE_PRESENT_MS)return false;
        p->connected=true;p->witnessing=false;
    }
    return true;
}
static inline bool cc_pad_notice_absent(CcPadNotice *p,uint64_t now){
    if(p->intentional){*p=(CcPadNotice){0};return false;}
    if(!p->known)return false;
    p->witnessing=false;
    if(!p->missing||now<p->absent_at){p->missing=true;p->absent_at=now;return false;}
    if(now-p->absent_at<CC_PAD_NOTICE_ABSENT_MS)return false;
    const bool lost=p->connected;
    *p=(CcPadNotice){0};return lost;
}
static inline bool cc_pad_notice_battery(CcPadNotice *p,CcBattery b,uint64_t now){
    if(!p->connected||p->intentional||cc_pad_notice_family(b.kind)!=cc_pad_notice_family(p->kind))return false;
    if(!b.valid||!b.max||b.level>b.max){p->low_reads=p->healthy_reads=0;return false;}
    if(p->sampled&&now>=p->battery_at&&now-p->battery_at<CC_PAD_NOTICE_SAMPLE_MS)return false;
    p->sampled=true;p->battery_at=now;
    if(b.charging||b.level>1){
        p->low_reads=0;
        if(b.charging||++p->healthy_reads>=2){p->low_alerted=false;p->healthy_reads=0;}
        return false;
    }
    p->healthy_reads=0;
    if(p->low_alerted)return false;
    if(++p->low_reads<2)return false;
    p->low_reads=0;p->low_alerted=true;return true;
}
