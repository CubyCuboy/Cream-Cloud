/* Current session remains in Activity; old completed rows have an immutable
   byte boundary even when a clock is adjusted or a session ends in a crash.
   Index offsets, not attachment names/bytes, are kept in memory. */
#include "movement_archive.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
static char ledger[480],backup[500],temp[500];static long past;
static long *offsets;static size_t count,capacity;static bool loaded;
static struct {bool valid;size_t n;MovementReceipt value;} page_cache[3];
static void reset(void){memset(page_cache,0,sizeof(page_cache));free(offsets);offsets=NULL;count=capacity=0;loaded=false;}
void movement_begin(const char *journal){
 reset();ledger[0]=0;past=0;
 if(!journal||!*journal||strlen(journal)>=sizeof(ledger))return;
 strcpy(ledger,journal);snprintf(backup,sizeof(backup),"%s.archive-prev",ledger);snprintf(temp,sizeof(temp),"%s.archive-next",ledger);
 FILE *f=fopen(ledger,"rb");
 if(!f&&errno==ENOENT&&rename(backup,ledger)==0)f=fopen(ledger,"rb");
 if(f){if(!fseek(f,0,SEEK_END)){long n=ftell(f);if(n>=0)past=n;}fclose(f);}
}
static bool fields(char *line,MovementReceipt *m){
 char *parts[10]={line};if(!strchr(line,'\n'))return false;
 line[strcspn(line,"\r\n")]=0;for(unsigned i=1;i<10;i++){char *p=strchr(parts[i-1],'\t');if(!p)break;*p=0;parts[i]=p+1;}
 if(!parts[5]||(!strcmp(parts[1],"Enviado")?false:strcmp(parts[1],"Recibido")!=0))return false;
 if(m){*m=(MovementReceipt){0};m->sent=!strcmp(parts[1],"Enviado");m->finished=strtoll(parts[0],NULL,10);
 snprintf(m->name,sizeof(m->name),"%s",parts[2]);snprintf(m->origin,sizeof(m->origin),"%s",parts[3]);
 snprintf(m->channel,sizeof(m->channel),"%s",parts[4]);snprintf(m->destination,sizeof(m->destination),"%s",parts[5]);
 if(parts[6])m->bytes=strtoull(parts[6],NULL,10);
 if(parts[7])m->elapsed_ms=strtoull(parts[7],NULL,10);}
 return true;
}
bool movement_open(void){
 if(loaded)return true;if(!*ledger)return false;
 if(!past){loaded=true;return true;}FILE *f=fopen(ledger,"rb");if(!f)return false;
 char line[1024];long at;bool ok=true;
 while((at=ftell(f))>=0&&at<past&&fgets(line,sizeof(line),f)){
 if(!strchr(line,'\n')){int c;while((c=fgetc(f))!=EOF&&c!='\n'){}continue;}
 if(ftell(f)>past||!fields(line,NULL))continue;
 if(count==capacity){size_t next=capacity?capacity*2:64;if(next<capacity||next>SIZE_MAX/sizeof(long)){ok=false;break;}
 long *p=realloc(offsets,next*sizeof(*p));if(!p){ok=false;break;}offsets=p;capacity=next;}
 offsets[count++]=at;}
 if(ferror(f)||at<0)ok=false;fclose(f);if(!ok)reset();else loaded=true;return ok;
}
size_t movement_count(void){return count;}
bool movement_read(size_t n,MovementReceipt *r){
 if(!r||n>=count)return false;size_t slot=n%3;if(page_cache[slot].valid&&page_cache[slot].n==n){*r=page_cache[slot].value;return true;}FILE *f=fopen(ledger,"rb");if(!f)return false;
 char line[1024];bool ok=!fseek(f,offsets[count-1-n],SEEK_SET)&&fgets(line,sizeof(line),f)&&fields(line,r);fclose(f);if(ok){page_cache[slot].valid=true;page_cache[slot].n=n;page_cache[slot].value=*r;}return ok;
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
