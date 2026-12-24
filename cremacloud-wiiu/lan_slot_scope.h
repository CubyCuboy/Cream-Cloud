#pragma once
/* Versioned, canonical lookup key. This is an advisory compatibility check,
 * NEVER an authorization to overwrite a backup or install a save. Only the hash
 * is sent; no raw profile IDs, notes, paths or account records leave the app. */
#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include <string.h>
#include <stdio.h>
enum { CC_SLOT_MAX_PROFILES=128, CC_SLOT_TEXT_CAP=1240, CC_SLOT_SCAN_CAP=64 };
typedef enum { CC_SLOT_UNKNOWN=0,CC_SLOT_GAME=1,CC_SLOT_ACCOUNT=2 } CcSlotKind;
typedef struct { CcSlotKind kind;uint64_t title;bool online;size_t count;uint32_t ids[CC_SLOT_MAX_PROFILES]; } CcSlotScope;
typedef enum { CC_SLOT_PENDING, CC_SLOT_NONE, CC_SLOT_MATCH, CC_SLOT_UNAVAILABLE, CC_SLOT_PARTIAL } CcSlotStatus;
typedef struct { CcSlotStatus status;unsigned matches; } CcSlotLookup;
static inline bool cc_slot_hex64(const char *p){return p&&strlen(p)==64&&strspn(p,"0123456789abcdef")==64;}
static inline bool cc_slot_add(CcSlotScope *s,uint32_t id){
    if(!s||(s->kind==CC_SLOT_ACCOUNT&&!id))return false;
    size_t n=0;while(n<s->count&&s->ids[n]<id)++n;
    if(n<s->count&&s->ids[n]==id)return true;
    if(s->count>=CC_SLOT_MAX_PROFILES)return false;
    memmove(s->ids+n+1,s->ids+n,(s->count-n)*sizeof(s->ids[0]));s->ids[n]=id;s->count++;return true;
}
static inline bool cc_lan_slot_text(const CcSlotScope *s,char out[CC_SLOT_TEXT_CAP]){
    if(!s||!out||!s->count||s->count>CC_SLOT_MAX_PROFILES)return false;
    if(s->kind!=CC_SLOT_GAME&&s->kind!=CC_SLOT_ACCOUNT)return false;
    if(s->kind==CC_SLOT_GAME&&!s->title)return false;
    int used=snprintf(out,CC_SLOT_TEXT_CAP,"CC_SLOT_V1|%c|%016llx|%u|",s->kind==CC_SLOT_GAME?'G':'A',
        (unsigned long long)(s->kind==CC_SLOT_GAME?s->title:0),s->kind==CC_SLOT_ACCOUNT&&s->online?1u:0u);
    if(used<0||used>=CC_SLOT_TEXT_CAP)return false;
    for(size_t i=0;i<s->count;i++){
        if((i&&s->ids[i]<=s->ids[i-1])||(s->kind==CC_SLOT_ACCOUNT&&!s->ids[i]))return false;
        int n=snprintf(out+used,CC_SLOT_TEXT_CAP-(size_t)used,"%s%08x",i?",":"",(unsigned)s->ids[i]);
        if(n<0||n>=CC_SLOT_TEXT_CAP-used)return false;used+=n;
    }
    return true;
}
