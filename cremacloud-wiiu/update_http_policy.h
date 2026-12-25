#pragma once
#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>
#include <string.h>

/* Each fixed public HTTPS signed-feed origin owns its own HTTP cache.
 * Parse a bounded allow-list of response headers; never copy arbitrary
 * header bytes back into a request. */
enum { CC_UPDATE_ETAG_CAP=160 };
typedef struct {
    char etag[CC_UPDATE_ETAG_CAP];
    uint64_t reset_epoch,retry_epoch,retry_seconds;
    bool exhausted;
} CcUpdateHttp;
static inline bool cc_update_header_name(const char *key,size_t len,const char *name){
    if(strlen(name)!=len)return false;
    for(size_t i=0;i<len;++i){
        unsigned char x=(unsigned char)key[i];
        if(x>='A'&&x<='Z')x+='a'-'A';
        if(x!=(unsigned char)name[i])return false;
    }
    return true;
}
static inline bool cc_update_uint(const char *value,size_t n,uint64_t *out){
    if(!n)return false;
    uint64_t v=0;
    for(size_t i=0;i<n;++i){
        if(value[i]<'0'||value[i]>'9')return false;
        unsigned d=(unsigned)(value[i]-'0');
        if(v>(UINT64_MAX-d)/10u)return false;
        v=v*10u+d;
    }
    *out=v;return true;
}
static inline bool cc_update_etag_valid(const char *v,size_t n){
    if(n<2||n>=CC_UPDATE_ETAG_CAP)return false;
    size_t i=n>=4&&v[0]=='W'&&v[1]=='/'?2u:0u;
    if(v[i++]!='"'||v[n-1]!='"')return false;
    for(;i+1<n;++i)if((unsigned char)v[i]<0x21||(unsigned char)v[i]>0x7e||v[i]=='"')return false;
    return true;
}
static inline void cc_update_header(CcUpdateHttp *h,const char *line,size_t n){
    if(n>=5&&!memcmp(line,"HTTP/",5)){*h=(CcUpdateHttp){0};return;}
    const char *colon=memchr(line,':',n);
    if(!colon)return;
    size_t k=(size_t)(colon-line);
    const char *v=colon+1; n-=k+1u;
    while(n&&(*v==' '||*v=='\t')){++v;--n;}
    while(n&&(v[n-1]=='\r'||v[n-1]=='\n'||v[n-1]==' '||v[n-1]=='\t'))--n;
    uint64_t num;
    if(cc_update_header_name(line,k,"etag")){
        h->etag[0]=0;
        if(cc_update_etag_valid(v,n)){memcpy(h->etag,v,n);h->etag[n]=0;}
    }else if(cc_update_header_name(line,k,"retry-after")&&cc_update_uint(v,n,&num))h->retry_seconds=num;
    else if(cc_update_header_name(line,k,"x-ratelimit-remaining")&&cc_update_uint(v,n,&num))h->exhausted=num==0;
    else if(cc_update_header_name(line,k,"x-ratelimit-reset")&&cc_update_uint(v,n,&num))h->reset_epoch=num;
}
static inline uint64_t cc_update_http_delay(const CcUpdateHttp *h,long status,int64_t wall){
    uint64_t sec=h->retry_seconds;
    /* Retry-After may also have been parsed as an HTTP-date by libcurl. */
    if(h->retry_epoch&&wall>0&&h->retry_epoch>(uint64_t)wall){
        uint64_t delta=h->retry_epoch-(uint64_t)wall;
        if(delta>sec)sec=delta;
    }
    if(h->exhausted){
        /* If the RTC is invalid, wait a complete rate-limit window. */
        uint64_t until=3600;
        if(wall>0&&h->reset_epoch)until=h->reset_epoch>(uint64_t)wall?h->reset_epoch-(uint64_t)wall:1;
        if(until>sec)sec=until;
    }
    if((status==403||status==429)&&sec<60)sec=60;
    /* An extra second avoids retrying just before a reset. Saturate rather
       than wrapping seconds supplied by a remote endpoint. */
    return !sec?0:sec>=UINT64_MAX/1000u-1u?UINT64_MAX:(sec+1u)*1000u;
}
