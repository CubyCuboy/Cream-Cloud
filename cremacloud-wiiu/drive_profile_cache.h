#pragma once
/* Public profile artwork only. Avatar and display name are separate, bounded files; neither contains a
 * photo URL, OAuth token or account ID. Cache keys are compared only after
 * /about identifies the current Drive account over authenticated TLS. */
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "cloud_mii.h"
enum { DP_SIDE=128, DP_BYTES=DP_SIDE*DP_SIDE*4, DP_INPUT_LIMIT=512*1024, DP_IMAGE_MAX=512,
       DP_TILE=37,DP_SETUP=56,DP_FULL=64 };
typedef struct {char name[161];bool photo;unsigned source_side;
    uint8_t rgba[DP_BYTES],tile[DP_TILE*DP_TILE*4],setup[DP_SETUP*DP_SETUP*4],full[DP_FULL*DP_FULL*4];
} DriveProfile;
static inline void dp_prepare_views(DriveProfile *p){
    if(!p->photo||!p->source_side||p->source_side>DP_SIDE)return;
    cloud_mii_resample(p->rgba,p->source_side,p->source_side,p->tile,DP_TILE,DP_TILE);
    cloud_mii_resample(p->rgba,p->source_side,p->source_side,p->setup,DP_SETUP,DP_SETUP);
    cloud_mii_resample(p->rgba,p->source_side,p->source_side,p->full,DP_FULL,DP_FULL);
}
static inline const uint8_t *dp_picture(const DriveProfile *p,unsigned side){
    if(!p||!p->photo||!p->source_side||p->source_side>DP_SIDE)return NULL;
    switch(side){case DP_TILE:return p->tile;case DP_SETUP:return p->setup;case DP_FULL:return p->full;default:return NULL;}
}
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
/* Only alter a strictly recognized terminal size directive from the authenticated
 * about response. Do not invent paths, follow redirects, or attach bearer tokens. */
static inline bool dp_high_url(const char *original,char out[2049]){
    out[0]=0;if(!dp_photo_url(original))return false;
    const char *host=strchr(original+8,'/');
    if(!host||(strncmp(host,"/a/",3)&&strncmp(host,"/a-/",4))||strchr(host,'?'))return false;
    const char *suffix=strrchr(host,'=');if(!suffix||suffix[1]!='s')return false;
    const char *p=suffix+2;unsigned n=0,digits=0;
    while(*p>='0'&&*p<='9'&&digits<4){n=n*10+(unsigned)(*p++-'0');++digits;}
    if(!digits||n>=192||n==0||(*p&&strcmp(p,"-c")))return false;
    size_t prefix=(size_t)(suffix-original);
    if(prefix+8>=2049)return false;
    memcpy(out,original,prefix);snprintf(out+prefix,2049-prefix,"=s192%s",p);
    return dp_photo_url(out);
}
static inline bool dp_read_cache(const char *path,const unsigned char key[32],DriveProfile *p){
    FILE *f=fopen(path,"rb");if(!f)return false;
    unsigned char magic[4],stored[32];int side;
    bool good=fread(magic,1,4,f)==4&&!memcmp(magic,"CDP2",4)&&
        fread(stored,1,sizeof(stored),f)==sizeof(stored)&&!memcmp(stored,key,sizeof(stored))&&
        (side=fgetc(f))>0&&side<=DP_SIDE&&fread(p->rgba,1,(size_t)side*side*4,f)==(size_t)side*side*4&&
        fgetc(f)==EOF&&!ferror(f)&&cloud_mii_visible(p->rgba,(size_t)side*side*4);
    fclose(f);p->source_side=good?(unsigned)side:0;return good;
}
static inline bool dp_stash(const char *part,const unsigned char key[32],const DriveProfile *p){
    if(!p->source_side||p->source_side>DP_SIDE)return false;
    FILE *f=fopen(part,"wb");if(!f)return false;size_t bytes=(size_t)p->source_side*p->source_side*4;
    bool ok=fwrite("CDP2",1,4,f)==4&&fwrite(key,1,32,f)==32&&fputc((int)p->source_side,f)!=EOF&&fwrite(p->rgba,1,bytes,f)==bytes;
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
