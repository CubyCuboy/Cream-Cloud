#pragma once
#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include <stdio.h>
#include "third_party/cJSON.h"

enum { CC_SLOT_LIMIT=24, CC_SLOT_ID_MAX=100 };
typedef struct {char id[160],parent[160],version[32],group[CC_SLOT_ID_MAX+1],label[41],name[160],note[241];} CloudSlotTarget;
static inline bool cc_slot_id(const char *s,size_t max){return s&&*s&&strlen(s)<=max&&strspn(s,"0123456789abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ-_")==strlen(s);}
static inline bool cc_slot_version(const char *s){return s&&*s&&strlen(s)<32&&strspn(s,"0123456789")==strlen(s);}
static inline bool cc_slot_scope_key(const char *s){return s&&strlen(s)==64&&strspn(s,"0123456789abcdef")==64;}
static inline const char *cc_slot_str(const cJSON *o,const char *key){
    const cJSON *v=cJSON_GetObjectItemCaseSensitive(o,key);return cJSON_IsString(v)&&v->valuestring?v->valuestring:"";}
static inline bool cc_slot_label_valid(const char *s){
    if(!s||!*s||strlen(s)>40||*s=='.'||strpbrk(s,"/\\:\r\n"))return false;
    for(const unsigned char *p=(const unsigned char*)s;*p;p++)if(*p<32||*p==127)return false;
    return true;
}
static inline void cc_slot_text(char *out,size_t cap,const char *s){
    size_t n=0;while(*s&&n+1<cap){const unsigned char c=(unsigned char)*s;unsigned z=c<128?1:c>=194&&c<=223?2:c>=224&&c<=239?3:c>=240&&c<=244?4:0;
        if(!z)break;bool valid=true;for(unsigned i=1;i<z;i++)if(!s[i]||((unsigned char)s[i]&192)!=128){valid=false;break;}
        if(!valid||n+z>=cap)break;
        if((c>=32&&c!=127)&&!(z==3&&c==226&&(((unsigned char)s[1]==128&&(unsigned char)s[2]>=170&&(unsigned char)s[2]<=174)||((unsigned char)s[1]==129&&(unsigned char)s[2]>=166&&(unsigned char)s[2]<=169)))){memcpy(out+n,s,z);n+=z;}
        s+=z;}out[n]=0;
}
/* A complete exact receipt is required. Never infer eligibility from name,
   an app kind alone, or an unverified profile ID. */
static inline bool cc_slot_target(const cJSON *item,const char *scope,const char *kind,CloudSlotTarget *out){
    if(!cJSON_IsObject(item)||!cc_slot_scope_key(scope)||!cJSON_IsFalse(cJSON_GetObjectItemCaseSensitive(item,"trashed"))||
       !cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(item,"isAppAuthorized"))||
       strcmp(cc_slot_str(item,"mimeType"),"application/vnd.google-apps.folder"))return false;
    const cJSON *props=cJSON_GetObjectItemCaseSensitive(item,"appProperties"),*parents=cJSON_GetObjectItemCaseSensitive(item,"parents");
    const char *id=cc_slot_str(item,"id"),*version=cc_slot_str(item,"version"),*name=cc_slot_str(item,"name"),
        *group=cc_slot_str(props,"ccSlotGroup"),*label=cc_slot_str(props,"ccSlotName"),*note=cc_slot_str(item,"description");
    const cJSON *par=cJSON_GetArrayItem(parents,0);const char *parent=cJSON_IsString(par)?par->valuestring:"";
    if(strcmp(cc_slot_str(props,"kind"),kind)||strcmp(cc_slot_str(props,"ccSlotScope"),scope)||
       !cc_slot_id(id,CC_SLOT_ID_MAX)||!cc_slot_id(parent,159)||!cc_slot_id(group,CC_SLOT_ID_MAX)||!cc_slot_version(version)||
       !cc_slot_label_valid(label)||!*name||strlen(name)>=sizeof(out->name)||!cJSON_IsArray(parents)||cJSON_GetArraySize(parents)!=1)return false;
    memset(out,0,sizeof(*out));snprintf(out->id,sizeof(out->id),"%s",id);snprintf(out->parent,sizeof(out->parent),"%s",parent);
    snprintf(out->version,sizeof(out->version),"%s",version);snprintf(out->group,sizeof(out->group),"%s",group);
    snprintf(out->label,sizeof(out->label),"%s",label);snprintf(out->name,sizeof(out->name),"%s",name);
    char clean_name[160],clean_label[41];cc_slot_text(clean_name,sizeof(clean_name),name);cc_slot_text(clean_label,sizeof(clean_label),label);
    if(strcmp(clean_name,name)||strcmp(clean_label,label))return false;
    cc_slot_text(out->note,sizeof(out->note),note);return true;
}
static inline bool cc_slot_same(const CloudSlotTarget *a,const CloudSlotTarget *b){
    return !strcmp(a->id,b->id)&&!strcmp(a->parent,b->parent)&&!strcmp(a->version,b->version)&&
           !strcmp(a->group,b->group)&&!strcmp(a->label,b->label)&&!strcmp(a->name,b->name);
}
static inline bool cc_slot_upload_receipt(const cJSON *doc,uint64_t expected){
    const char *id=cc_slot_str(doc,"id"),*size=cc_slot_str(doc,"size");uint64_t value=0;
    if(!cc_slot_id(id,159)||!*size)return false;
    for(const char *p=size;*p;p++){
        if(*p<'0'||*p>'9'||value>(UINT64_MAX-(unsigned)(*p-'0'))/10)return false;value=value*10+(unsigned)(*p-'0');}
    return value==expected;
}
