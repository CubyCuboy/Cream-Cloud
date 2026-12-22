#include "local_cache.h"
#include <ctype.h>
#include <errno.h>
#include <limits.h>
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Small local cache files. On FAT, rename may not replace an existing file. Keep
 * that file as a fallback until the new one is committed; readers check it too. */
static bool cache_paths(const char *path,char part[512],char previous[512])
{
    if(!path || !*path)return false;
    int a=snprintf(part,512,"%s.part",path);
    int b=snprintf(previous,512,"%s.previous",path);
    return a>=0 && a<512 && b>=0 && b<512;
}
static bool finish_write(FILE *file,const char *path,const char *part,const char *previous,bool ok)
{
    if(fflush(file)!=0 || ferror(file))ok=false;
    if(fclose(file)!=0)ok=false;
    if(ok && rename(part,path)==0)return true;
    if(ok) {
        /* If only the fallback exists, never remove it to retry. */
        FILE *old=fopen(path,"rb");
        if(old) {
            fclose(old);
            if((remove(previous)==0 || errno==ENOENT) && rename(path,previous)==0) {
                if(rename(part,path)==0)return true;
                rename(previous,path);
            }
        }
    }
    remove(part);
    return false;
}

static bool token(FILE *file,char out[32])
{
    int c;
    do c=fgetc(file);while(c!=EOF && isspace(c));
    if(c==EOF)return false;
    size_t n=0;
    do {
        if(!c || n==31)return false;
        out[n++]=(char)c;
        c=fgetc(file);
    }while(c!=EOF && !isspace(c));
    out[n]=0;
    return true;
}
static bool token_unsigned(FILE *file,int base,uint64_t *out)
{
    char buf[32],*end;
    if(!token(file,buf) || !(base==16?isxdigit((unsigned char)*buf):isdigit((unsigned char)*buf)))return false;
    errno=0;
    uintmax_t result=strtoumax(buf,&end,base);
    if(errno || *end || result>UINT64_MAX)return false;
    *out=(uint64_t)result;
    return true;
}
static bool token_signed(FILE *file,int64_t *out)
{
    char buf[32],*end;
    if(!token(file,buf) || (*buf!='-' && !isdigit((unsigned char)*buf)))return false;
    errno=0;
    intmax_t result=strtoimax(buf,&end,10);
    if(errno || end==buf || *end || result<INT64_MIN || result>INT64_MAX)return false;
    *out=(int64_t)result;
    return true;
}
static bool clean_end(FILE *file)
{
    int c;
    while((c=fgetc(file))!=EOF)if(!isspace(c))return false;
    return !ferror(file);
}
static bool storage_valid(const CcStorageSnapshot *s)
{
    /* Bounds also make the UI proportional-bar arithmetic safe on cache corruption. */
    if(!s->total || s->total>(UINT64_C(1)<<44) || s->free>s->total ||
       s->date<0 || s->date>INT64_C(253402300799))return false;
    for(size_t i=0;i<CC_STORAGE_CATEGORIES;++i)if(s->categories[i]>s->total)return false;
    return true;
}
static bool storage_read(const char *path,CcStorageSnapshot *out)
{
    FILE *file=fopen(path,"rb");
    if(!file)return false;
    CcStorageSnapshot value={0};
    char tag[32];
    bool ok=token(file,tag) && !strcmp(tag,"CC-SD-1") && token_signed(file,&value.date) &&
        token_unsigned(file,10,&value.total) && token_unsigned(file,10,&value.free);
    for(size_t i=0;i<CC_STORAGE_CATEGORIES && ok;++i)
        ok=token_unsigned(file,10,&value.categories[i]);
    if(ok)ok=clean_end(file) && storage_valid(&value);
    fclose(file);
    if(ok)*out=value;
    return ok;
}
bool cc_storage_load(const char *path,CcStorageSnapshot *out)
{
    char part[512],previous[512];
    return cache_paths(path,part,previous) && (storage_read(path,out) || storage_read(previous,out));
}
bool cc_storage_save(const char *path,const CcStorageSnapshot *snapshot)
{
    char part[512],previous[512];
    if(!storage_valid(snapshot) || !cache_paths(path,part,previous))return false;
    FILE *file=fopen(part,"wb");
    if(!file)return false;
    bool ok=fprintf(file,"CC-SD-1 %" PRId64 " %" PRIu64 " %" PRIu64,snapshot->date,
                    snapshot->total,snapshot->free)>0;
    for(size_t i=0;i<CC_STORAGE_CATEGORIES && ok;++i)
        ok=fprintf(file," %" PRIu64,snapshot->categories[i])>0;
    if(ok)ok=fputc('\n',file)!=EOF;
    return finish_write(file,path,part,previous,ok);
}

static bool speed_valid(const CcSpeedSample *s)
{
    return s->key && s->date>=0 && s->date<=INT64_C(253402300799) &&
        s->network_kind>=1 && s->network_kind<=2 &&
        s->profile<=6 && s->latency_ms>=-1 && s->latency_ms<=60000 &&
        s->download_kbps>=0 && s->upload_kbps>=0;
}
static bool speed_read(const char *path,CcSpeedHistory *out)
{
    FILE *file=fopen(path,"rb");
    if(!file)return false;
    CcSpeedHistory value={0};
    char tag[32];
    uint64_t count=0;
    bool ok=token(file,tag) && !strcmp(tag,"CC-VELOCIDAD-1") &&
        token_unsigned(file,10,&count) && count<=CC_SPEED_SAVED_MAX;
    for(unsigned i=0;i<count && ok;++i) {
        CcSpeedSample *s=&value.entries[i];
        uint64_t kind=0,profile=0;
        int64_t latency_ms=0,download=0,upload=0;
        ok=token_unsigned(file,16,&s->key) && token_signed(file,&s->date) &&
            token_unsigned(file,10,&kind) && kind<=UINT_MAX &&
            token_unsigned(file,10,&profile) && profile<=UINT_MAX &&
            token_signed(file,&latency_ms) && latency_ms>=INT_MIN && latency_ms<=INT_MAX &&
            token_signed(file,&download) && download>=0 && download<=INT_MAX &&
            token_signed(file,&upload) && upload>=0 && upload<=INT_MAX;
        if(ok) {
            s->network_kind=(unsigned)kind;s->profile=(unsigned)profile;s->latency_ms=(int)latency_ms;
            s->download_kbps=(int)download;s->upload_kbps=(int)upload;
            ok=speed_valid(s);
        }
        for(unsigned j=0;j<i && ok;++j)if(value.entries[j].key==s->key)ok=false;
    }
    if(ok)ok=clean_end(file);
    fclose(file);
    if(ok){value.count=(size_t)count;*out=value;}
    return ok;
}
bool cc_speed_load(const char *path,CcSpeedHistory *out)
{
    char part[512],previous[512];
    return cache_paths(path,part,previous) && (speed_read(path,out) || speed_read(previous,out));
}
bool cc_speed_save(const char *path,const CcSpeedHistory *history)
{
    char part[512],previous[512];
    if(history->count>CC_SPEED_SAVED_MAX || !cache_paths(path,part,previous))return false;
    FILE *file=fopen(part,"wb");
    if(!file)return false;
    bool ok=fprintf(file,"CC-VELOCIDAD-1 %lu\n",(unsigned long)history->count)>0;
    for(size_t i=0;i<history->count && ok;++i) {
        const CcSpeedSample *s=&history->entries[i];
        ok=speed_valid(s) && fprintf(file,"%016" PRIx64 " %" PRId64 " %u %u %d %d %d\n",
            s->key,s->date,s->network_kind,s->profile,s->latency_ms,s->download_kbps,s->upload_kbps)>0;
    }
    return finish_write(file,path,part,previous,ok);
}
bool cc_speed_record(CcSpeedHistory *history,CcSpeedSample sample)
{
    if(!speed_valid(&sample) || history->count>CC_SPEED_SAVED_MAX)return false;
    size_t old=0;
    while(old<history->count && history->entries[old].key!=sample.key)++old;
    if(old==history->count && history->count<CC_SPEED_SAVED_MAX)++history->count;
    if(old==CC_SPEED_SAVED_MAX)--old;
    memmove(history->entries+1,history->entries,old*sizeof(history->entries[0]));
    history->entries[0]=sample;
    return true;
}

/* Index only, not an authentication or encryption primitive. Never put the raw
 * SSID, addresses or credentials in the history journal. */
static uint64_t mix(uint64_t hash,uint32_t number)
{
    for(unsigned i=0;i<4;++i) {
        hash^=number&0xffu;
        hash*=UINT64_C(1099511628211);
        number>>=8;
    }
    return hash;
}
uint64_t cc_network_key(unsigned kind,unsigned profile,const unsigned char *ssid,size_t length,
                        uint32_t gateway,uint32_t subnet)
{
    if((kind!=1 && kind!=2) || profile>6 || length>32 || (length && !ssid) ||
       (kind==1 && !length) || (kind==2 && (length || !profile || !gateway || !subnet)))return 0;
    uint64_t hash=UINT64_C(14695981039346656037);
    hash=mix(hash,kind);
    hash=mix(hash,profile);
    hash=mix(hash,(uint32_t)length);
    for(size_t i=0;i<length;++i)hash=mix(hash,ssid[i]);
    hash=mix(hash,gateway);
    hash=mix(hash,subnet);
    return hash?hash:1;
}
