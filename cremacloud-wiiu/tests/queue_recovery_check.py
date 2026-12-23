"""Run the real cold-start queue reader and on-disk checkpoint format with a fake directory enumeration; the fixture never contacts a device."""
import os, shutil, subprocess, tempfile
from pathlib import Path
root=Path(__file__).resolve().parents[1];src=(root/'send_queue.c').read_text('utf8')
scan=src[src.index('void send_queue_load_interrupted('):src.index('void send_queue_shutdown(')]
case=r"""
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include "queue_recovery.h"
#ifndef S_ISREG
#define S_ISREG(m) (((m)&_S_IFMT)==_S_IFREG)
#endif
typedef int DIR;struct dirent {char d_name[64];};static struct dirent entries[4];static int cur;
static DIR *opendir(const char*p){cur=0;return &cur;}
static struct dirent *readdir(DIR*d){return cur<4&&*entries[cur].d_name?&entries[cur++]:NULL;}
static void closedir(DIR*d){}
#define QUEUE_BATCHES 8
#define QUEUE_MAX_TARGETS 24
#define cc_text(x) "Message"
#define pthread_mutex_unlock(x) ((void)0)
#define pthread_mutex_lock(x) ((void)0)
enum{QUEUED=1,SEND_FAILED=2};
typedef struct{char host[16],name[80],type[24];unsigned short port;} Peer;
typedef struct{Peer device;char ticket[32],error[220];struct{char id[33],sha[65];long offset;}resume;long recorded_offset;
unsigned state,progress;bool recovered,paused,can_pause,recovery_locked;} Destination;
typedef struct{unsigned id;char source[600],mount[128],stage_delete[320];struct{char game[128];}save;bool media,account_backup;
FILE*stage_file;uint64_t transfer_bytes;size_t count;Destination targets[24];}Batch;
static Batch batches[8];static unsigned revision;static Batch*claim_slot(const char**err){
 for(unsigned i=0;i<8;i++)if(!batches[i].id){batches[i].id=i+1;return &batches[i];}return NULL;}
""" +scan+r"""
int main(){
 const char*key="queue-0123456789abcdef00000001";
 const char*other="queue-0123456789abcdef00000002";
 QueueTicket q={0};memcpy(q.magic,"CREAMQ1",8);strcpy(q.rel,CREAM_MEDIA_DIR "/song.bin");strcpy(q.title,"song.bin");
 strcpy(q.host,"192.0.2.8");strcpy(q.name,"Nubia");strcpy(q.type,"android");q.port=8765;q.kind=0;q.attempted=1;
 memset(q.resume_id,'1',32);memset(q.digest,'a',64);q.total=8;q.offset=4;
 char path[512];snprintf(path,sizeof(path),".%s",q.rel);FILE*f=fopen(path,"wb");assert(f);fwrite("abcdefgh",1,8,f);fclose(f);
 struct stat st;assert(!stat(path,&st));q.mtime=st.st_mtime;assert(qr_write(".",key,&q));strcpy(entries[0].d_name,key);strcpy(entries[1].d_name,key);
 q.resume_id[0]=q.digest[0]=0;q.offset=0;assert(qr_write(".",other,&q));strcpy(entries[2].d_name,other);
 send_queue_load_interrupted(".");
 assert(batches[0].count==2 && batches[0].stage_file && !batches[0].stage_delete[0]);
 Destination *ready=&batches[0].targets[0],*unsure=&batches[0].targets[1];
 assert(ready->paused&&ready->state==QUEUED&&ready->recovered&&ready->resume.offset==4&&strlen(ready->resume.id)==32);
 assert(unsure->state==SEND_FAILED&&unsure->recovery_locked);
 assert(!qr_path(CREAM_MEDIA_DIR "/../credential")&&!qr_path("/other/path"));
 assert(!qr_name("../queue-0123456789abcdef00000001"));assert(!qr_v4("192.0.2.300"));
 fclose(batches[0].stage_file);qr_drop(".",key);assert(!qr_read(".",key,&q)&&!stat(path,&st));return 0;}
"""
with tempfile.TemporaryDirectory() as tmp:
 d=Path(tmp);(d/'wiiu/apps/Cream_Cloud/confi').mkdir(parents=True);(d/'CreamCloud SD/Multimedia').mkdir(parents=True);(d/'case.c').write_text(case,'utf8')
 exe=d/('case.exe' if os.name=='nt' else 'case')
 cmd=['cl','/nologo','/std:c11','/utf-8','/I'+str(root),str(d/'case.c'),'/Fe:'+str(exe)] if shutil.which('cl') else ['cc','-std=c11','-I'+str(root),str(d/'case.c'),'-o',str(exe)]
 subprocess.run(cmd,cwd=d,check=True);subprocess.run([str(exe)],cwd=d,check=True)
print("Real queue cold-start: same peer/stage/ack, no automatic network dispatch, ambiguous outcome locked, duplicate marker rejected; original file preserved.")
