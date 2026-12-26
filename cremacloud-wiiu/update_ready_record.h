#pragma once
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <stdbool.h>
#include <string.h>
#include "update_manifest_limits.h"
#include "update_policy.h"
#include "update_transaction.h"

/* A receipt locates an already staged file. It is NOT authorization: on
 * reopening, the original signed envelope and exact package must reverify. */
typedef struct {
    uint32_t generation;
    char base[32],version[32],target[352];
    char *envelope;size_t length;
} CcReadyRecord;
static inline void cc_ready_free(CcReadyRecord *r){if(r){free(r->envelope);*r=(CcReadyRecord){0};}}
static inline bool cc_ready_read(FILE *f,CcReadyRecord *r){
    CcReadyRecord t={0};char line[96],safe[352],extra;
    unsigned generation,length;
    if(!f||!r||!cc_policy_field(f,line,sizeof(line))||
       sscanf(line,"CCREADY1 %u %u %c",&generation,&length,&extra)!=2||
       !generation||!length||length>CC_MANIFEST_MAX_ENVELOPE||
       !cc_policy_field(f,t.base,sizeof(t.base))||!t.base[0]||
       !cc_policy_field(f,t.version,sizeof(t.version))||!cc_policy_notice_version(t.version)||
       !cc_policy_field(f,t.target,sizeof(t.target))||
       !cc_update_app_path(t.target,safe,sizeof(safe))||strcmp(t.target,safe))return false;
    for(const unsigned char *p=(const unsigned char*)t.base;*p;p++)
        if(!((*p>='0'&&*p<='9')||(*p>='a'&&*p<='z')||*p=='.'||*p=='-'))return false;
    t.envelope=malloc((size_t)length);
    if(!t.envelope)return false;
    if(fread(t.envelope,1,length,f)!=length||fgetc(f)!=EOF||ferror(f)){cc_ready_free(&t);return false;}
    t.generation=generation;t.length=length;*r=t;return true;
}
static inline bool cc_ready_write(FILE *f,const CcReadyRecord *r){
    return f&&r&&r->generation&&r->length&&r->length<=CC_MANIFEST_MAX_ENVELOPE&&r->envelope&&
        fprintf(f,"CCREADY1 %u %u\n%s\n%s\n%s\n",r->generation,(unsigned)r->length,r->base,r->version,r->target)>0&&
        fwrite(r->envelope,1,r->length,f)==r->length;
}
