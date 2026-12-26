#pragma once
#include "cloud_delete.h"
#include <stdio.h>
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
static inline const char *cloud_trash_known_reason(const char *value)
{
    static const char *const codes[]={
        "appNotAuthorizedToFile","insufficientFilePermissions","insufficientPermissions",
        "ACCESS_TOKEN_SCOPE_INSUFFICIENT","domainPolicy","teamDriveMembershipRequired",
        "cannotModifyInheritedTeamDrivePermission","cannotTrashRoot","forbidden","PERMISSION_DENIED",
        "rateLimitExceeded","userRateLimitExceeded","dailyLimitExceeded","quotaExceeded",
        "notFound","NOT_FOUND","authError","UNAUTHENTICATED","RESOURCE_EXHAUSTED","backendError",
        "invalid","badRequest","INVALID_ARGUMENT","SERVICE_DISABLED","accessNotConfigured",
        "storageQuotaExceeded","teamDriveFileLimitExceeded","activeItemCreationLimitExceeded",
        "invalid_grant","invalid_client","unauthorized_client","invalid_scope","invalid_request",
        "invalid_token","insufficient_scope","access_denied","admin_policy_enforced",
        "ACCESS_TOKEN_TYPE_UNSUPPORTED","ACCESS_NOT_CONFIGURED","API_KEY_INVALID","API_KEY_SERVICE_BLOCKED",
        "CONSUMER_INVALID","USER_PROJECT_DENIED","ORG_RESTRICTION_VIOLATION","RATE_LIMIT_EXCEEDED","QUOTA_EXCEEDED",
        "SECURITY_POLICY_VIOLATED","ACCESS_DENIED","accountDisabled","fileOwnerNotMemberOfTeamDrive",
        "notSupportedForAppDataFolderFiles","teamDriveHierarchyTooDeep","teamDriveFileLimitExceeded",
        "cannotMoveItemIntoTeamDrive","sharingRateLimitExceeded","userAccessDenied","methodNotAllowed"};
    if(value)for(unsigned i=0;i<sizeof(codes)/sizeof(*codes);i++)if(!strcmp(value,codes[i]))return codes[i];
    return "";
}
static inline const char *cloud_trash_safe_reason(const cJSON *error)
{
    /* OAuth errors have a top-level string, unlike the Drive error object. */
    if(cJSON_IsString(error))return cloud_trash_known_reason(error->valuestring);
    const cJSON *groups[]={cJSON_GetObjectItemCaseSensitive(error,"details"),cJSON_GetObjectItemCaseSensitive(error,"errors"),cJSON_GetObjectItemCaseSensitive(error,"errorInfo")};
    for(unsigned group=0;group<3;group++){
        const cJSON *entry=NULL;
        if(cJSON_IsObject(groups[group])){
            const cJSON *v=cJSON_GetObjectItemCaseSensitive(groups[group],"reason");
            if(cJSON_IsString(v)){const char *safe=cloud_trash_known_reason(v->valuestring);if(*safe)return safe;}
        }
        if(!cJSON_IsArray(groups[group]))continue;
        cJSON_ArrayForEach(entry,groups[group]){
            const cJSON *reason=cJSON_GetObjectItemCaseSensitive(entry,"reason");
            if(!cJSON_IsString(reason))reason=cJSON_GetObjectItemCaseSensitive(cJSON_GetObjectItemCaseSensitive(entry,"errorInfo"),"reason");
            if(cJSON_IsString(reason)){
                const char *safe=cloud_trash_known_reason(reason->valuestring);
                if(*safe)return safe;
            }
        }
    }
    const cJSON *direct=cJSON_GetObjectItemCaseSensitive(error,"reason");
    if(cJSON_IsString(direct)){
        const char *safe=cloud_trash_known_reason(direct->valuestring);
        if(*safe)return safe;
    }
    const cJSON *status=cJSON_GetObjectItemCaseSensitive(error,"status");
    if(cJSON_IsString(status))return cloud_trash_known_reason(status->valuestring);
    return "";
}

/* Only canonical status tokens are retained. Provider messages can contain file IDs,
 * account details, HTTP URLs and credentials: never render, log or retain them.
 * Classify documented recognizable wording into local, non-personal hints. */
static inline const char *cloud_trash_status(const cJSON *obj)
{
    static const char *const known[]={"PERMISSION_DENIED","UNAUTHENTICATED","NOT_FOUND","RESOURCE_EXHAUSTED",
        "INVALID_ARGUMENT","FAILED_PRECONDITION","UNAVAILABLE","INTERNAL","ABORTED","DEADLINE_EXCEEDED",
        "UNIMPLEMENTED","ALREADY_EXISTS","CANCELLED","UNKNOWN","OUT_OF_RANGE","DATA_LOSS"};
    const cJSON *v=cJSON_GetObjectItemCaseSensitive(obj,"status");
    if(cJSON_IsString(v))for(unsigned i=0;i<sizeof(known)/sizeof(*known);i++)if(!strcmp(v->valuestring,known[i]))return known[i];
    return "";
}
static inline CloudTrashMessage cloud_trash_message(const char *message)
{
    if(!message||!*message)return CLOUD_TRASH_MSG_NONE;
    if(strstr(message,"insufficient authentication scopes")||strstr(message,"insufficient OAuth scope")||strstr(message,"Insufficient Permission: Request had insufficient authentication scopes"))return CLOUD_TRASH_MSG_SCOPE;
    if(strstr(message,"does not have sufficient permissions")||strstr(message,"has not granted the app")||strstr(message,"caller does not have permission")||strstr(message,"The caller does not have permission"))return CLOUD_TRASH_MSG_ACCESS;
    if(strstr(message,"API has not been used in project")||strstr(message,"API is disabled")||strstr(message,"Access Not Configured"))return CLOUD_TRASH_MSG_DISABLED;
    if(strstr(message,"domain policy")||strstr(message,"organization's policy")||strstr(message,"organization policy"))return CLOUD_TRASH_MSG_POLICY;
    if(strstr(message,"Invalid Credentials")||strstr(message,"invalid authentication credentials")||strstr(message,"Invalid authentication credentials"))return CLOUD_TRASH_MSG_AUTH;
    if(strstr(message,"Rate Limit Exceeded")||strstr(message,"rate limit exceeded")||strstr(message,"Quota exceeded")||strstr(message,"quota exceeded"))return CLOUD_TRASH_MSG_QUOTA;
    if(!strcmp(message,"Forbidden")||!strcmp(message,"forbidden")||!strcmp(message,"Permission denied"))return CLOUD_TRASH_MSG_FORBIDDEN;
    return CLOUD_TRASH_MSG_OTHER;
}
static inline CloudTrashMessage cloud_trash_message_json(const cJSON *obj)
{
    const cJSON *msg=cJSON_GetObjectItemCaseSensitive(obj,"message");
    CloudTrashMessage summary=cJSON_IsString(msg)?cloud_trash_message(msg->valuestring):CLOUD_TRASH_MSG_NONE;
    if(summary&&summary!=CLOUD_TRASH_MSG_OTHER)return summary;
    const cJSON *entries=cJSON_GetObjectItemCaseSensitive(obj,"errors"),*e=NULL;
    if(cJSON_IsArray(entries))cJSON_ArrayForEach(e,entries){
        msg=cJSON_GetObjectItemCaseSensitive(e,"message");
        if(cJSON_IsString(msg)){CloudTrashMessage m=cloud_trash_message(msg->valuestring);if(m&&m!=CLOUD_TRASH_MSG_OTHER)return m;if(m)summary=m;}
    }
    return summary;
}
static inline const char *cloud_trash_message_reason(CloudTrashMessage m){
    switch(m){case CLOUD_TRASH_MSG_SCOPE:return "ACCESS_TOKEN_SCOPE_INSUFFICIENT";
        case CLOUD_TRASH_MSG_DISABLED:return "SERVICE_DISABLED";case CLOUD_TRASH_MSG_POLICY:return "domainPolicy";
        case CLOUD_TRASH_MSG_AUTH:return "authError";case CLOUD_TRASH_MSG_QUOTA:return "rateLimitExceeded";
        default:return "";}
}

/* Parse the exact Bearer error parameter in WWW-Authenticate, not an
 * error_description, embedded quotation or arbitrary header text. No header
 * content is retained. Values are the three RFC 6750 fixed error tokens. */
static inline bool cloud_trash_ascii_ci(const char *a,const char *b,size_t n)
{
    for(size_t i=0;i<n;i++){
        unsigned char x=(unsigned char)a[i],y=(unsigned char)b[i];
        if(x>='A'&&x<='Z')x=(unsigned char)(x+'a'-'A');
        if(y>='A'&&y<='Z')y=(unsigned char)(y+'a'-'A');
        if(x!=y)return false;
    }
    return true;
}
static inline const char *cloud_trash_auth_reason(const char *header,size_t n)
{
    while(n&&(*header==' '||*header=='\t')){header++;n--;}
    if(n<7||!cloud_trash_ascii_ci(header,"Bearer ",7))return "";
    size_t i=7;
    while(i<n){
        while(i<n&&(header[i]==' '||header[i]=='\t'||header[i]==','))i++;
        size_t begin=i;
        while(i<n&&((header[i]>='a'&&header[i]<='z')||(header[i]>='A'&&header[i]<='Z')||
                     header[i]=='_'||header[i]=='-'))i++;
        bool key=i-begin==5&&cloud_trash_ascii_ci(header+begin,"error",5);
        while(i<n&&(header[i]==' '||header[i]=='\t'))i++;
        if(i==n||header[i++]!='=')return "";
        while(i<n&&(header[i]==' '||header[i]=='\t'))i++;
        bool quoted=i<n&&header[i]=='"';
        if(quoted)i++;
        size_t start=i;
        while(i<n&&(quoted?header[i]!='"':header[i]!=','&&header[i]!=' '&&header[i]!='\r'&&header[i]!='\n')){
            if(quoted&&header[i]=='\\'&&i+1<n)i++;
            i++;
        }
        if(quoted&&(i==n||header[i]!='"'))return "";
        if(key){
            static const char *const auth[]={"invalid_token","insufficient_scope","invalid_request"};
            for(unsigned a=0;a<sizeof(auth)/sizeof(*auth);a++)
                if(i-start==strlen(auth[a])&&!memcmp(header+start,auth[a],i-start))return auth[a];
        }
        if(quoted)i++;
        while(i<n&&(header[i]==' '||header[i]=='\t'))i++;
        if(i==n||header[i]=='\r'||header[i]=='\n')return "";
        if(header[i++]!=',')return "";
    }
    return "";
}

/* Snapshot only this request's bounded response, before any other Drive
 * call resets the transport buffer. A JSON error may not have a recognized
 * reason; distinguish that case from HTML, no body or truncation. */
static inline CloudTrashDiagnostic cloud_trash_diagnostic(CloudTrashStage stage,long http,
    const char *body,size_t bytes,bool truncated,const char *auth_reason)
{
    CloudTrashDiagnostic d={.stage=stage,.http=http};
    const char *reason="";
    if(truncated)d.reply=CLOUD_TRASH_REPLY_TRUNCATED;
    else if(!body||!bytes)d.reply=CLOUD_TRASH_REPLY_EMPTY;
    else {
        cJSON *doc=memchr(body,0,bytes)?NULL:cJSON_ParseWithLengthOpts(body,bytes+1,NULL,1);
        if(cJSON_IsObject(doc)){
            d.reply=CLOUD_TRASH_REPLY_JSON_UNKNOWN;
            const cJSON *error=cJSON_GetObjectItemCaseSensitive(doc,"error");
            const char *status=cloud_trash_status(error);if(!*status)status=cloud_trash_status(doc);
            snprintf(d.status,sizeof(d.status),"%s",status);
            reason=cloud_trash_safe_reason(error);if(!*reason)reason=cloud_trash_safe_reason(doc);
            d.message=cloud_trash_message_json(error);
            if(!d.message||d.message==CLOUD_TRASH_MSG_OTHER){CloudTrashMessage m=cloud_trash_message_json(doc);if(m)d.message=m;}
            const cJSON *description=cJSON_GetObjectItemCaseSensitive(doc,"error_description");
            if(!d.message&&cJSON_IsString(description))d.message=cloud_trash_message(description->valuestring);
        }else d.reply=CLOUD_TRASH_REPLY_NON_JSON;
        cJSON_Delete(doc);
    }
    /* An explicit Bearer challenge can be more specific than a generic
     * PERMISSION_DENIED status. It may also accompany an empty/HTML reply. */
    const char *header=cloud_trash_known_reason(auth_reason);
    if((!*reason||!strcmp(reason,"PERMISSION_DENIED")||!strcmp(reason,"forbidden"))&&
       (!strcmp(header,"invalid_token")||!strcmp(header,"insufficient_scope")||!strcmp(header,"invalid_request")))
        reason=header;
    /* Preserve the distinction between a reason, status, and classified message. */
    if(!*reason&&*d.status)reason=cloud_trash_known_reason(d.status);
    if(*reason){
        d.reply=CLOUD_TRASH_REPLY_REASON;
        size_t n=strlen(reason);
        if(n<sizeof(d.reason))memcpy(d.reason,reason,n+1);
    }
    return d;
}

/* Scope is optional on a refresh response. If Google explicitly supplies its
 * granted scopes, use exact tokens; do not mistake drive.readonly for write or
 * require a new/broader grant. A previously granted drive scope is only read
 * here; this code requests no scope other than drive.file elsewhere. */
static inline bool cloud_trash_granted_scope(const cJSON *token)
{
    const cJSON *scope=cJSON_GetObjectItemCaseSensitive(token,"scope");
    if(!scope)return true;
    if(!cJSON_IsString(scope)||!scope->valuestring)return false;
    const char *p=scope->valuestring;
    while(*p){
        while(*p==' '||*p=='\t'||*p=='\n'||*p=='\r')p++;
        size_t n=strcspn(p," \t\n\r");
        static const char *const allowed[]={"https://www.googleapis.com/auth/drive.file","https://www.googleapis.com/auth/drive"};
        for(unsigned i=0;i<sizeof(allowed)/sizeof(*allowed);i++)
            if(n==strlen(allowed[i])&&!memcmp(p,allowed[i],n))return true;
        p+=n;
    }
    return false;
}
