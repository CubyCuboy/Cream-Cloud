#pragma once
#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include <string.h>

enum { CLOUD_MII_SIDE=32,CLOUD_MII_BYTES=CLOUD_MII_SIDE*CLOUD_MII_SIDE*4,
       CLOUD_MII_BASE64=((CLOUD_MII_BYTES+2)/3)*4 };
#define CLOUD_MII_FORMAT "rgba32-v1"

typedef struct {
    char id[160],profile[9];
    uint8_t rgba[CLOUD_MII_BYTES];
    bool valid;
} CloudMii;

static inline bool cloud_mii_profile(const char *id)
{
    return id && strlen(id)==8 && id[0]=='8' &&
        strspn(id,"0123456789abcdefABCDEF")==8;
}
static inline bool cloud_mii_opaque(const uint8_t *rgba)
{
    for(size_t i=3;i<CLOUD_MII_BYTES;i+=4)if(rgba[i])return true;
    return false;
}

static inline void cloud_mii_base64(const uint8_t *rgba,char encoded[CLOUD_MII_BASE64+1])
{
    static const char chars[]="ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    size_t p=0;
    for(size_t i=0;i<CLOUD_MII_BYTES;i+=3) {
        const size_t remaining=CLOUD_MII_BYTES-i;
        const unsigned a=rgba[i],b=remaining>1?rgba[i+1]:0,c=remaining>2?rgba[i+2]:0;
        encoded[p++]=chars[a>>2];encoded[p++]=chars[((a&3)<<4)|(b>>4)];
        encoded[p++]=remaining>1?chars[((b&15)<<2)|(c>>6)]:'=';
        encoded[p++]=remaining>2?chars[c&63]:'=';
    }
    encoded[p]=0;
}
static inline int cloud_mii_digit(char c)
{
    if(c>='A'&&c<='Z')return c-'A';
    if(c>='a'&&c<='z')return c-'a'+26;
    if(c>='0'&&c<='9')return c-'0'+52;
    return c=='+'?62:c=='/'?63:-1;
}
static inline bool cloud_mii_decode(const char *encoded,uint8_t *out)
{
    if(!encoded || strlen(encoded)!=CLOUD_MII_BASE64)return false;
    size_t p=0;
    for(size_t i=0;i<CLOUD_MII_BASE64;i+=4) {
        const int a=cloud_mii_digit(encoded[i]),b=cloud_mii_digit(encoded[i+1]);
        if(a<0||b<0)return false;
        out[p++]=(uint8_t)((a<<2)|(b>>4));
        if(p==CLOUD_MII_BYTES)
            return i+4==CLOUD_MII_BASE64 && !(b&15) && encoded[i+2]=='=' && encoded[i+3]=='=' && cloud_mii_opaque(out);
        const int c=cloud_mii_digit(encoded[i+2]),d=cloud_mii_digit(encoded[i+3]);
        if(c<0||d<0||p+2>CLOUD_MII_BYTES)return false;
        out[p++]=(uint8_t)((b<<4)|(c>>2));out[p++]=(uint8_t)((c<<6)|d);
    }
    return false;
}
