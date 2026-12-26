"""Execute native resume receiver boundaries and idempotence with fake filesystem/network/crypto backend.
Crypto itself is exercised by JVM SHA-256 tests; Wii U mbedTLS is checked via native compiler."""
from pathlib import Path
import os, shutil, subprocess, tempfile
root=Path(__file__).resolve().parents[1]
lan=(root/'lan.c').read_text(encoding='utf-8')
ui=(root/'ui.c').read_text(encoding='utf-8')
queue=(root/'send_queue.c').read_text(encoding='utf-8')
def cut(a,b):
    start=lan.index(a)
    return lan[start:lan.index(b,start)]
source=r"""
#include <assert.h>
#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#ifdef _WIN32
#define strcasecmp _stricmp
#endif
#define OSSecondsToTicks(x) ((OSTime)(x))
#define OSTicksToMilliseconds(x) (x)
typedef uint64_t OSTime;
static OSTime now=100;
static OSTime OSGetSystemTime(void){return now;}
enum {RESUME_BLOCK=256*1024,RESUME_MAX=64*1024*1024,LAN_MAX_SERVERS=8};
typedef struct {char name[80],type[24];} LanServer;
typedef struct {bool ready;LanServer device;OSTime seen;} LanPeer;
typedef struct {uint32_t value;} mbedtls_sha256_context;
static void mbedtls_sha256_init(mbedtls_sha256_context *c){c->value=0;}
static void mbedtls_sha256_free(mbedtls_sha256_context *c){(void)c;}
static int mbedtls_sha256_starts_ret(mbedtls_sha256_context *c,int n){c->value=2166136261u;(void)n;return 0;}
static int mbedtls_sha256_update_ret(mbedtls_sha256_context *c,const unsigned char *p,size_t n){while(n--)c->value=(c->value^*p++)*16777619u;return 0;}
static int mbedtls_sha256_finish_ret(mbedtls_sha256_context *c,unsigned char out[32]){for(int i=0;i<32;++i)out[i]=(unsigned char)(c->value>>((i%4)*8));return 0;}
static int mbedtls_sha256_ret(const unsigned char *p,size_t n,unsigned char out[32],int mode){mbedtls_sha256_context c;mbedtls_sha256_starts_ret(&c,mode);mbedtls_sha256_update_ret(&c,p,n);return mbedtls_sha256_finish_ret(&c,out);}
static LanServer verified_remote_identity[LAN_MAX_SERVERS];
static uint32_t verified_remote_ips[LAN_MAX_SERVERS];
static uint32_t client_address=1,upload_address;
static LanPeer peer={.ready=true,.device={"PC","windows_cemu"}};
static bool disconnected(uint32_t ip){(void)ip;return false;}
static bool remote_verified(uint32_t ip){return ip==1||ip==3;}
static LanPeer *find_peer(uint32_t ip,bool create){(void)create;return (ip==1||ip==3)?&peer:NULL;}
typedef struct {char address[16],sender[80];unsigned rule;} TrustedSender;
static TrustedSender saved_trust[16];static size_t saved_count;
static unsigned global_rule=1;
static size_t permission_slot(const char *a,const char *b){(void)a;(void)b;return 0;}
static bool test_allow=true;static bool allow_sender(void){return test_allow;}
static bool sd_free_space(const char *p,uint64_t *n){(void)p;*n=1024ull*1024*1024;return true;}
static char receive_mount[32];
static bool drive_lan_temporary(char *dst,size_t n){return snprintf(dst,n,"resume-fixture.part")<(int)n;}
static int status,commit_count;
static char response[512];
static void http_reply(int code,const char *reason,const char *text){(void)reason;status=code;snprintf(response,sizeof(response),"%s",text);}
static void reply_to_upload(int code,const char *reason,const char *text){http_reply(code,reason,text);}
static char incoming_zip_path[380],incoming_name[160],incoming_sender[80],incoming_sha[65];
static bool incoming_tree,awaiting_permission;
static int upload_socket=-1,host_client=10;
#define CONSENT_DETACHED -2
static bool upload_busy(void){return upload_socket!=-1;}
typedef struct{uint32_t address;char id[33],body[256];int status;OSTime seen;} ConsentReply;
static char upload_consent_id[33];static ConsentReply consent_replies[16],*active_consent;static unsigned consent_cursor;
static int consent_ack_socket=-1;static char consent_ack_buf[256];static size_t consent_ack_offset,consent_ack_size;static OSTime consent_ack_until;
static void close_consent_ack(void){consent_ack_socket=-1;}
static size_t upload_total,upload_remaining;
static OSTime upload_deadline,upload_started;
static size_t upload_response_size;
typedef enum { TRANSFER_PAUSE, TRANSFER_RESUME, TRANSFER_CANCEL, TRANSFER_PRIORITIZE } TransferControl;
typedef struct { char name[160],sender[80],host[16],type[24];uint64_t bytes,elapsed_ms,key;unsigned progress;bool paused,priority,can_pause,can_priority,reconnecting,deferred; } LanReceiveInfo;
enum {LAN_DENY};static void lan_resolve_offer(int permission){(void)permission;}
static char pending_digest[65];
typedef struct{char address[16],device[80],file[160];uint64_t bytes;bool save;unsigned serial;} LanOffer;
static unsigned consent_sequence;
static LanOffer pending_offer;
#define SAVE_TREE_MIME "application/x-cream-save-tree"
struct in_addr {uint32_t s_addr;};
#define AF_INET 2
static const char *inet_ntop(int f,const void *src,char *dst,size_t n){(void)f;(void)src;snprintf(dst,n,"192.168.1.1");return dst;}
static void reset_incoming_zip(void){if(*incoming_zip_path)remove(incoming_zip_path);*incoming_zip_path=0;upload_socket=-1;}
static void home_menu_protect(void){}
static char offset_text[32],total_text[32],full_sha[65],chunk_sha[65],id[]="0123456789abcdef0123456789abcdef";
static bool async_capable;
static bool read_upload_header(const char *key,char *out,size_t n,bool decode){
    (void)decode;const char *value=NULL;
    if(!strcmp(key,"X-Crema-Consent-Id")&&async_capable)value=id;
    else if(!strcmp(key,"X-Crema-Resume-Id"))value=id;
    else if(!strcmp(key,"X-Crema-Offset"))value=offset_text;
    else if(!strcmp(key,"X-Crema-Total"))value=total_text;
    else if(!strcmp(key,"X-Crema-Filename"))value="clip.mp4";
    else if(!strcmp(key,"X-Crema-Mime"))value="video/mp4";
    else if(!strcmp(key,"X-Crema-Device-Type"))value="windows_cemu";
    else if(!strcmp(key,"X-Crema-Sender"))value="PC";
    else if(!strcmp(key,"X-Crema-Pause-Version"))value="1";
    else if(!strcmp(key,"X-Crema-Sha256"))value=full_sha;
    else if(!strcmp(key,"X-Crema-Block-Sha256"))value=chunk_sha;
    if(!value||strlen(value)>=n)return false;strcpy(out,value);return true;
}
""" + cut("static void hex_digest(","/* Probe only") + cut("enum { RESUME_SLOTS=","static void append_resume_recent(") + cut("static void resume_expire(","static void commit_offer(") + r"""
static void commit_offer(void){
    FILE *f=fopen(incoming_zip_path,"rb");assert(f);
    unsigned char *bytes=malloc(upload_total),digest[32];assert(bytes);
    assert(fread(bytes,1,upload_total,f)==upload_total);
    fclose(f);mbedtls_sha256_ret(bytes,upload_total,digest,0);free(bytes);
    char actual[65];hex_digest(actual,digest);assert(!strcmp(full_sha,actual));
    ++commit_count;resume_result(true);reset_incoming_zip();
    reply_to_upload(201,"Created","{\"status\":\"stored\",\"verified_sha256\":true}");
}
""" + cut("static void serve_consent(const char *id,bool cancel)\n{","static void receive_zip_bytes(") + cut("static bool decimal_size(const char *value,size_t *out)\n{","static void close_host_client(")+r"""
static void block(const unsigned char *bytes,size_t length,size_t offset){
    unsigned char digest[32];mbedtls_sha256_ret(bytes,length,digest,0);hex_digest(chunk_sha,digest);
    snprintf(offset_text,sizeof(offset_text),"%zu",offset);
    host_client=10;resume_receive((const char*)bytes,length);
}
int main(void){
    const size_t total=RESUME_BLOCK*2+17;
    unsigned char *bytes=malloc(total);assert(bytes);
    for(size_t i=0;i<total;++i)bytes[i]=(unsigned char)(i*17+9);
    unsigned char digest[32];mbedtls_sha256_ret(bytes,total,digest,0);hex_digest(full_sha,digest);
    snprintf(total_text,sizeof(total_text),"%zu",total);
    block(bytes,RESUME_BLOCK,0);assert(status==200&&strstr(response,"262144"));
    block(bytes,RESUME_BLOCK,0);assert(status==200&&strstr(response,"262144"));
    assert(commit_count==0);
    LanReceiveInfo info;assert(lan_receive_info(&info)&&info.bytes==total);
    assert(lan_receive_control(TRANSFER_PAUSE)&&lan_receive_paused());
    block(bytes+RESUME_BLOCK,RESUME_BLOCK,RESUME_BLOCK);assert(status==423&&commit_count==0);
    assert(resume_incoming_progress(NULL,NULL)==(int)(RESUME_BLOCK*100/total));
    assert(lan_receive_control(TRANSFER_RESUME)&&!lan_receive_paused());
    client_address=2;block(bytes+RESUME_BLOCK,RESUME_BLOCK,RESUME_BLOCK);assert(status==403);client_address=1;
    block(bytes+RESUME_BLOCK*2,17,RESUME_BLOCK*2);assert(status==409&&commit_count==0);
    block(bytes+RESUME_BLOCK,RESUME_BLOCK,RESUME_BLOCK);assert(status==200&&strstr(response,"524288"));
    block(bytes+RESUME_BLOCK*2,17,RESUME_BLOCK*2);assert(status==201&&commit_count==1);
    block(bytes+RESUME_BLOCK*2,17,RESUME_BLOCK*2);assert(status==200&&commit_count==1);
    resume_clear_address(1);
    assert(resume_incoming_progress(NULL,NULL)==-1);
    block(bytes,RESUME_BLOCK,0);assert(status==200);
    assert(lan_receive_control(TRANSFER_CANCEL));
    assert(resume_incoming_progress(NULL,NULL)==-1);
    block(bytes+RESUME_BLOCK,RESUME_BLOCK,RESUME_BLOCK);assert(status==403&&commit_count==1);
    resume_clear_address(0);
    client_address=1;block(bytes,RESUME_BLOCK,0);assert(status==200);
    LanReceiveInfo a,b;assert(lan_receive_at(0,&a)&&!a.can_priority);
    client_address=3;id[0]='f';block(bytes,RESUME_BLOCK,0);assert(status==200);
    assert(lan_receive_count()==2&&lan_receive_at(1,&b)&&a.key!=b.key&&b.can_priority);
    assert(lan_receive_key_control(b.key,TRANSFER_PRIORITIZE));
    assert(lan_receive_at(0,&info)&&info.key==b.key&&info.priority);
    client_address=1;id[0]='0';block(bytes+RESUME_BLOCK,RESUME_BLOCK,RESUME_BLOCK);
    assert(status==423&&lan_receive_at(1,&info)&&info.key==a.key&&info.deferred&&info.progress==a.progress);
    client_address=3;id[0]='f';
    block(bytes+RESUME_BLOCK,RESUME_BLOCK,RESUME_BLOCK);assert(status==200);
    block(bytes+RESUME_BLOCK*2,17,RESUME_BLOCK*2);assert(status==201);
    assert(!lan_receive_key_control(b.key,TRANSFER_CANCEL)&&lan_receive_count()==1);
    client_address=1;id[0]='0';block(bytes+RESUME_BLOCK,RESUME_BLOCK,RESUME_BLOCK);assert(status==200);
    block(bytes+RESUME_BLOCK*2,17,RESUME_BLOCK*2);assert(status==201&&commit_count==3);
    resume_clear_address(0);
    block(bytes,RESUME_BLOCK,0);assert(status==200);uint64_t key=resume_slots[0].key;
    id[0]='f';block(bytes,RESUME_BLOCK,0);assert(status==200);
    assert(!lan_receive_key_control(key,TRANSFER_PRIORITIZE)); /* same serialized sender */
    resume_slots[1].address=3;resume_slots[1].pause_capable=false;
    assert(!lan_receive_key_control(key,TRANSFER_PRIORITIZE)); /* legacy cannot yield */
    resume_clear_address(0);
    /* Disconnect one device mid-receive: verified spool and unrelated session survive.
       Returning sender must present exact id, filename, size, identity and offset. */
    client_address=1;id[0]='1';block(bytes,RESUME_BLOCK,0);assert(status==200);
    client_address=3;id[0]='3';block(bytes,RESUME_BLOCK,0);assert(status==200);
    uint64_t other=resume_slots[1].key;detach_receives(1);
    assert(!receive_live(&resume_slots[0])&&resume_slots[0].detached&&resume_slots[0].offset==RESUME_BLOCK);
    assert(lan_receive_count()==1&&lan_receive_at(0,&info)&&info.key==other);
    client_address=1;id[0]='1';block(bytes+RESUME_BLOCK*2,17,RESUME_BLOCK*2);assert(status==409&&resume_slots[0].detached);
    block(bytes+RESUME_BLOCK,RESUME_BLOCK,RESUME_BLOCK);assert(status==200&&!resume_slots[0].detached);
    global_rule=0;test_allow=false;
    block(bytes+RESUME_BLOCK*2,17,RESUME_BLOCK*2);assert(awaiting_permission&&resolving_resume==&resume_slots[0]);
    detach_receives(1);assert(!awaiting_permission&&!resolving_resume&&resume_slots[0].verified_spool&&resume_slots[0].path[0]&&!incoming_zip_path[0]);
    reset_incoming_zip(); /* old socket gone, spool stays; no consent inherited */
    block(bytes+RESUME_BLOCK*2,17,RESUME_BLOCK*2);assert(awaiting_permission&&resolving_resume==&resume_slots[0]&&commit_count==3);
    commit_offer();assert(commit_count==4);resume_clear_address(0);
    /* Exercise real consent entry and polling with fake system time. A verified
       human may wait arbitrarily long; another address cannot claim the ticket. */
    async_capable=true;awaiting_permission=false;upload_socket=-1;client_address=1;id[0]='1';
    block(bytes,RESUME_BLOCK,0);block(bytes+RESUME_BLOCK,RESUME_BLOCK,RESUME_BLOCK);block(bytes+RESUME_BLOCK*2,17,RESUME_BLOCK*2);
    assert(awaiting_permission&&upload_busy()&&upload_socket==CONSENT_DETACHED&&consent_ack_socket==10&&active_consent);
    for(int i=0;i<400;++i){now+=3;serve_consent(id,false);assert(status==202&&active_consent->seen==now);}
    client_address=3;serve_consent(id,false);assert(status==404&&awaiting_permission);
    client_address=1;serve_consent("bad",false);assert(status==404&&awaiting_permission);
    serve_consent(id,false);assert(status==202&&commit_count==4);
    resume_clear_address(0);
    free(bytes);return 0;
}
"""
assert "RECONNECTING" in queue and "Reconectando" in ui
assert "if(!download.chunked&&!download.receipt_required)" in lan
assert "if(ok){progress(100)" in lan
with tempfile.TemporaryDirectory() as tmp:
    path=Path(tmp)
    (path/'check.c').write_text(source,encoding='utf-8')
    name='check.exe' if os.name=='nt' else 'check'
    args=['cl','/nologo','/std:c11','/utf-8','check.c'] if shutil.which('cl') else ['cc','-std=c11','check.c','-o',name]
    subprocess.run(args,cwd=tmp,check=True)
    subprocess.run([str(path/name)],cwd=tmp,check=True)
print("Native LAN resumed verified boundaries, rejected wrong peers and skipped duplicate commit.")
