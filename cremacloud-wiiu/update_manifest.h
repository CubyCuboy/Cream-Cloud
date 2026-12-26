#pragma once
#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include "third_party/cJSON.h"
#include "update_manifest_crypto.h"

#include "update_manifest_limits.h"
typedef struct {
    uint32_t sequence;
    uint64_t published_at;
    unsigned char fingerprint[CC_MANIFEST_SHA_BYTES];
    cJSON *root;const cJSON *wiiu;
} CcManifest;
static inline void cc_manifest_close(CcManifest *manifest){if(manifest){cJSON_Delete(manifest->root);*manifest=(CcManifest){0};}}
static inline bool cc_manifest_ws(unsigned char c){return c==' '||c=='\t'||c=='\r'||c=='\n';}
/* Validate raw UTF-8 and bound parser recursion before cJSON is called.
 * Reject literal/escaped NUL (cJSON exposes C-string keys/values), BOM,
 * control bytes in strings and invalid Unicode scalar encodings. */
static inline bool cc_manifest_json_sane(const unsigned char *s,size_t n){
    if(!s||!n||(n>=3&&s[0]==0xef&&s[1]==0xbb&&s[2]==0xbf))return false;
    bool quote=false;unsigned depth=0;
    for(size_t i=0;i<n;i++){
        unsigned char c=s[i];
        if(c>=0x80){
            unsigned count;uint32_t v,min;
            if(c>=0xc2&&c<=0xdf){count=1;v=c&31u;min=0x80;}
            else if(c>=0xe0&&c<=0xef){count=2;v=c&15u;min=0x800;}
            else if(c>=0xf0&&c<=0xf4){count=3;v=c&7u;min=0x10000;}
            else return false;
            if(count>n-i-1)return false;
            while(count--){c=s[++i];if((c&0xc0u)!=0x80u)return false;v=(v<<6)|(c&63u);}
            if(v<min||v>0x10ffffu||(v>=0xd800u&&v<=0xdfffu))return false;
            if(!quote)return false;continue;
        }
        if(c<0x20u&&(!cc_manifest_ws(c)||quote))return false;
        if(quote&&c=='\\'){
            if(++i>=n)return false;
            c=s[i];
            if(c=='u'){
                if(n-i-1<4)return false;
                bool all_zero=true;
                for(unsigned j=1;j<=4;j++){
                    unsigned char h=s[i+j];if(!((h>='0'&&h<='9')||(h>='a'&&h<='f')||(h>='A'&&h<='F')))return false;
                    all_zero&=h=='0';
                }
                if(all_zero)return false;i+=4;
            }else if(c!='"'&&c!='\\'&&c!='/'&&c!='b'&&c!='f'&&c!='n'&&c!='r'&&c!='t')return false;
            continue;
        }
        if(c=='"'){quote=!quote;continue;}
        if(!quote&&(c=='{'||c=='[')){if(++depth>CC_MANIFEST_MAX_DEPTH)return false;}
        else if(!quote&&(c=='}'||c==']')){if(!depth)return false;--depth;}
    }
    return !quote&&!depth;
}
static inline cJSON *cc_manifest_json(const unsigned char *s,size_t n){
    if(!cc_manifest_json_sane(s,n))return NULL;
    const char *begin=(const char *)s,*end=NULL;
    cJSON *doc=cJSON_ParseWithLengthOpts(begin,n,&end,false);
    if(!doc||!end||end<begin||end>begin+n){cJSON_Delete(doc);return NULL;}
    while(end<begin+n&&cc_manifest_ws((unsigned char)*end))++end;
    if(end!=begin+n){cJSON_Delete(doc);return NULL;}return doc;
}
/* Duplicate keys are ambiguous: cJSON_GetObjectItem otherwise returns the
 * first of two. Require the precise named keys, not just presence of fields. */
static inline bool cc_manifest_exact(const cJSON *doc,const char *const *names,unsigned count){
    if(!cJSON_IsObject(doc)||!count||count>16)return false;
    unsigned seen=0;const cJSON *item;
    cJSON_ArrayForEach(item,doc){
        if(!item->string)return false;
        unsigned i=0;while(i<count&&strcmp(item->string,names[i]))++i;
        if(i==count||(seen&(1u<<i)))return false;
        seen|=1u<<i;
    }
    return seen==((1u<<count)-1u);
}
static inline const char *cc_manifest_string(const cJSON *doc,const char *field){
    const cJSON *v=cJSON_GetObjectItemCaseSensitive(doc,field);
    return cJSON_IsString(v)&&v->valuestring?v->valuestring:NULL;
}
static inline bool cc_manifest_integer(const cJSON *doc,const char *field,uint64_t low,uint64_t high,uint64_t *out){
    const cJSON *v=cJSON_GetObjectItemCaseSensitive(doc,field);
    if(!cJSON_IsNumber(v)||!(v->valuedouble>=(double)low&&v->valuedouble<=(double)high))return false;
    uint64_t n=(uint64_t)v->valuedouble;if((double)n!=v->valuedouble)return false;
    if(out)*out=n;return true;
}
static inline int cc_manifest_b64_digit(unsigned char c){
    if(c>='A'&&c<='Z')return c-'A';if(c>='a'&&c<='z')return c-'a'+26;
    if(c>='0'&&c<='9')return c-'0'+52;if(c=='+')return 62;if(c=='/')return 63;return -1;
}
/* Canonical standard Base64, padded iff necessary, including zero unused
 * tail bits. Reject whitespace, URL-safe alphabet, interior/excess padding. */
static inline size_t cc_manifest_b64_size(const char *s){
    if(!s)return 0;size_t n=strlen(s);
    if(!n||(n&3u)||n>CC_MANIFEST_MAX_ENVELOPE)return 0;
    size_t pad=(s[n-1]=='=')+(s[n-2]=='=');
    for(size_t i=0;i<n-pad;i++)if(cc_manifest_b64_digit((unsigned char)s[i])<0)return 0;
    if(pad==2&&((unsigned)cc_manifest_b64_digit((unsigned char)s[n-3])&15u))return 0;
    if(pad==1&&((unsigned)cc_manifest_b64_digit((unsigned char)s[n-2])&3u))return 0;
    return n/4u*3u-pad;
}
static inline bool cc_manifest_b64(const char *s,unsigned char *out,size_t bytes){
    size_t expected=cc_manifest_b64_size(s);if(!expected||expected!=bytes||!out)return false;
    size_t n=strlen(s),written=0;
    for(size_t i=0;i<n;i+=4){
        unsigned a=(unsigned)cc_manifest_b64_digit((unsigned char)s[i]);
        unsigned b=(unsigned)cc_manifest_b64_digit((unsigned char)s[i+1]);
        unsigned c=s[i+2]=='='?0u:(unsigned)cc_manifest_b64_digit((unsigned char)s[i+2]);
        unsigned d=s[i+3]=='='?0u:(unsigned)cc_manifest_b64_digit((unsigned char)s[i+3]);
        out[written++]=(unsigned char)((a<<2)|(b>>4));
        if(written<bytes)out[written++]=(unsigned char)((b<<4)|(c>>2));
        if(written<bytes)out[written++]=(unsigned char)((c<<6)|d);
    }
    return written==bytes;
}
static inline bool cc_manifest_open(const char *envelope,size_t length,const CcManifestKey *key,CcManifest *out){
    if(!out||!key||!key->id||!envelope||!length||length>CC_MANIFEST_MAX_ENVELOPE)return false;
    *out=(CcManifest){0};
    static const char *const outer[]={"schema","alg","keyId","payload","signature"};
    static const char *const inner[]={"schema","sequence","publishedAt","channels"};
    static const char *const platforms[]={"wiiu","android","windows"};
    cJSON *doc=cc_manifest_json((const unsigned char *)envelope,length);
    if(!cc_manifest_exact(doc,outer,5)||!cc_manifest_integer(doc,"schema",1,1,NULL)){cJSON_Delete(doc);return false;}
    const char *alg=cc_manifest_string(doc,"alg"),*id=cc_manifest_string(doc,"keyId");
    const char *encoded=cc_manifest_string(doc,"payload"),*seal=cc_manifest_string(doc,"signature");
    if(!alg||strcmp(alg,"RS256")||!id||strcmp(id,key->id)||!encoded||!seal){cJSON_Delete(doc);return false;}
    size_t bytes=cc_manifest_b64_size(encoded);unsigned char signature[CC_MANIFEST_RSA_BYTES];
    if(!bytes||bytes>CC_MANIFEST_MAX_ENVELOPE||!cc_manifest_b64(seal,signature,sizeof(signature))){cJSON_Delete(doc);return false;}
    unsigned char *payload=malloc(bytes);
    bool decoded=payload&&cc_manifest_b64(encoded,payload,bytes);cJSON_Delete(doc);doc=NULL;
    /* Payload is opaque until the pinned signature is verified, including its
     * exact spacing, byte order and UTF-8 bytes. */
    if(!decoded||!cc_manifest_verify_signature(key,payload,bytes,signature,out->fingerprint)){free(payload);return false;}
    doc=cc_manifest_json(payload,bytes);free(payload);
    uint64_t seq=0,epoch=0;
    const cJSON *channels=cJSON_GetObjectItemCaseSensitive(doc,"channels");
    if(!cc_manifest_exact(doc,inner,4)||!cc_manifest_integer(doc,"schema",1,1,NULL)||
       !cc_manifest_integer(doc,"sequence",1,CC_MANIFEST_MAX_SEQUENCE,&seq)||
       !cc_manifest_integer(doc,"publishedAt",1,253402300799ULL,&epoch)||!cc_manifest_exact(channels,platforms,3)){
        cJSON_Delete(doc);return false;
    }
    const cJSON *wiiu=cJSON_GetObjectItemCaseSensitive(channels,"wiiu");
    if(!cJSON_IsArray(wiiu)||cJSON_GetArraySize(wiiu)>CC_MANIFEST_MAX_RELEASES||
       !cJSON_IsArray(cJSON_GetObjectItemCaseSensitive(channels,"android"))||
       !cJSON_IsArray(cJSON_GetObjectItemCaseSensitive(channels,"windows"))){cJSON_Delete(doc);return false;}
    out->root=doc;out->wiiu=wiiu;out->sequence=(uint32_t)seq;out->published_at=epoch;return true;
}
