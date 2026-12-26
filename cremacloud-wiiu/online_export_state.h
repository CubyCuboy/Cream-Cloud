#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "cream_paths.h"

enum { ONLINE_PREPARE=1,ONLINE_COPY,ONLINE_VERIFY,ONLINE_PUBLISH,ONLINE_OK,ONLINE_FAILED,ONLINE_CANCELED };
typedef struct {
    bool valid,active_account,manual_export;
    uint64_t verified_bytes; /* Published copy, not an estimate or partial operation. */
    char name[64]; /* Exact relative output below ONLINE_DESTINATION_DIR. */
} OnlineExportReceipt;
typedef enum { ONLINE_SCOPE_NONE,ONLINE_SCOPE_DUMPLING,ONLINE_SCOPE_ACTIVE } OnlineExportScope;
typedef struct {
    OnlineExportScope scope;
    uint32_t profile;
    bool manual,confirmed;
} OnlineExportPlan;
/* No external transfer capability exists for archives containing console keys.
 * Explicitly selected and confirmed source -> SD (normal or manual export);
 * never change scope silently when the desired source is unavailable. */
static inline bool online_plan_can_start(const OnlineExportPlan *p,bool sharing_allowed)
{
    return p && p->confirmed && (!p->manual||sharing_allowed) &&
        ((p->scope==ONLINE_SCOPE_DUMPLING&&p->profile==0) ||
         (p->scope==ONLINE_SCOPE_ACTIVE&&p->profile>=0x80000000u&&p->profile!=0xffffffffu));
}
#define ONLINE_DESTINATION_DIR "SD:" CREAM_CONFIG_DIR "/Online/"

static inline bool online_terminal(unsigned phase)
{
    return phase==ONLINE_OK || phase==ONLINE_FAILED || phase==ONLINE_CANCELED;
}
static inline bool online_cancel_allowed(unsigned phase,bool requested)
{
    return !requested && phase>=ONLINE_PREPARE && phase<ONLINE_PUBLISH;
}
/* Prepare the display path from the same generated identifier as the staged
 * directory. It becomes a receipt only after the validated rename succeeds. */
static inline bool online_receipt_prepare(OnlineExportReceipt *out,unsigned long long id,bool dumpling)
{
    memset(out,0,sizeof(*out));
    const int n=snprintf(out->name,sizeof(out->name),"Online-%llx%s",id,dumpling?"":"/Active-account.zip");
    if(n<=0 || n>=(int)sizeof(out->name))return false;
    out->active_account=!dumpling;
    return true;
}
static inline unsigned online_result_phase(bool ok,bool canceled)
{
    return ok?ONLINE_OK:canceled?ONLINE_CANCELED:ONLINE_FAILED;
}
typedef enum { ONLINE_ACTION_NONE,ONLINE_ACTION_CANCEL,ONLINE_ACTION_DISMISS } OnlineExportAction;
static inline OnlineExportAction online_export_action(unsigned phase,bool busy,bool done,bool pending_cancel,
                                                       bool tap_action,bool confirm,bool back)
{
    if(busy){
        /* A only acknowledges a finished result; it must not cancel a copy. */
        return !done && online_cancel_allowed(phase,pending_cancel) && (tap_action||back)
            ?ONLINE_ACTION_CANCEL:ONLINE_ACTION_NONE;
    }
    return online_terminal(phase)&&(tap_action||confirm||back)?ONLINE_ACTION_DISMISS:ONLINE_ACTION_NONE;
}


/* The terminal scene appears immediately. Only its decorative accent eases
 * into place; the busy indicator cannot survive a completed/canceled job.
 * Start the clock once that scene has actually been painted and uploaded. */
enum { ONLINE_RESULT_MOTION_MS=260, ONLINE_BUSY_MOTION_MS=1600 };
typedef struct {
    unsigned phase;
    uint64_t started;
    bool visible,settled;
} OnlineExportVisual;
static inline void online_visual_begin(OnlineExportVisual *v,unsigned phase,uint64_t now)
{
    if(!v->visible||v->phase!=phase){
        const OnlineExportVisual fresh={phase,now,true,false};*v=fresh;
    }
}
static inline bool online_visual_due(const OnlineExportVisual *v,unsigned phase,bool reduced)
{
    if(reduced)return false;
    return !online_terminal(phase)||!v->visible||v->phase!=phase||!v->settled;
}
static inline unsigned online_visual_result_span(const OnlineExportVisual *v,uint64_t now,bool reduced,unsigned extent)
{
    const uint64_t elapsed=now>=v->started?now-v->started:0;
    if(reduced||elapsed>=ONLINE_RESULT_MOTION_MS)return extent;
    const uint64_t left=ONLINE_RESULT_MOTION_MS-elapsed;
    return extent-(unsigned)(extent*left*left/(ONLINE_RESULT_MOTION_MS*ONLINE_RESULT_MOTION_MS));
}
static inline unsigned online_visual_busy_offset(const OnlineExportVisual *v,uint64_t now,bool reduced,unsigned range)
{
    if(reduced)return 0;
    unsigned elapsed=(unsigned)((now>=v->started?now-v->started:0)%ONLINE_BUSY_MOTION_MS);
    unsigned half=ONLINE_BUSY_MOTION_MS/2;
    if(elapsed>half)elapsed=ONLINE_BUSY_MOTION_MS-elapsed;
    return range*elapsed/half;
}
static inline void online_visual_presented(OnlineExportVisual *v,uint64_t now,bool reduced)
{
    if(online_terminal(v->phase)&&(reduced||(now>=v->started&&now-v->started>=ONLINE_RESULT_MOTION_MS)))
        v->settled=true;
}
