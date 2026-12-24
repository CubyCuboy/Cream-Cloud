#pragma once
#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>

/* Only a local persistent ID is stored, not a name or account data. */
static inline bool favorite_account_parse(const char *text,uint32_t *out)
{
    uint32_t id=0;
    for(unsigned i=0;i<8;++i){
        unsigned c=(unsigned char)text[i],v;
        if(c>='0'&&c<='9')v=c-'0';
        else if(c>='a'&&c<='f')v=c-'a'+10;
        else if(c>='A'&&c<='F')v=c-'A'+10;
        else return false;
        id=(id<<4)|v;
    }
    if(text[8]!='\n' || text[9])return false;
    *out=id;return true;
}

static inline bool favorite_account_index(uint32_t favorite,const uint32_t *ids,size_t count,size_t *index)
{
    if(!favorite)return false; /* Never treat shared (zero) as a favorite. */
    for(size_t i=0;i<count;++i)if(ids[i]==favorite){*index=i;return true;}
    return false;
}
