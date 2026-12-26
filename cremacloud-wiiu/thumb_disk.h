#ifndef CREAM_THUMB_DISK_H
#define CREAM_THUMB_DISK_H
/* Disposable, bounded SD cache. File format is endian-independent, with a
 * full source identity and a CRC-like FNV integrity checksum of packed pixels.
 * One worker owns writes; inventory/clear never race it. */
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <errno.h>
#include <sys/stat.h>

#ifndef TD_MAGIC_FOR
#define TD_MAGIC_FOR(path) "CCTHMB02"
#endif
enum { TD_SLOTS=256, TD_MAX_W=132, TD_MAX_H=70, TD_PATH_MAX=599, TD_HEADER=56 };
static uint64_t td_hash(const void *data,size_t size)
{
    const uint8_t *p=data;
    uint64_t result=UINT64_C(14695981039346656037);
    while(size--)result=(result^*p++)*UINT64_C(1099511628211);
    return result;
}
static void td_put(uint8_t *p,uint64_t value,unsigned n)
{
    while(n){p[--n]=(uint8_t)value;value>>=8;}
}
static uint64_t td_get(const uint8_t *p,unsigned n)
{
    uint64_t value=0;
    while(n--)value=value*256+*p++;
    return value;
}
static bool td_slot_path(const char *dir,unsigned slot,char out[768])
{
    if(!dir || !*dir || slot>=TD_SLOTS)return false;
    const int n=snprintf(out,768,"%s/%03u.bin",dir,slot);
    return n>0 && n<768;
}
static bool td_key_path(const char *dir,const char *source,char out[768])
{
    const size_t n=strlen(source);
    return n && n<=TD_PATH_MAX &&
        td_slot_path(dir,(unsigned)(td_hash(source,n)%TD_SLOTS),out);
}
static bool td_part_path(const char *dir,char out[768])
{
    if(!dir || !*dir)return false;
    const int n=snprintf(out,768,"%s/pending.tmp",dir);
    return n>0 && n<768;
}
static bool td_decode_info(const char *dir,const char *source,uint64_t bytes,int64_t date,
                     uint32_t *pixels,unsigned *w,unsigned *h,
                     unsigned *duration,unsigned *source_w,unsigned *source_h)
{
    *w=*h=*duration=*source_w=*source_h=0;
    char path[768],name[TD_PATH_MAX+1];
    if(!td_key_path(dir,source,path))return false;
    FILE *file=fopen(path,"rb");
    if(!file)return false;
    uint8_t header[TD_HEADER],payload[TD_MAX_W*TD_MAX_H*4];
    bool ok=fread(header,1,sizeof(header),file)==sizeof(header) &&
        !memcmp(header,TD_MAGIC_FOR(source),8) &&
        td_get(header+8,8)==bytes && td_get(header+16,8)==(uint64_t)date;
    const size_t n=ok?(size_t)td_get(header+24,4):0;
    const unsigned iw=ok?(unsigned)td_get(header+28,4):0,ih=ok?(unsigned)td_get(header+32,4):0;
    ok=ok && n==strlen(source) && n<=TD_PATH_MAX && ((iw && ih) || (!iw && !ih && td_get(header+44,4)>0)) &&
        iw<=TD_MAX_W && ih<=TD_MAX_H;
    const size_t count=ok?(size_t)iw*ih:0;
    if(ok)ok=fread(name,1,n,file)==n && !memcmp(name,source,n) &&
        fread(payload,4,count,file)==count && fgetc(file)==EOF && !ferror(file) &&
        (td_hash(payload,count*4)^td_hash(header+44,12))==td_get(header+36,8);
    fclose(file);
    if(!ok)return false;
    for(size_t i=0;i<count;++i)pixels[i]=(uint32_t)td_get(payload+i*4,4);
    *w=iw;*h=ih;*duration=(unsigned)td_get(header+44,4);
    *source_w=(unsigned)td_get(header+48,4);*source_h=(unsigned)td_get(header+52,4);
    return true;
}
static bool td_encode_info(const char *dir,const char *source,uint64_t bytes,int64_t date,
                     const uint32_t *pixels,unsigned w,unsigned h,
                     unsigned duration,unsigned source_w,unsigned source_h)
{
    char path[768],part[768];
    if(!pixels || (!w != !h) || (!w && !duration) || w>TD_MAX_W || h>TD_MAX_H ||
       !td_key_path(dir,source,path) || !td_part_path(dir,part))return false;
    const size_t n=strlen(source),count=(size_t)w*h;
    uint8_t header[TD_HEADER],payload[TD_MAX_W*TD_MAX_H*4];
    memcpy(header,TD_MAGIC_FOR(source),8);
    td_put(header+8,bytes,8);td_put(header+16,(uint64_t)date,8);
    td_put(header+24,n,4);td_put(header+28,w,4);td_put(header+32,h,4);
    for(size_t i=0;i<count;++i)td_put(payload+i*4,pixels[i],4);
    td_put(header+44,duration,4);td_put(header+48,source_w,4);td_put(header+52,source_h,4);
    td_put(header+36,td_hash(payload,count*4)^td_hash(header+44,12),8);
    /* One scratch file caps maximum directory growth even across crashes.
     * Remove only our known scratch name before opening it. */
    if(remove(part) && errno!=ENOENT)return false;
    FILE *file=fopen(part,"wb");
    if(!file)return false;
    bool ok=fwrite(header,1,sizeof(header),file)==sizeof(header) &&
        fwrite(source,1,n,file)==n && fwrite(payload,4,count,file)==count;
    if(fflush(file) || ferror(file))ok=false;
    if(fclose(file))ok=false;
    if(ok && rename(part,path)==0)return true;
    if(ok) {
        /* FAT rename may not overwrite. Cache loss is acceptable; incomplete
         * data is not. Old complete file or new complete file, never partial. */
        struct stat info;
        if(stat(path,&info)==0 && S_ISREG(info.st_mode) && remove(path)==0 &&
           rename(part,path)==0)return true;
    }
    remove(part);
    return false;
}
static bool td_decode(const char *dir,const char *source,uint64_t bytes,int64_t date,
                     uint32_t *pixels,unsigned *w,unsigned *h)
{
    unsigned duration,sw,sh;
    return td_decode_info(dir,source,bytes,date,pixels,w,h,&duration,&sw,&sh);
}
static bool td_encode(const char *dir,const char *source,uint64_t bytes,int64_t date,
                     const uint32_t *pixels,unsigned w,unsigned h)
{
    return td_encode_info(dir,source,bytes,date,pixels,w,h,0,0,0);
}
static bool td_known_name(const char *name)
{
    if(!strcmp(name,"pending.tmp"))return true;
    if(strlen(name)!=7 || strcmp(name+3,".bin"))return false;
    unsigned slot=0;
    for(unsigned i=0;i<3;++i) {
        if(name[i]<'0' || name[i]>'9')return false;
        slot=slot*10+(unsigned)(name[i]-'0');
    }
    return slot<TD_SLOTS;
}
#endif
