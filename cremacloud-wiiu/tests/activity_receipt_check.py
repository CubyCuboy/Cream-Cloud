"""Exercise versioned receipts and per-row Activity address reveals, using shipping C."""
from pathlib import Path
import os, shutil, subprocess, tempfile
root=Path(__file__).resolve().parents[1]
media=(root/'media.c').read_text('utf8'); ui=(root/'ui.c').read_text('utf8')
def cut(s,a,b): return s[s.index(a):s.index(b,s.index(a)+1)]
source = r"""
#include <assert.h>
#include <stdint.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "media.h"
#include "activity_peer.h"
#define mkdir(a,b) ((void)0)
#define pthread_mutex_lock(a) ((void)0)
#define pthread_mutex_unlock(a) ((void)0)
static char inbox[2]=".";
""" + cut(media,"static MediaSendEvent sent_events","bool media_sent_snapshot") + cut(media,"static void record_event(","bool media_clear_movement_archive(") + r"""
typedef struct {uint64_t activity_ips[12];unsigned activity_ip_slot;bool lan_private_ips;} UiView;
static uint64_t ids[3]={4,6,9};
static uint64_t history_peer(const UiView *v,size_t n,char name[100],char host[16]){return ids[n];}
""" + cut(ui,"static bool history_ip_visible(","bool ui_activity_focus_available(") + r"""
int main(void){
    char name[60],host[16];activity_peer_name("Nubia · 192.0.2.4 · Red local",name,sizeof(name),host);
    assert(!strcmp(name,"Nubia")&&!strcmp(host,"192.0.2.4"));
    activity_peer_name("192.0.2.4",name,sizeof(name),host);assert(!*name && !strcmp(host,"192.0.2.4"));
    activity_peer_name("PC · 192.16",name,sizeof(name),host);assert(!*host && !strcmp(name,"PC"));
    activity_peer_name("v1.2.3",name,sizeof(name),host);assert(!*host && !strcmp(name,"v1.2.3"));
    activity_peer_name("PC · 999.1.2.3",name,sizeof(name),host);assert(!*host && !strcmp(name,"PC"));
    UiView v={0};assert(!history_ip_visible(&v,4));assert(ui_history_toggle_ip(&v,0)&&ui_history_toggle_ip(&v,1));
    assert(history_ip_visible(&v,4)&&history_ip_visible(&v,6)&&!history_ip_visible(&v,9));
    ids[0]=9;ids[2]=4;assert(ui_history_toggle_ip(&v,2));assert(!history_ip_visible(&v,4)&&history_ip_visible(&v,6));
    v.lan_private_ips=true;assert(!ui_history_toggle_ip(&v,2)&&!history_ip_visible(&v,6));
    FILE *f=fopen(".transferencias.tsv","w");assert(f);
    fputs("1\tEnviado\ta.zip\tWii U\tLAN\tOld peer\n",f);
    fputs("2\tEnviado\tb.zip\tWii U\tLAN\tExisting\t2048\t912\tandroid\n",f);fclose(f);
    record_event("Enviado","c.zip","Wii U","LAN","Nubia",5000,62134,"android","192.0.2.4",NULL);
    assert(sent_count==3 && sent_events[0].elapsed_ms==62134 && sent_events[0].bytes==5000);
    uint64_t recorded_date=sent_events[0].date;assert(recorded_date>2);
    sent_count=sent_revision=0;sent_loaded=false;memset(sent_events,0,sizeof(sent_events));load_sent(".transferencias.tsv");
    assert(sent_count==3&&sent_events[0].date==(int64_t)recorded_date&&sent_events[0].elapsed_ms==62134&&!strcmp(sent_events[0].host,"192.0.2.4"));
    assert(sent_events[1].elapsed_ms==912&&!sent_events[1].host[0] && !sent_events[2].elapsed_ms);
    media_record_transfer_error(2,"failed.zip","LAN","Wii U","Nubia","android","Failure 192.0.2.4\nretry");
    assert(sent_count==3); /* a failed operation must not be counted as sent */
    f=fopen(".transferencias.tsv","r");assert(f);char line[1024],last[1024]={0};
    while(fgets(line,sizeof(line),f))strcpy(last,line);fclose(f);
    assert(strstr(last,"ErrorEnviado")&&strstr(last,"failed.zip")&&!strstr(last,"192.0.2.4"));
    return 0;
}
"""
with tempfile.TemporaryDirectory() as tmp:
    home=Path(tmp); f=home/'test.c'; f.write_text(source,encoding='utf8')
    exe=home/('test.exe' if os.name=='nt' else 'test')
    args=(['cl','/nologo','/utf-8','/TC','/std:c11','/I'+str(root),str(f),'/Fe:'+str(exe)] if shutil.which('cl') else ['cc','-std=c11','-I',str(root),str(f),'-o',str(exe)])
    subprocess.run(args,check=True,cwd=home);subprocess.run([str(exe)],check=True,cwd=home)
drive=(root/'drive.c').read_text('utf8')
assert 'media_record_send(' not in drive
assert 'drive_activity_receipt(ordinal,&receipt)' in ui and 'date=receipt.date;ms=receipt.elapsed_ms' in ui
print('Activity address privacy, per-record toggles, old histories and measured timestamp/duration roundtrip passed.')
