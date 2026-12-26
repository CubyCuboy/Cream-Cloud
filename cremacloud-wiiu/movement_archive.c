/* Current session remains in Activity; old completed rows have an immutable
   byte boundary even when a clock is adjusted or a session ends in a crash.
   Index offsets, not attachment names/bytes, are kept in memory. */
#include "movement_archive.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
static char ledger[480],backup[500],temp[500];static long past;
enum { MOVEMENT_INDEX_LIMIT=16384 };
typedef struct {long offset;unsigned char category;bool failed;} MovementIndex;
static MovementIndex *offsets;
static size_t count,capacity,first;
static size_t filtered_counts[MOVEMENT_CATEGORIES][2];
static bool loaded,truncated;
static struct {bool valid;size_t n;MovementReceipt value;} page_cache[3];
static void reset(void){memset(page_cache,0,sizeof(page_cache));memset(filtered_counts,0,sizeof(filtered_counts));free(offsets);offsets=NULL;count=capacity=first=0;loaded=truncated=false;}
void movement_begin(const char *journal){
 reset();ledger[0]=0;past=0;
 if(!journal||!*journal||strlen(journal)>=sizeof(ledger))return;
 strcpy(ledger,journal);snprintf(backup,sizeof(backup),"%s.archive-prev",ledger);snprintf(temp,sizeof(temp),"%s.archive-next",ledger);
 FILE *f=fopen(ledger,"rb");
 if(!f&&errno==ENOENT&&rename(backup,ledger)==0)f=fopen(ledger,"rb");
 if(f){if(!fseek(f,0,SEEK_END)){long n=ftell(f);if(n>=0)past=n;}fclose(f);}
}
static unsigned movement_category(const MovementReceipt *m){
 if(m->general)return MOVEMENT_ALL;
 if(!strcmp(m->channel,"LAN"))return m->sent?MOVEMENT_LAN_SENT:MOVEMENT_LAN_RECEIVED;
 if(!strcmp(m->channel,"Google Drive"))return m->sent?MOVEMENT_CLOUD_SENT:MOVEMENT_CLOUD_RECEIVED;
 return MOVEMENT_ALL;
}
static bool fields(char *line,MovementReceipt *m){
 char *parts[11]={line};if(!strchr(line,'\n'))return false;
 line[strcspn(line,"\r\n")]=0;for(unsigned i=1;i<11;i++){char *p=strchr(parts[i-1],'\t');if(!p)break;*p=0;parts[i]=p+1;}
 if(!parts[5])return false;
 const bool fail_sent=!strcmp(parts[1],"ErrorEnviado"),fail_recv=!strcmp(parts[1],"ErrorRecibido"),general=!strcmp(parts[1],"ErrorGeneral");
 const bool sent=!strcmp(parts[1],"Enviado")||fail_sent,received=!strcmp(parts[1],"Recibido")||fail_recv;
 if(!sent&&!received&&!general)return false;
 if(m){*m=(MovementReceipt){0};m->sent=sent;m->failed=fail_sent||fail_recv||general;m->general=general;
 m->finished=strtoll(parts[0],NULL,10);
 snprintf(m->name,sizeof(m->name),"%s",parts[2]);snprintf(m->origin,sizeof(m->origin),"%s",parts[3]);
 snprintf(m->channel,sizeof(m->channel),"%s",parts[4]);snprintf(m->destination,sizeof(m->destination),"%s",parts[5]);
 if(parts[6])m->bytes=strtoull(parts[6],NULL,10);
 if(parts[7])m->elapsed_ms=strtoull(parts[7],NULL,10);
 if(parts[8])snprintf(m->device_type,sizeof(m->device_type),"%s",parts[8]);
 if(m->failed&&parts[10])snprintf(m->error,sizeof(m->error),"%s",parts[10]);}
 return true;
}
static void tally(const MovementIndex *entry,bool add){
 const unsigned kind=entry->category;
 if(add){++filtered_counts[MOVEMENT_ALL][0];if(entry->failed)++filtered_counts[MOVEMENT_ALL][1];
     if(kind){++filtered_counts[kind][0];if(entry->failed)++filtered_counts[kind][1];}}
 else{--filtered_counts[MOVEMENT_ALL][0];if(entry->failed)--filtered_counts[MOVEMENT_ALL][1];
     if(kind){--filtered_counts[kind][0];if(entry->failed)--filtered_counts[kind][1];}}
}
bool movement_open(void){
 if(loaded)return true;if(!*ledger)return false;
 if(!past){loaded=true;return true;}FILE *f=fopen(ledger,"rb");if(!f)return false;
 char line[1024];long at;bool ok=true;
 while((at=ftell(f))>=0&&at<past&&fgets(line,sizeof(line),f)){
 if(!strchr(line,'\n')){int c;while((c=fgetc(f))!=EOF&&c!='\n'){}continue;}
 MovementReceipt receipt;
 if(ftell(f)>past||!fields(line,&receipt))continue;
 if(count==capacity&&capacity<MOVEMENT_INDEX_LIMIT){
     size_t next=capacity?capacity*2:64;if(next>MOVEMENT_INDEX_LIMIT)next=MOVEMENT_INDEX_LIMIT;
     MovementIndex *p=realloc(offsets,next*sizeof(*p));if(!p){ok=false;break;}offsets=p;capacity=next;
 }
 MovementIndex item={at,(unsigned char)movement_category(&receipt),receipt.failed};
 if(count==capacity){tally(&offsets[first],false);offsets[first]=item;first=(first+1)%capacity;truncated=true;}
 else offsets[(first+count++)%capacity]=item;
 tally(&item,true);
 }
 if(ferror(f)||at<0)ok=false;fclose(f);if(!ok)reset();else loaded=true;return ok;
}
size_t movement_count(void){return count;}
bool movement_truncated(void){return truncated;}
size_t movement_count_filtered(unsigned category,bool errors_only){
 return filtered_counts[category<MOVEMENT_CATEGORIES?category:MOVEMENT_ALL][errors_only?1:0];
}
bool movement_read(size_t n,MovementReceipt *r){
 if(!r||n>=count)return false;size_t slot=n%3;if(page_cache[slot].valid&&page_cache[slot].n==n){*r=page_cache[slot].value;return true;}FILE *f=fopen(ledger,"rb");if(!f)return false;
 char line[1024];const long offset=offsets[(first+count-1-n)%capacity].offset;
 bool ok=!fseek(f,offset,SEEK_SET)&&fgets(line,sizeof(line),f)&&fields(line,r);fclose(f);if(ok){page_cache[slot].valid=true;page_cache[slot].n=n;page_cache[slot].value=*r;}return ok;
}
bool movement_read_filtered(unsigned category,bool errors_only,size_t n,MovementReceipt *r){
 if(category>=MOVEMENT_CATEGORIES)category=MOVEMENT_ALL;
 if(n>=movement_count_filtered(category,errors_only))return false;
 if(!category&&!errors_only)return movement_read(n,r);
 for(size_t i=0;i<count;++i){const MovementIndex *entry=&offsets[(first+count-1-i)%capacity];
     if((!category||entry->category==category)&&(!errors_only||entry->failed)){
         if(!n)return movement_read(i,r);--n;
     }
 }
 return false;
}
bool movement_clear_previous(void){
 if(!*ledger)return false;if(!past)return true;
 FILE *in=fopen(ledger,"rb");if(!in)return false;FILE *out=fopen(temp,"wb");if(!out){fclose(in);return false;}
 bool ok=fseek(in,past,SEEK_SET)==0;char block[4096];size_t n;
 while(ok&&(n=fread(block,1,sizeof(block),in)))ok=fwrite(block,1,n,out)==n;
 if(ferror(in))ok=false;fclose(in);if(fclose(out))ok=false;
 if(!ok){remove(temp);return false;}
 if(remove(backup)&&errno!=ENOENT){remove(temp);return false;}
 if(rename(ledger,backup)){remove(temp);return false;}
 if(rename(temp,ledger)){rename(backup,ledger);return false;}
 remove(backup);reset();past=0;loaded=true;return true;
}
