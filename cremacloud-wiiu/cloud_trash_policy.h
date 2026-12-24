#pragma once
#include "cloud_delete.h"
#include "third_party/cJSON.h"

/* Google documents these as per-item capability fields. A missing field is
 * an unverified response, not permission. Never read owner names or emails. */
static inline bool cloud_trash_same_id(const cJSON *item,const char *id)
{
    const cJSON *found=cJSON_GetObjectItemCaseSensitive(item,"id");
    return cJSON_IsString(found)&&found->valuestring&&!strcmp(found->valuestring,id);
}
static inline CloudTrashError cloud_trash_preflight(const cJSON *item,const char *id,
    const char *parent,bool folder,bool *already)
{
    *already=false;
    if(!cJSON_IsObject(item)||!cloud_trash_same_id(item,id))return CLOUD_TRASH_ERROR_METADATA;
    const cJSON *trashed=cJSON_GetObjectItemCaseSensitive(item,"trashed");
    if(!cJSON_IsBool(trashed))return CLOUD_TRASH_ERROR_METADATA;
    const cJSON *mime=cJSON_GetObjectItemCaseSensitive(item,"mimeType");
    if(!cJSON_IsString(mime)||!mime->valuestring||!*mime->valuestring)return CLOUD_TRASH_ERROR_METADATA;
    if((!strcmp(mime->valuestring,"application/vnd.google-apps.folder"))!=folder)return CLOUD_TRASH_ERROR_CHANGED;
    if(cJSON_IsTrue(trashed)){*already=true;return CLOUD_TRASH_ERROR_NONE;}
    const cJSON *parents=cJSON_GetObjectItemCaseSensitive(item,"parents"),*p=NULL;
    bool matched=false;
    if(!cJSON_IsArray(parents))return CLOUD_TRASH_ERROR_CHANGED;
    cJSON_ArrayForEach(p,parents)if(cJSON_IsString(p)&&p->valuestring&&!strcmp(p->valuestring,parent))matched=true;
    if(!matched)return CLOUD_TRASH_ERROR_CHANGED;
    const cJSON *app=cJSON_GetObjectItemCaseSensitive(item,"isAppAuthorized");
    if(cJSON_IsFalse(app))return CLOUD_TRASH_ERROR_APP;
    const cJSON *drive=cJSON_GetObjectItemCaseSensitive(item,"driveId");
    const bool shared=cJSON_IsString(drive)&&drive->valuestring&&*drive->valuestring;
    const cJSON *owner=cJSON_GetObjectItemCaseSensitive(item,"ownedByMe");
    if(!shared && cJSON_IsFalse(owner))return CLOUD_TRASH_ERROR_OWNER;
    const cJSON *cap=cJSON_GetObjectItemCaseSensitive(cJSON_GetObjectItemCaseSensitive(item,"capabilities"),"canTrash");
    if(cJSON_IsFalse(cap))return CLOUD_TRASH_ERROR_CAPABILITY;
    if(!cJSON_IsTrue(cap))return CLOUD_TRASH_ERROR_METADATA;
    return CLOUD_TRASH_ERROR_NONE;
}
static inline bool cloud_trash_receipt(const cJSON *item,const char *id)
{
    return cJSON_IsObject(item)&&cloud_trash_same_id(item,id)&&
        cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(item,"trashed"));
}
/* Preserve only documented reason codes, not arbitrary server messages,
 * file identifiers, account data or credentials. Parse structured JSON to
 * avoid accidentally reporting a reason quoted within a message. */
static inline const char *cloud_trash_safe_reason(const cJSON *error)
{
    static const char *const codes[]={
        "appNotAuthorizedToFile","insufficientFilePermissions","insufficientPermissions",
        "ACCESS_TOKEN_SCOPE_INSUFFICIENT","domainPolicy","teamDriveMembershipRequired",
        "cannotModifyInheritedTeamDrivePermission","cannotTrashRoot","forbidden","PERMISSION_DENIED",
        "rateLimitExceeded","userRateLimitExceeded","dailyLimitExceeded","quotaExceeded",
        "notFound","NOT_FOUND","authError","UNAUTHENTICATED","RESOURCE_EXHAUSTED","backendError",
        "invalid","badRequest","INVALID_ARGUMENT","SERVICE_DISABLED","accessNotConfigured"};
    const cJSON *groups[]={cJSON_GetObjectItemCaseSensitive(error,"details"),cJSON_GetObjectItemCaseSensitive(error,"errors")};
    for(unsigned group=0;group<2;group++){
        const cJSON *entry=NULL;
        if(!cJSON_IsArray(groups[group]))continue;
        cJSON_ArrayForEach(entry,groups[group]){
            const cJSON *reason=cJSON_GetObjectItemCaseSensitive(entry,"reason");
            if(cJSON_IsString(reason)&&reason->valuestring)
                for(unsigned i=0;i<sizeof(codes)/sizeof(*codes);i++)if(!strcmp(reason->valuestring,codes[i]))return codes[i];
        }
    }
    const cJSON *status=cJSON_GetObjectItemCaseSensitive(error,"status");
    if(cJSON_IsString(status)&&status->valuestring)
        for(unsigned i=0;i<sizeof(codes)/sizeof(*codes);i++)if(!strcmp(status->valuestring,codes[i]))return codes[i];
    return "";
}
