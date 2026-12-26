"""Exercise actual scoped native receiver-error route and offer poller without disk or LAN."""
from pathlib import Path
import os,subprocess,shutil,tempfile
root=Path(__file__).resolve().parents[1]
s=(root/'lan.c').read_text('utf8')
route=s[s.index('static void host_receipt_error('):s.index('static void host_decline_offer(')]
poll=s[s.index('int lan_offer_result('):s.index('static atomic_uint outbox_sequence;')]
unit=r'''
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <stdint.h>
#include <stdbool.h>
#ifdef _WIN32
#define strcasecmp _stricmp
#else
#include <strings.h>
#endif
typedef struct { bool ready; } LanPeer;
typedef struct { unsigned address;bool receipt_error;char id[48],hash[65]; } OutboxFile;
#define OUTBOX_LIMIT 2
static int outbox_lock,status;
static LanPeer peer;
static unsigned client_address;
static char hdr[65],delivered_offers[128][48];static bool declined_offers[128];
static OutboxFile offers[2];static bool dropped;
#define pthread_mutex_lock(a) ((void)0)
#define pthread_mutex_unlock(a) ((void)0)
static LanPeer *find_peer(unsigned ip,bool newpeer){return &peer;}
static bool disconnected(unsigned ip){return dropped;}
static bool remote_verified(unsigned ip){return false;}
static void expire_offers(void){}
static bool read_upload_header(const char *k,char *out,size_t n,bool dec){snprintf(out,n,"%s",hdr);return true;}
static void http_reply(int c,const char *reason,const char *body){status=c;}
'''+route+poll+r'''
int main(void){
 strcpy(offers[0].id,"wiiu-a");offers[0].address=42;memset(offers[0].hash,'a',64);strcpy(hdr,offers[0].hash);
 client_address=42;host_receipt_error("wiiu-a");assert(status==403 && !lan_offer_result("wiiu-a"));
 peer.ready=true;client_address=24;host_receipt_error("wiiu-a");assert(status==404 && !lan_offer_result("wiiu-a"));
 client_address=42;hdr[0]='b';host_receipt_error("wiiu-a");assert(status==404 && !offers[0].receipt_error);
 hdr[0]='a';host_receipt_error("unknown");assert(status==404);
 host_receipt_error("wiiu-a");assert(status==200 && lan_offer_result("wiiu-a")==4 && offers[0].address==42);
 host_receipt_error("wiiu-a");assert(status==200 && lan_offer_result("wiiu-a")==4);
 dropped=true;host_receipt_error("wiiu-a");assert(status==403);
 dropped=false;offers[0].address=0;strcpy(delivered_offers[0],"wiiu-a");
 host_receipt_error("wiiu-a");assert(status==404 && lan_offer_result("wiiu-a")==1);
}
'''
with tempfile.TemporaryDirectory() as d:
 p=Path(d);(p/'t.c').write_text(unit,encoding='utf8');win=bool(shutil.which('cl'));out='t.exe' if os.name=='nt' else 't'
 subprocess.run(['cl','/nologo','/utf-8','/std:c11','t.c'] if win else ['cc','t.c','-o',out],cwd=p,check=True)
 subprocess.run([str(p/out)],cwd=p,check=True)
print("Native peer receipt: verified peer, operation and digest; error vs success, retry and idempotence passed.")
