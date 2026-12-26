#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

/* Only a deliberate, valid choice may reach account packaging. */
typedef enum {
    ACCOUNT_ONLINE_UNDECIDED=0,
    ACCOUNT_ONLINE_EXCLUDE=1,
    ACCOUNT_ONLINE_INCLUDE=2
} AccountOnlineChoice;
static inline bool account_online_valid(AccountOnlineChoice decision)
{
    return decision==ACCOUNT_ONLINE_EXCLUDE || decision==ACCOUNT_ONLINE_INCLUDE;
}

/* Export only the public appearance fields understood by old account ZIP
 * clients. NEVER copy the source ACT record. Keep the source persistent ID
 * so the profile and any separately backed-up saves still correspond. */
enum { ACCOUNT_PUBLIC_INPUT_MAX=65536, ACCOUNT_PUBLIC_RECORD_MAX=384 };
static inline bool account_public_hex(const char *s,size_t n)
{
    for(size_t i=0;i<n;++i){
        unsigned char c=(unsigned char)s[i];
        if(!((c>='0'&&c<='9')||(c>='a'&&c<='f')||(c>='A'&&c<='F')))return false;
    }
    return true;
}
static inline unsigned account_public_nibble(char c)
{
    return c<='9'?(unsigned)(c-'0'):c<='F'?(unsigned)(c-'A'+10):(unsigned)(c-'a'+10);
}
static inline bool account_public_record(const char *raw,size_t bytes,uint32_t expected,
                                         char out[ACCOUNT_PUBLIC_RECORD_MAX],size_t *length)
{
    if(length)*length=0;
    if(out)out[0]=0;
    if(!raw || !out || !length || !bytes || bytes>ACCOUNT_PUBLIC_INPUT_MAX ||
       (expected&0xf0000000u)!=0x80000000u || memchr(raw,0,bytes))return false;
    static const char header[]="AccountInstance_20120705";
    const char *p=raw,*end=raw+bytes;
    if(bytes>=3&&(unsigned char)p[0]==0xef&&(unsigned char)p[1]==0xbb&&(unsigned char)p[2]==0xbf)p+=3;
    const char *newline=memchr(p,'\n',(size_t)(end-p));
    if(!newline)return false;
    size_t n=(size_t)(newline-p);
    if(n&&p[n-1]=='\r')--n;
    if(n!=sizeof(header)-1||memcmp(p,header,n))return false;
    bool got_id=false,got_name=false,got_data=false;
    char name[45]={0},data[193]={0};
    p=newline+1;
    while(p<end){
        newline=memchr(p,'\n',(size_t)(end-p));
        const char *line_end=newline?newline:end;
        if(line_end>p&&line_end[-1]=='\r')--line_end;
        const char *eq=memchr(p,'=',(size_t)(line_end-p));
        if(eq){
            const size_t key=(size_t)(eq-p),value=(size_t)(line_end-eq-1);
            const char *v=eq+1;
            if(key==12&&!memcmp(p,"PersistentId",12)){
                if(got_id||value!=8||!account_public_hex(v,value))return false;
                uint32_t id=0;
                for(size_t i=0;i<value;++i)id=id*16u+account_public_nibble(v[i]);
                if(id!=expected)return false;
                got_id=true;
            } else if(key==7&&!memcmp(p,"MiiName",7)){
                if(got_name||value!=44||!account_public_hex(v,value))return false;
                memcpy(name,v,value);got_name=true;
            } else if(key==7&&!memcmp(p,"MiiData",7)){
                if(got_data||value!=192||!account_public_hex(v,value))return false;
                memcpy(data,v,value);got_data=true;
            }
        }
        p=newline?newline+1:end;
    }
    if(!got_id||!got_name||!got_data||strspn(data,"0")==192)return false;
    /* Match the companion's public-Mii parser: 11 UTF-16 code units, at
     * least one visible character, no embedded controls before terminator. */
    bool visible=false;
    for(size_t i=0;i<44;i+=4){
        unsigned unit=0;
        for(size_t j=0;j<4;++j)unit=unit*16+account_public_nibble(name[i+j]);
        if(!unit)break;
        if(unit<0x20||(unit>=0x7f&&unit<=0x9f))return false;
        if(unit!=0x20)visible=true;
    }
    if(!visible)return false;
    int written=snprintf(out,ACCOUNT_PUBLIC_RECORD_MAX,"%s\nPersistentId=%08x\nMiiName=%s\nMiiData=%s\n",
                         header,(unsigned)expected,name,data);
    if(written<=0||written>=ACCOUNT_PUBLIC_RECORD_MAX){out[0]=0;return false;}
    *length=(size_t)written;
    return true;
}
