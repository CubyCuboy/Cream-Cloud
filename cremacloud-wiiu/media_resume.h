#ifndef CREAM_MEDIA_RESUME_H
#define CREAM_MEDIA_RESUME_H
/* Bounded, disposable bookmarks keyed by exact file path, mtime, size.
 * The source is never opened for writing. A start-over marker is zero. */
#include "thumb_disk.h"
#include "media.h"
enum { RESUME_SLOT_COUNT=128, RESUME_FIRST_MS=5000, RESUME_END_MS=3000 };
static bool resume_file_path(const char *dir,const char *path,char out[768])
{
    if(!dir || !*dir || !path || !*path)return false;
    unsigned slot=(unsigned)(td_hash(path,strlen(path))%RESUME_SLOT_COUNT);
    int n=snprintf(out,768,"%s/r%03u.bin",dir,slot);
    return n>0 && n<768;
}
static int resume_value(int position,int duration)
{
    if(position<RESUME_FIRST_MS || duration<=0 || position>=duration ||
       duration-position<=RESUME_END_MS)return 0;
    return position;
}
static int resume_read(const char *dir,const MediaItem *item)
{
    char file[768],name[600];uint8_t header[40];
    if(!item || !resume_file_path(dir,item->path,file))return 0;
    FILE *f=fopen(file,"rb");if(!f)return 0;
    bool valid=fread(header,1,sizeof(header),f)==sizeof(header) &&
        !memcmp(header,"CCRESUM1",8) && td_get(header+8,8)==item->bytes &&
        td_get(header+16,8)==(uint64_t)item->date;
    uint64_t n=valid?td_get(header+24,4):0,pos=valid?td_get(header+28,4):0;
    valid=valid && n>0 && n<sizeof(name) && n==strlen(item->path) &&
        fread(name,1,(size_t)n,f)==n && !memcmp(name,item->path,(size_t)n) &&
        fgetc(f)==EOF && !ferror(f) && (td_hash(name,(size_t)n)^td_hash(header,32))==td_get(header+32,8);
    fclose(f);
    return valid && pos>0 && pos<=INT32_MAX?(int)pos:0;
}
static bool resume_write(const char *dir,const MediaItem *item,int position,int duration)
{
    char file[768],part[768];uint8_t header[40];
    if(!item || !resume_file_path(dir,item->path,file))return false;
    const size_t n=strlen(item->path);
    if(n==0 || n>599)return false;
    int length=snprintf(part,sizeof(part),"%s/pending.tmp",dir);
    if(length<=0 || length>=(int)sizeof(part))return false;
    memcpy(header,"CCRESUM1",8);
    td_put(header+8,item->bytes,8);td_put(header+16,(uint64_t)item->date,8);
    td_put(header+24,n,4);td_put(header+28,resume_value(position,duration),4);
    td_put(header+32,td_hash(item->path,n)^td_hash(header,32),8);
    if(remove(part) && errno!=ENOENT)return false;
    FILE *f=fopen(part,"wb");if(!f)return false;
    bool ok=fwrite(header,1,sizeof(header),f)==sizeof(header) && fwrite(item->path,1,n,f)==n;
    if(fflush(f)||ferror(f))ok=false;
    if(fclose(f))ok=false;
    if(ok && rename(part,file)==0)return true;
    if(ok){
        struct stat info;
        if(!stat(file,&info)&&S_ISREG(info.st_mode)&&!remove(file)&&!rename(part,file))return true;
    }
    remove(part);
    return false;
}
#endif
