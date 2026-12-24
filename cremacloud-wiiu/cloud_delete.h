#pragma once
#include <stdbool.h>
#include <stdint.h>
#include <string.h>

enum { CLOUD_TRASH_IDLE, CLOUD_TRASH_RUNNING, CLOUD_TRASH_OK, CLOUD_TRASH_FAILED };
typedef enum { CLOUD_TRASH_ERROR_NONE,CLOUD_TRASH_ERROR_START,CLOUD_TRASH_ERROR_PERMISSION,
    CLOUD_TRASH_ERROR_LIMIT,CLOUD_TRASH_ERROR_AUTH,CLOUD_TRASH_ERROR_NOT_FOUND,
    CLOUD_TRASH_ERROR_UNCONFIRMED,CLOUD_TRASH_ERROR_OTHER,CLOUD_TRASH_ERROR_APP,
    CLOUD_TRASH_ERROR_OWNER,CLOUD_TRASH_ERROR_CAPABILITY,CLOUD_TRASH_ERROR_POLICY,
    CLOUD_TRASH_ERROR_CHANGED,CLOUD_TRASH_ERROR_METADATA,
    CLOUD_TRASH_ERROR_FORBIDDEN_UNKNOWN } CloudTrashError;
typedef enum { CLOUD_TRASH_STAGE_NONE,CLOUD_TRASH_STAGE_SESSION,
    CLOUD_TRASH_STAGE_METADATA,CLOUD_TRASH_STAGE_PATCH,
    CLOUD_TRASH_STAGE_RECEIPT } CloudTrashStage;
typedef enum { CLOUD_TRASH_REPLY_NONE,CLOUD_TRASH_REPLY_EMPTY,
    CLOUD_TRASH_REPLY_NON_JSON,CLOUD_TRASH_REPLY_JSON_UNKNOWN,
    CLOUD_TRASH_REPLY_REASON,CLOUD_TRASH_REPLY_TRUNCATED } CloudTrashReply;
typedef enum { CLOUD_TRASH_MSG_NONE,CLOUD_TRASH_MSG_FORBIDDEN,CLOUD_TRASH_MSG_SCOPE,
    CLOUD_TRASH_MSG_ACCESS,CLOUD_TRASH_MSG_POLICY,CLOUD_TRASH_MSG_DISABLED,CLOUD_TRASH_MSG_AUTH,
    CLOUD_TRASH_MSG_QUOTA,CLOUD_TRASH_MSG_OTHER } CloudTrashMessage;
typedef struct {
    CloudTrashStage stage;
    CloudTrashReply reply;
    long http;
    CloudTrashMessage message;
    char status[40]; /* Fixed canonical Google status. */
    char reason[64]; /* Fixed allowlist only; never response text, tokens or identifiers. */
} CloudTrashDiagnostic;
static inline CloudTrashError cloud_trash_error(long http,bool transport_ok,bool cancelled,const char *reason)
{
    if(cancelled)return CLOUD_TRASH_ERROR_UNCONFIRMED;
    if(http==401||(reason&&(!strcmp(reason,"invalid_grant")||!strcmp(reason,"invalid_token")||
                            !strcmp(reason,"invalid_client")||!strcmp(reason,"unauthorized_client")||!strcmp(reason,"authError"))))return CLOUD_TRASH_ERROR_AUTH;
    if(reason&&(!strcmp(reason,"invalid_scope")||!strcmp(reason,"insufficient_scope")||
                 !strcmp(reason,"ACCESS_TOKEN_SCOPE_INSUFFICIENT")||!strcmp(reason,"ACCESS_TOKEN_TYPE_UNSUPPORTED")))return CLOUD_TRASH_ERROR_APP;
    if(http==403){
        if(reason&&(!strcmp(reason,"rateLimitExceeded")||!strcmp(reason,"userRateLimitExceeded")||
                    !strcmp(reason,"dailyLimitExceeded")||!strcmp(reason,"quotaExceeded")||!strcmp(reason,"RESOURCE_EXHAUSTED")||
                    !strcmp(reason,"storageQuotaExceeded")||!strcmp(reason,"teamDriveFileLimitExceeded")||!strcmp(reason,"RATE_LIMIT_EXCEEDED")||!strcmp(reason,"QUOTA_EXCEEDED")))
            return CLOUD_TRASH_ERROR_LIMIT;
        if(reason&&(!strcmp(reason,"appNotAuthorizedToFile")||!strcmp(reason,"insufficientPermissions")))return CLOUD_TRASH_ERROR_APP;
        if(reason&&(!strcmp(reason,"domainPolicy")||!strcmp(reason,"admin_policy_enforced")||
                    !strcmp(reason,"teamDriveMembershipRequired")||!strcmp(reason,"cannotModifyInheritedTeamDrivePermission")||!strcmp(reason,"ORG_RESTRICTION_VIOLATION")||!strcmp(reason,"SERVICE_DISABLED")||!strcmp(reason,"accessNotConfigured")||!strcmp(reason,"ACCESS_NOT_CONFIGURED")))return CLOUD_TRASH_ERROR_POLICY;
        if(reason&&(!strcmp(reason,"insufficientFilePermissions")||!strcmp(reason,"cannotTrashRoot")))return CLOUD_TRASH_ERROR_PERMISSION;
        return CLOUD_TRASH_ERROR_FORBIDDEN_UNKNOWN;
    }
    if(http==429)return CLOUD_TRASH_ERROR_LIMIT;
    if(http==404)return CLOUD_TRASH_ERROR_NOT_FOUND;
    if(!transport_ok||http==0||http>=500)return CLOUD_TRASH_ERROR_UNCONFIRMED;
    return CLOUD_TRASH_ERROR_OTHER;
}

enum { CLOUD_TRASH_BUSY_MS=920,CLOUD_TRASH_RESULT_MS=280,CLOUD_TRASH_ERROR_MS=390 };
typedef struct {unsigned phase;uint64_t started;bool visible,settled;}CloudTrashVisual;
static inline bool cloud_trash_terminal(unsigned phase){return phase==CLOUD_TRASH_OK||phase==CLOUD_TRASH_FAILED;}
static inline void cloud_trash_visual_begin(CloudTrashVisual *v,unsigned phase,uint64_t now)
{
    if(!v->visible||v->phase!=phase)*v=(CloudTrashVisual){phase,now,true,false};
}
static inline bool cloud_trash_visual_due(const CloudTrashVisual *v,bool visible,unsigned phase,bool reduce)
{
    return visible&&!reduce&&(phase==CLOUD_TRASH_RUNNING||!v->visible||v->phase!=phase||!v->settled);
}
static inline unsigned cloud_trash_elapsed(const CloudTrashVisual *v,uint64_t now)
{
    uint64_t dt=now>=v->started?now-v->started:0;
    return (unsigned)(dt>UINT32_MAX?UINT32_MAX:dt);
}
static inline unsigned cloud_trash_busy_offset(const CloudTrashVisual *v,uint64_t now,bool reduce,unsigned travel)
{
    if(reduce)return travel/2u;
    unsigned phase=(cloud_trash_elapsed(v,now)%CLOUD_TRASH_BUSY_MS);
    const unsigned half=CLOUD_TRASH_BUSY_MS/2;
    if(phase>half)phase=CLOUD_TRASH_BUSY_MS-phase;
    /* Smooth triangle: stationary briefly at each end, no fake completion. */
    return (unsigned)((uint64_t)travel*phase*phase*(3u*half-2u*phase)/((uint64_t)half*half*half));
}
static inline unsigned cloud_trash_result_span(const CloudTrashVisual *v,uint64_t now,bool reduce,unsigned extent)
{
    unsigned duration=v->phase==CLOUD_TRASH_FAILED?CLOUD_TRASH_ERROR_MS:CLOUD_TRASH_RESULT_MS;
    unsigned elapsed=cloud_trash_elapsed(v,now);
    if(reduce||elapsed>=duration)return extent;
    unsigned remaining=duration-elapsed;
    return extent-(unsigned)((uint64_t)extent*remaining*remaining/((uint64_t)duration*duration));
}
static inline void cloud_trash_visual_presented(CloudTrashVisual *v,uint64_t now,bool reduce)
{
    if(cloud_trash_terminal(v->phase)&&(reduce||cloud_trash_elapsed(v,now)>=
        (v->phase==CLOUD_TRASH_FAILED?CLOUD_TRASH_ERROR_MS:CLOUD_TRASH_RESULT_MS)))v->settled=true;
}
/* Confirm dialogs are cancellable BEFORE dispatch. While a remote mutation
 * is in flight B only hides its view; never claim the request was canceled. */
static inline bool cloud_trash_dismiss(unsigned phase,bool back,bool accept)
{
    return back||(accept&&cloud_trash_terminal(phase));
}
