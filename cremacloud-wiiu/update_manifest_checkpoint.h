#pragma once
#include <stdint.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>
#include "update_manifest.h"

typedef struct {uint32_t sequence;unsigned char hash[CC_MANIFEST_SHA_BYTES];} CcManifestFloor;
typedef enum {CC_MANIFEST_FLOOR_OK,CC_MANIFEST_FLOOR_ADVANCE,CC_MANIFEST_FLOOR_STALE,CC_MANIFEST_FLOOR_UNAVAILABLE} CcManifestFloorResult;
static inline CcManifestFloorResult cc_manifest_floor_check(const CcManifestFloor *floor,const CcManifest *manifest){
    if(!floor||!manifest||!manifest->sequence||manifest->sequence>CC_MANIFEST_MAX_SEQUENCE)return CC_MANIFEST_FLOOR_UNAVAILABLE;
    if(floor->sequence>manifest->sequence)return CC_MANIFEST_FLOOR_STALE;
    if(floor->sequence==manifest->sequence)
        return memcmp(floor->hash,manifest->fingerprint,sizeof(floor->hash))?CC_MANIFEST_FLOOR_STALE:CC_MANIFEST_FLOOR_OK;
    return CC_MANIFEST_FLOOR_ADVANCE;
}
static inline bool cc_manifest_lower_hex(char c,unsigned *digit){
    if(c>='0'&&c<='9')*digit=(unsigned)(c-'0');else if(c>='a'&&c<='f')*digit=(unsigned)(c-'a'+10);else return false;
    return true;
}
/* Compact checkpoint tied to this exact verification key; no feed is loaded
 * from disk and the receipt cannot itself grant any release authority. */
static inline bool cc_manifest_floor_decode(FILE *f,const char *key_id,CcManifestFloor *floor){
    char buf[160];size_t n=0;int c;
    if(!f||!key_id||strlen(key_id)!=64||!floor)return false;
    while((c=fgetc(f))!=EOF){if(!c||n==sizeof(buf)-1)return false;buf[n++]=(char)c;}
    if(ferror(f))return false;buf[n]=0;
    if(n<6+64+1+1+1+64+5||memcmp(buf,"CCMF1 ",6)||memcmp(buf+6,key_id,64)||buf[70]!=' ')return false;
    const char *p=buf+71;if(*p<'1'||*p>'9')return false;
    CcManifestFloor candidate={0};
    while(*p>='0'&&*p<='9'){
        unsigned digit=(unsigned)(*p++-'0');
        if(candidate.sequence>(CC_MANIFEST_MAX_SEQUENCE-digit)/10u)return false;
        candidate.sequence=candidate.sequence*10u+digit;
    }
    if(!candidate.sequence||*p++!=' '||strlen(p)!=64+5||memcmp(p+64,"\nEND\n",5))return false;
    for(unsigned i=0;i<CC_MANIFEST_SHA_BYTES;i++){
        unsigned a,b;if(!cc_manifest_lower_hex(p[2*i],&a)||!cc_manifest_lower_hex(p[2*i+1],&b))return false;
        candidate.hash[i]=(unsigned char)((a<<4)|b);
    }
    *floor=candidate;return true;
}
static inline bool cc_manifest_floor_encode(FILE *f,const char *key_id,const CcManifestFloor *floor){
    char hash[65];if(!f||!key_id||strlen(key_id)!=64||!floor||!floor->sequence||floor->sequence>CC_MANIFEST_MAX_SEQUENCE)return false;
    cc_manifest_hex(floor->hash,hash);
    return fprintf(f,"CCMF1 %s %u %s\nEND\n",key_id,(unsigned)floor->sequence,hash)>0;
}
