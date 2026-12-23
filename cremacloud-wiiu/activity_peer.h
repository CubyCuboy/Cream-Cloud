#ifndef CREAM_ACTIVITY_PEER_H
#define CREAM_ACTIVITY_PEER_H
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include <stdio.h>
/* Device names may be legacy "name · IPv4 · LAN" receipt strings, or
   simply the address. Never promote an incomplete address to a real host. */
static inline void activity_peer_name(const char *raw,char *display,size_t cap,char host[16]){
    const char *s=raw?raw:"";size_t end=strlen(s);host[0]=0;
    for(size_t i=0;s[i];++i){
        if(s[i]<'0'||s[i]>'9'||(i&&(s[i-1]=='.'||(s[i-1]>='0'&&s[i-1]<='9'))))continue;
        size_t j=i;unsigned groups=0;int valid=1;
        while(s[j]>='0'&&s[j]<='9'){
            unsigned v=0,d=0;while(s[j]>='0'&&s[j]<='9'){if(d<4)v=v*10+(unsigned)(s[j]-'0');++d;++j;}
            if(d>3||v>255)valid=0;
            ++groups;if(s[j]!='.')break;++j;
        }
        int boundary=(i==0 || (i>=2&&s[i-1]==' '&&((unsigned char)s[i-2]==0xb7||s[i-2]=='|')) || (i&&s[i-1]=='('));
        if(groups<4 && !(groups>=2 && boundary))continue;
        end=i;while(end&&s[end-1]==' ')--end;
        if(end>=2 && (unsigned char)s[end-2]==0xc2 && (unsigned char)s[end-1]==0xb7)end-=2;
        while(end&&(s[end-1]==' '||s[end-1]=='('||s[end-1]=='['||s[end-1]=='-'||s[end-1]=='|'))--end;
        if(valid && groups==4 && j-i<16 && s[j-1]!='.'){memcpy(host,s+i,j-i);host[j-i]=0;}
        break;
    }
    if(cap){size_t n=end<cap?end:cap-1;while(n&&((unsigned char)s[n]&0xc0)==0x80)--n;memcpy(display,s,n);display[n]=0;}
}
static inline uint64_t activity_peer_hash(uint64_t h,const char *s){
    for(;s&&*s;++s){h^=(unsigned char)*s;h*=UINT64_C(1099511628211);}
    return (h^255)*UINT64_C(1099511628211);
}
#endif
