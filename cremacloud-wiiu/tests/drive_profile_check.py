"""Offline Drive account flow: synthetic /about & PNG, real decoder, cache and UI publication. No personal files."""
import os, shutil, struct, subprocess, tempfile, zlib
from pathlib import Path
root=Path(__file__).resolve().parents[1]
src=(root/'drive_profile.inc').read_text(encoding='utf8')
drive=(root/'drive.c').read_text(encoding='utf8')
ui=(root/'ui.c').read_text(encoding='utf8')
wizard=(root/'setup_ui.inc').read_text(encoding='utf8')
def section(a,b): return src[src.index(a):src.index(b,src.index(a)+len(a))]
def png(w,h,data):
    def chunk(name,dat): return struct.pack('>I',len(dat))+name+dat+struct.pack('>I',zlib.crc32(name+dat)&0xffffffff)
    return b'\x89PNG\r\n\x1a\n'+chunk(b'IHDR',struct.pack('>IIBBBBB',w,h,8,2,0,0,0))+chunk(b'IDAT',zlib.compress(data))+chunk(b'IEND',b'')
def ca(name,b):return 'static const unsigned char '+name+'[]={'+','.join(map(str,b))+'};\n'
assert 'dp_request(link,NULL,NULL,&img)' in src and 'DP_OPT(CURLOPT_FOLLOWLOCATION,0L)' in src
assert 'DP_OPT(CURLOPT_SSL_VERIFYHOST,2L)' in src and 'DP_OPT(CURLOPT_SSL_VERIFYPEER,1L)' in src
assert 'access && strcmp(url,DP_ABOUT)' in src and 'scope=' not in src and 'printf("http' not in src
assert 'user(displayName,photoLink,permissionId)' in src and 'dp_reset();view.linked = false' in drive
assert 'draw_drive_account_card((Rect){482,80,357,47},d->list_error||d->auth_error,true)' in ui
assert 'drive_profile();' in wizard and 'draw_drive_face(account,' in wizard
# Online Files is a local-only export screen, not a second Drive profile entry.
assert 'draw_drive_account_card' not in (root/'online_export_settings.inc').read_text('utf8')
fixture=r'''
#include <stdint.h>
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <assert.h>
#include "drive_profile_cache.h"
#include "cloud_zone.h"
#ifdef _WIN32
#define strncasecmp _strnicmp
#else
#include <strings.h>
#endif
#include "third_party/cJSON.h"
#define STB_IMAGE_STATIC
#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_JPEG
#define STBI_ONLY_PNG
#define STBI_NO_STDIO
#define STBI_NO_SIMD
#define STBI_NO_THREAD_LOCALS
#define STBI_NO_FAILURE_STRINGS
#define STBI_MAX_DIMENSIONS 1024
#include "third_party/stb_image.h"
#include "drive_profile_decode.inc"
typedef long long OSTime;
typedef int OSThread;
typedef int pthread_t;
typedef struct {unsigned char bytes[32];unsigned i;} mbedtls_sha256_context;
/* Deterministic cache key surrogate for the fixture; production uses SHA-256. */
static void mbedtls_sha256_init(mbedtls_sha256_context *h){memset(h,0,sizeof(*h));}
static int mbedtls_sha256_starts_ret(mbedtls_sha256_context *h,int x){return 0;}
static int mbedtls_sha256_update_ret(mbedtls_sha256_context *h,const unsigned char *p,size_t n){for(size_t i=0;i<n;i++)h->bytes[h->i++%32]^=p[i];return 0;}
static int mbedtls_sha256_finish_ret(mbedtls_sha256_context *h,unsigned char *p){memcpy(p,h->bytes,32);return 0;}
static void mbedtls_sha256_free(mbedtls_sha256_context *h){}
static char access_token[2200]="fake-access",refresh_token[2200],client[180],secret[180],mount_path[192]=".";
static struct{bool linked,pending;}view={true};
enum { DRIVE_DIAG_IDLE,DRIVE_DIAG_RUNNING,DRIVE_DIAG_OK,DRIVE_DIAG_FAILED };
static OSTime token_expires=1000000;
static bool active,setup_auth_ready;
#define CREAM_CONFIG_DIR ""
#define atomic_bool bool
#define atomic_store(x,v) (*(x)=(v))
#define atomic_load(x) (*(x))
#define OS_THREAD_ATTRIB_AFFINITY_ANY 0
#define OSGetCurrentThread() NULL
#define OSSetThreadAffinity(x,y) ((void)0)
#define OSSetThreadPriority(x,y) ((void)0)
#define OSGetThreadPriority(x) 23
#define OSSecondsToTicks(s) (s)
static int pthread_create(pthread_t *t,void *a,void *(*fn)(void *),void *p){return 0;}
static int pthread_join(pthread_t t,void *p){return 0;}
static const char *string(const cJSON *o,const char *key){const cJSON *v=cJSON_GetObjectItemCaseSensitive(o,key);return cJSON_IsString(v)?v->valuestring:"";}
'''
fixture+=ca('img',png(2,1,bytes([0,12,34,56,12,34,56])))
fixture+=ca('highimg',png(192,192,b''.join(bytes([0])+bytes((x*3+y*5)%256 for x in range(192*3)) for y in range(192))))
fixture+=ca('oversized',png(513,1,bytes([0])*1540))
fixture+=section('typedef struct {unsigned char *p;','static int dp_cancel(')
fixture+=r'''
#define DP_ABOUT "google-drive-fixture"
static const char *name="Demo",*owner="001",*link="https://lh3.googleusercontent.com/a/fake";static int gets,photos;
static bool dp_request(const char *u,const char *auth,const char *form,DPBuffer *b){
    assert(form==NULL);
    if(!strcmp(u,DP_ABOUT)){++gets;assert(!strcmp(auth,"fake-access"));
      int n=snprintf((char*)b->p,b->cap,"{\"user\":{\"displayName\":\"%s\",\"permissionId\":\"%s\",\"photoLink\":\"%s\"}}",name,owner,link);
      b->used=(size_t)n;return true;}
    assert(auth==NULL&&dp_photo_url(u));++photos;
    if(strstr(u,"=s192-c"))return dp_receive((char*)highimg,1,sizeof(highimg),b)==sizeof(highimg);
    return dp_receive((char*)img,1,sizeof(img),b)==sizeof(img);
}
static bool dp_access(DPJob *j,DPBuffer*b){return j->access[0]!=0;}
'''
fixture+=src[src.index('static void dp_purge'):]
fixture+=r'''
static bool exists(void){FILE *f=fopen("./cache/drive-avatar-v1.bin","rb");if(!f)return false;fclose(f);return true;}
static bool name_exists(void){FILE *f=fopen("./cache/drive-name-v1.bin","rb");if(!f)return false;fclose(f);return true;}
static void request_at(OSTime t){assert(drive_profile());dp_tick(t);assert(dp_active);dp_work(NULL);dp_tick(t);}
int main(void){
    char longname[225];memset(longname,'n',sizeof(longname));longname[222]=0;
    char cleaned[161];dp_screen_name(cleaned,longname);assert(strlen(cleaned)==160);dp_screen_name(cleaned,"B\nob");assert(!strcmp(cleaned,"Bob"));
    const char *bad[]={"http://lh3.googleusercontent.com/a","https://lh3.googleusercontent.com.evil.test/a","https://lh3.googleusercontent.com@bad.test/a","https://lh3.googleusercontent.com:443/a","https://lh3.googleusercontent.com/","https://127.0.0.1/a","https://lh3.googleusercontent.com/a\\@foo","https://lh3.googleusercontent.com/a#private"};
    for(int i=0;i<8;++i)assert(!dp_photo_url(bad[i]));
    unsigned char imgout[DP_BYTES];unsigned native=123;
    assert(!drive_profile_decode(oversized,sizeof(oversized),imgout,&native)&&native==0);assert(!drive_profile_decode(img,7,imgout,&native));
    assert(drive_profile_decode(img,sizeof(img),imgout,&native)&&native==1); /* no fake source resolution */
    assert(drive_profile_decode(highimg,sizeof(highimg),imgout,&native)&&native==DP_SIDE);
    char high[2049];assert(dp_high_url("https://lh3.googleusercontent.com/a/fake=s64-c",high)&&strstr(high,"=s192-c"));
    assert(!dp_high_url("https://lh3.googleusercontent.com/a/fake?s=64",high));
    assert(!dp_high_url("https://lh3.googleusercontent.com.evil/a/fake=s64-c",high));
    assert(!dp_high_url("https://lh3.googleusercontent.com/a/fake=s256-c",high));
    assert(!dp_high_url("https://lh3.googleusercontent.com/a/fake=s64-secret-token",high));
    DPDate date={0};char h[]="Date: Thu, 24 Dec 2026 15:50:00 GMT\r\n";
    assert(dp_date_header(h,1,strlen(h),&date)==strlen(h)&&date.valid);
    char status[]="HTTP/1.1 200 OK\r\n";dp_date_header(status,1,strlen(status),&date);assert(!date.valid);
    unsigned char buf[9]; DPBuffer bounded={buf,0,8};assert(dp_receive("12345678",1,8,&bounded)==8);assert(dp_receive("x",1,1,&bounded)==0);
    request_at(1);assert(gets==1&&photos==1&&exists()&&name_exists()&&dp_ui.photo&&!strcmp(dp_ui.name,"Demo")&&dp_ui.rgba[0]==12&&dp_ui.rgba[1]==34);
    for(int t=2;t<71;++t){drive_profile();dp_tick(t);}assert(!dp_active&&gets==1);
    memset(&dp_ui,0,sizeof(dp_ui));dp_next=0;request_at(75);assert(gets==2&&photos==1&&dp_ui.photo);
    owner="002";name="New";dp_next=0;request_at(76);assert(photos==2&&!strcmp(dp_ui.name,"New")); /* same URL, new identity */
    dp_next=0;name="";link="https://example.com/a";request_at(77);assert(!dp_ui.photo&&!strcmp(dp_ui.name,"New")&&!exists()&&photos==2);
    dp_next=0;link="";request_at(78);assert(!dp_ui.photo&&!strcmp(dp_ui.name,"New"));
    dp_next=0;link="https://lh3.googleusercontent.com/a/updated";request_at(79);assert(dp_ui.photo&&photos==3);
    dp_next=0;drive_profile();dp_tick(80);assert(dp_active);dp_work(NULL);dp_reset();view.linked=false;
    dp_tick(81);assert(!drive_profile()&&!dp_ui.name[0]&&!dp_ui.photo&&dp_active);
    dp_work(NULL);dp_tick(82);assert(!exists()&&!name_exists()); /* stale worker may never publish a previous account */
    setup_auth_ready=true;dp_next=0;request_at(90);assert(dp_ui.photo&&!exists()&&!name_exists()); /* staged wizard grants are RAM-only */
    dp_reset();setup_auth_ready=false;dp_shutdown();assert(!exists());
    view.linked=true;link="https://lh3.googleusercontent.com/a/real-fixture=s64-c";request_at(100);
    assert(dp_ui.photo&&dp_ui.source_side==DP_SIDE&&dp_picture(&dp_ui,DP_FULL)&&dp_picture(&dp_ui,DP_TILE));
    unsigned count=photos;dp_next=0;request_at(101);assert(photos==count&&dp_ui.source_side==DP_SIDE);
    int before_gets=gets,before_photos=photos;char before_name[161];strcpy(before_name,dp_ui.name);
    assert(drive_diagnostic_state()==DRIVE_DIAG_IDLE);
    view.pending=true;assert(!drive_diagnostic_start());view.pending=false;
    assert(drive_diagnostic_start());assert(!drive_diagnostic_start());
    dp_tick(102);assert(dp_active&&dp_job.diagnostic&&!dp_job.persist);
    dp_work(NULL);dp_tick(102);
    assert(drive_diagnostic_state()==DRIVE_DIAG_OK&&gets==before_gets+1&&photos==before_photos&&!strcmp(dp_ui.name,before_name));
    owner="";assert(drive_diagnostic_start());dp_tick(103);dp_work(NULL);dp_tick(103);
    assert(drive_diagnostic_state()==DRIVE_DIAG_FAILED&&photos==before_photos);
    owner="003";assert(drive_diagnostic_start());dp_tick(104);dp_work(NULL);dp_reset();view.linked=false;dp_tick(104);
    assert(drive_diagnostic_state()==DRIVE_DIAG_IDLE);if(dp_active){dp_work(NULL);dp_tick(105);}dp_shutdown();assert(!exists());
}
'''
with tempfile.TemporaryDirectory() as td:
    d=Path(td);(d/'cache').mkdir();(d/'test.c').write_text(fixture,encoding='utf8')
    cc=['cl','/nologo','/std:c11','/I'+str(root),'test.c',str(root/'third_party/cJSON.c'),'/Fe:test.exe'] if shutil.which('cl') else ['cc','-std=c11','-I'+str(root),'test.c',str(root/'third_party/cJSON.c'),'-lm','-o','test']
    subprocess.run(cc,cwd=d,check=True); subprocess.run([str(d/('test.exe' if os.name=='nt' else 'test'))],cwd=d,check=True)
print('Drive profile: verified account binding, PNG decode, bounded IO, anonymous avatar, no-consent-change, cached reuse, wrong-account miss, fallback & unlink fencing OK.')
