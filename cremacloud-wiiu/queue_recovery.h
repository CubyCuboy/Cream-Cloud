/* Disk format v1 is private to the PPC app. Never store a socket/token, a
   pointer, an active consent request, or an absolute path supplied by a peer. */
#pragma once
#include <string.h>
#include <stdint.h>
#include <stdbool.h>
#include <stdio.h>
#include <errno.h>
#include "cream_paths.h"
typedef struct {char magic[8],rel[600],title[128],host[16],name[80],type[24],resume_id[33],digest[65];
 uint64_t total;int64_t mtime;uint32_t offset,port,kind,attempted;} QueueTicket;
static inline bool qr_name(const char *s){
 return s&&strlen(s)==30&&!strncmp(s,"queue-",6)&&strspn(s+6,"abcdef0123456789")==24;
}
static inline bool qr_root(const char *s,const char *dir){size_t n=strlen(dir);return !strncmp(s,dir,n)&&s[n]=='/'&&s[n+1];}
static inline bool qr_path(const char *rel){
 if(!rel||!*rel||strstr(rel,"//")||strchr(rel,'\\')||strchr(rel,':')||strstr(rel,"/../")||strstr(rel,"/./"))return false;
 size_t n=strlen(rel);if(n>2&&(!strcmp(rel+n-2,"/.")||(n>3&&!strcmp(rel+n-3,"/.."))))return false;
 for(const unsigned char*p=(const unsigned char*)rel;*p;p++)if(*p<32)return false;
 return qr_root(rel,CREAM_TEMP_DIR)||qr_root(rel,CREAM_RECEIVED_DIR)||qr_root(rel,CREAM_MEDIA_DIR)||qr_root(rel,"/wiiu/screenshots");
}
static inline bool qr_v4(const char *p){
 for(int i=0;i<4;i++){int n=0,v=0;while(*p>='0'&&*p<='9'){v=v*10+*p++-'0';if(++n>3)return false;}
 if(!n||v>255||((i<3)?(*p++!='.'):(*p!=0)))return false;}return true;
}
static inline bool qr_valid(const QueueTicket *x){
#define QR_Z(field) memchr(x->field,0,sizeof(x->field))
 if(memcmp(x->magic,"CREAMQ1",8)||!QR_Z(rel)||!QR_Z(title)||!QR_Z(host)||!QR_Z(name)||!QR_Z(type)||!QR_Z(resume_id)||!QR_Z(digest))return false;
#undef QR_Z
 if(!qr_path(x->rel)||!x->title[0]||!qr_v4(x->host)||!x->name[0]||x->port<1||x->port>65535||
    x->kind>2||x->attempted>1||!x->total||x->offset>=x->total)return false;
 if(!*x->resume_id)return !x->offset&&!*x->digest;
 return strlen(x->resume_id)==32&&strspn(x->resume_id,"0123456789abcdef")==32&&strlen(x->digest)==64&&strspn(x->digest,"0123456789abcdef")==64;
}
static inline bool qr_file(char *out,size_t cap,const char *mount,const char *key,const char *ending){
 if(!mount||!*mount||!qr_name(key))return false;int n=snprintf(out,cap,"%s" CREAM_CONFIG_DIR "/%s%s",mount,key,ending);return n>0&&(size_t)n<cap;
}
static inline bool qr_read(const char *mount,const char *key,QueueTicket *x){
 char path[480];if(!qr_file(path,sizeof(path),mount,key,""))return false;FILE *f=fopen(path,"rb");if(!f)return false;
 bool ok=fread(x,sizeof(*x),1,f)==1&&fgetc(f)==EOF&&!ferror(f)&&qr_valid(x);fclose(f);return ok;
}
static inline bool qr_write(const char *mount,const char *key,const QueueTicket *x){
 char file[480],part[480],old[480];if(!qr_valid(x)||!qr_file(file,sizeof(file),mount,key,"")||!qr_file(part,sizeof(part),mount,key,".part")||!qr_file(old,sizeof(old),mount,key,".old"))return false;
 FILE*f=fopen(part,"wb");if(!f)return false;bool ok=fwrite(x,sizeof(*x),1,f)==1;if(fclose(f))ok=false;
 if(!ok){remove(part);return false;}if(rename(part,file)==0){remove(old);return true;}
 if(remove(old)&&errno!=ENOENT)return false;if(rename(file,old))return false;
 if(rename(part,file)){rename(old,file);return false;}remove(old);return true;
}
static inline void qr_drop(const char *mount,const char *key){
 char path[480];const char*s[]={"",".old",".part"};for(int i=0;i<3;i++)if(qr_file(path,sizeof(path),mount,key,s[i]))remove(path);
}
