"""Confirm new deliveries still reach Activity without success spam in the notification inbox."""
from pathlib import Path
import tempfile,subprocess,shutil,os
root=Path(__file__).resolve().parents[1]
media=(root/'media.c').read_text('utf8');main=(root/'main.c').read_text('utf8')
func=media[media.index('bool media_take_sent_notice('):media.index('static void record_event(')]
a=media.index('    if (!strcmp(event, "Enviado"))');b=media.index('    FILE *file=fopen(path,"a");',a)
record=media[a:b]
code=r'''
#include <assert.h>
#include <string.h>
#include <stdbool.h>
#include <stdio.h>
#include "media.h"
static int history_lock, busy;
static size_t sent_count;static unsigned fresh_sent_notices;
static MediaSendEvent sent_events[MEDIA_SEND_HISTORY];
static int pthread_mutex_trylock(int *p){(void)p;return busy;}
static int pthread_mutex_unlock(int *p){(void)p;return 0;}
static void load_sent(const char *p){(void)p;}
static void remember_send(int d,const char*n,const char*c,const char*dest,unsigned bytes,unsigned elapsed,const char*t,const char*host){
 (void)d;(void)c;(void)dest;(void)bytes;(void)elapsed;(void)t;
 if(sent_count<MEDIA_SEND_HISTORY)++sent_count;
 memmove(sent_events+1,sent_events,(sent_count-1)*sizeof(*sent_events));
 snprintf(sent_events[0].name,sizeof(sent_events[0].name),"%s",n);
}
'''+func+'''
static void record(const char *event,const char *name){
 const char *path="",*channel="LAN",*destination="phone",*device_type="android",*host="192.0.2.1";
 unsigned bytes=4,elapsed_ms=64,date=5;
'''+record+''' }
int main(void){
 MediaSendEvent e;
 remember_send(0,"old","LAN","PC",1,2,"pc",NULL);
 assert(!media_take_sent_notice(&e));
 record("Ofrecido","offered");record("fallo","err");assert(!media_take_sent_notice(&e));
 record("Enviado","first");record("Enviado","second");
 busy=1;assert(!media_take_sent_notice(&e));busy=0;
 assert(media_take_sent_notice(&e)&&!strcmp(e.name,"first"));
 assert(media_take_sent_notice(&e)&&!strcmp(e.name,"second"));assert(!media_take_sent_notice(&e));
 for(unsigned i=0;i<MEDIA_SEND_HISTORY+11;++i){char buf[32];snprintf(buf,sizeof(buf),"%u",i);record("Enviado",buf);}
 assert(media_take_sent_notice(&e)&&!strcmp(e.name,"11"));
 return 0;
}
'''
assert 'while(media_take_sent_notice(&delivered))' in main
delivery=main[main.index('while(media_take_sent_notice(&delivered))'):main.index('char issue_title[95]',main.index('while(media_take_sent_notice(&delivered))'))]
assert 'add_transfer_issue(' not in delivery and 'media_take_received(NULL,&recent_media)' in delivery
assert 'NC_RECEIVE_FAIL;view.issues[0].notice_object=*object' in main
assert 'drive_take_issue(' in main
with tempfile.TemporaryDirectory() as d:
 p=Path(d);(p/'check.c').write_text(code,'utf8');exe='check.exe' if os.name=='nt' else 'check'
 subprocess.run(['cl','/nologo','/utf-8','/std:c11','/I'+str(root),'check.c'] if shutil.which('cl') else ['cc','-std=c11','-I'+str(root),'check.c','-o',exe],cwd=p,check=True)
 subprocess.run([str(p/exe)],cwd=p,check=True)
print('New confirmations with actual file/destination; no replay, false offers or blocking: OK.')
