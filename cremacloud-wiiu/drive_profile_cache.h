#pragma once
/* Public profile artwork only. Avatar and display name are separate, bounded files; neither contains a
 * photo URL, OAuth token or account ID. Cache keys are compared only after
 * /about identifies the current Drive account over authenticated TLS. */
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
enum { DP_SIDE=48, DP_BYTES=DP_SIDE*DP_SIDE*4, DP_INPUT_LIMIT=256*1024, DP_IMAGE_MAX=512 };
typedef struct { unsigned char magic[4],key[32],rgba[DP_BYTES]; } DPCache;
static inline bool dp_identity(const char *s){
    return s && *s && strlen(s)<=128 && strspn(s,"0123456789abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ-_")==strlen(s);
}
static inline bool dp_photo_url(const char *s){
    if(!s||strlen(s)>2048||strncmp(s,"https://lh",10))return false;
    const char *h=s+10;size_t n=strspn(h,"0123456789");
    if(n<1||n>2||strncmp(h+n,".googleusercontent.com/",23))return false;
    const char *p=h+n+23;if(!*p)return false;
    for(;*p;p++)if((unsigned char)*p<33||(unsigned char)*p>=127||*p=='\\'||*p=='#')return false;
    return true;
}
static inline bool dp_read_cache(const char *path,const unsigned char key[32],unsigned char rgba[DP_BYTES]){
    FILE *f=fopen(path,"rb");if(!f)return false;
    unsigned char magic[4],stored[32];
    bool good=fread(magic,1,4,f)==4&&!memcmp(magic,"CDP1",4)&&
        fread(stored,1,sizeof(stored),f)==sizeof(stored)&&!memcmp(stored,key,sizeof(stored))&&
        fread(rgba,1,DP_BYTES,f)==DP_BYTES&&fgetc(f)==EOF&&!ferror(f);
    fclose(f);return good;
}
static inline bool dp_stash(const char *part,const unsigned char key[32],const unsigned char rgba[DP_BYTES]){
    FILE *f=fopen(part,"wb");if(!f)return false;
    bool ok=fwrite("CDP1",1,4,f)==4&&fwrite(key,1,32,f)==32&&fwrite(rgba,1,DP_BYTES,f)==DP_BYTES;
    if(fclose(f)!=0)ok=false;
    if(!ok)remove(part);return ok;
}
static inline void dp_screen_name(char out[161],const char *s){
    size_t n=0;out[0]=0;if(!s)return;
    for(size_t i=0;s[i]&&n<160;){unsigned char c=(unsigned char)s[i];
        if(c<32||c==127){++i;continue;}
        unsigned z=c<128?1:(c>=194&&c<=223?2:c>=224&&c<=239?3:c>=240&&c<=244?4:0);
        if(z==0)break;
        bool ok=true;for(unsigned j=1;j<z;j++)if(!s[i+j]||((unsigned char)s[i+j]&192)!=128){ok=false;break;}
        if(!ok||n+z>160)break;
        /* Remove bidi overrides/isolates before passing external names to UI. */
        if(z==3&&c==226&&(unsigned char)s[i+1]==128&&
           (unsigned char)s[i+2]>=170&&(unsigned char)s[i+2]<=174){i+=z;continue;}
        if(z==3&&c==226&&(unsigned char)s[i+1]==129&&
           (unsigned char)s[i+2]>=166&&(unsigned char)s[i+2]<=169){i+=z;continue;}
        memcpy(out+n,s+i,z);i+=z;n+=z;
    }out[n]=0;
}

/* Display name is personal metadata. Do not load it until authenticated
 * /about identifies the *current* account. Raw permissionId is never written. */
static inline bool dp_read_name(const char *path,const unsigned char key[32],char out[161]){
    FILE *f=fopen(path,"rb");if(!f)return false;
    char raw[161],clean[161];unsigned char magic[4],stored[32];
    bool ok=fread(magic,1,4,f)==4&&!memcmp(magic,"CDN1",4)&&
      fread(stored,1,32,f)==32&&!memcmp(stored,key,32)&&
      fread(raw,1,sizeof(raw),f)==sizeof(raw)&&raw[160]==0&&fgetc(f)==EOF&&!ferror(f);
    fclose(f);if(!ok)return false;
    dp_screen_name(clean,raw);if(strcmp(clean,raw)||!*clean)return false;
    snprintf(out,161,"%s",clean);return true;
}
static inline bool dp_stash_name(const char *part,const unsigned char key[32],const char *name){
    char cleaned[161]={0};dp_screen_name(cleaned,name);if(!*cleaned)return false;
    FILE *f=fopen(part,"wb");if(!f)return false;
    bool ok=fwrite("CDN1",1,4,f)==4&&fwrite(key,1,32,f)==32&&fwrite(cleaned,1,sizeof(cleaned),f)==sizeof(cleaned);
    if(fclose(f)!=0)ok=false;
    if(!ok)remove(part);return ok;
}
