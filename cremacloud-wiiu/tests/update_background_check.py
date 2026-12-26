"""Exercise exact persistent ready receipt, signature/sequence and actual
WUHB-byte authentication; no network, real SD, console or production key."""
from pathlib import Path
import os,re,shutil,subprocess,tempfile
from manifest_fixture import new_test_key,sign,encode,payload,c_string,c_key
root=Path(__file__).resolve().parents[1]
s=(root/'update.c').read_text('utf8')
def cut(a,b):
    i=s.index(a);return s[i:s.index(b,i+1)]
ver=re.search(r'#define CREAM_UPDATE_VERSION "([^"]+)"',(root/'update.h').read_text())[1]
key,der,key_id=new_test_key()
raw=encode(sign(key,key_id,encode(payload(3,("9.8.7",ver)))))
other=encode(sign(key,key_id,encode(payload(2,("9.8.7",ver)))))
bad=sign(key,key_id,encode(payload(3,("9.8.7",ver))))
bad['signature']=('A' if bad['signature'][0]!='A' else 'B')+bad['signature'][1:]
defs=c_key(der,key_id)+'#define VALID '+c_string(raw)+'\n#define OLD '+c_string(other)+'\n#define BAD '+c_string(encode(bad))+'\n'
assert 'if(!apply_authorized||view.phase!=UPDATE_READY||!staged_app[0]||!running_app[0]' in s
main=(root/'main.c').read_text('utf8')
assert main.index('if(!update_authorize_apply())return false;')<main.index('update_exit_requested=true;')
assert 'if(update_exit_requested) {' in main and 'update_apply_on_exit()' in main
code=r'''
#include <assert.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include <errno.h>
#include <sys/stat.h>
#include "update.h"
#include "update_ready_record.h"
#include "manifest_test_crypto.h"
#include "update_manifest_checkpoint.h"
#include "localization.h"
#include "display_bytes.h"
#ifdef _WIN32
#include <direct.h>
#define mkdir_one(p) _mkdir(p)
#ifndef S_ISREG
#define S_ISREG(x) (((x)&_S_IFMT)==_S_IFREG)
#endif
#else
#include <unistd.h>
#define mkdir_one(p) mkdir(p,0700)
#endif
'''+defs+cut('#define UPDATE_REPO','typedef struct { FILE *file;')+cut('static bool parse_version','static void fail(')+r'''
#include "update_manifest_catalog.inc"
static bool active,canceled,recovery_ready,background_download,ready_screen,ready_prompt,ready_probe_job,apply_authorized,install_job,committing,finished;
static char mount_path[256]="sd",running_app[352]="sd/wiiu/apps/Cream_Cloud/Cream_Cloud.wuhb",staged_app[448],
 ready_paths[2][448]={"sd/ready-0.cfg","sd/ready-1.cfg"};
static Metadata signed_catalog;
static UpdateView view,worker_view;
static UpdateOffer worker_offer,recovery_current;
static UpdateCatalog worker_catalog;
static char worker_installed_notes[16384];
static CcManifestFloor manifest_floor;
static bool checkpoint_blocked;
static int (*unmount_bundle)(void)=(int(*)(void))1;
#define atomic_load(p) (*(p))
static int probe_path(const char *p,struct stat *st){return stat(p,st);}
static bool flush_file(FILE *f){return fflush(f)==0;}
const char *cc_text(CcTextId id){(void)id;return "fixture";}
static CcManifestFloorResult manifest_floor_accept(const CcManifest *m){
    if(checkpoint_blocked)return CC_MANIFEST_FLOOR_UNAVAILABLE;
    CcManifestFloorResult r=cc_manifest_floor_check(&manifest_floor,m);
    if(r==CC_MANIFEST_FLOOR_ADVANCE){manifest_floor.sequence=m->sequence;memcpy(manifest_floor.hash,m->fingerprint,32);return CC_MANIFEST_FLOOR_OK;}
    return r;
}
static bool apply_verify(const char *path,void *arg){
    const UpdateOffer *o=arg;unsigned char data[129],digest[32];FILE *f=fopen(path,"rb");if(!f)return false;
    size_t n=fread(data,1,sizeof(data),f);fclose(f);
    return n==o->bytes&&n>=4&&!memcmp(data,"WUHB",4)&&mbedtls_sha256_ret(data,n,digest,0)==0&&!memcmp(digest,o->sha,32);
}
'''+cut('static bool select_catalog(','static size_t update_header_cb(')+cut('static bool update_paths(','static int exclusive_file(')+cut('static bool ready_read_slot(','static void install_release(')+cut('bool update_background_active(void)','bool update_recovery_available(void)')+r'''
static void bytes(const char *p,bool valid){
    FILE *f=fopen(p,"wb");assert(f);assert(fwrite("WUHB",1,4,f)==4);
    for(unsigned i=0;i<124;i++)fputc(valid?i:i^1,f);
    assert(!fclose(f));
}
static void envelope(const char *raw){
    free(signed_catalog.data);signed_catalog.length=strlen(raw);signed_catalog.data=malloc(signed_catalog.length);
    assert(signed_catalog.data);memcpy(signed_catalog.data,raw,signed_catalog.length);
}
static void reset_worker(void){worker_view=(UpdateView){0};worker_offer=(UpdateOffer){0};worker_catalog.count=0;}
static void direct(const char *raw,const char *base,const char *target,const char *version,uint32_t gen){
    CcReadyRecord r={.generation=gen,.envelope=(char*)raw,.length=strlen(raw)};
    snprintf(r.base,sizeof(r.base),"%s",base);snprintf(r.target,sizeof(r.target),"%s",target);snprintf(r.version,sizeof(r.version),"%s",version);
    FILE *f=fopen(ready_paths[1],"wb");assert(f&&cc_ready_write(f,&r)&&!fclose(f));
}
int main(void){
    assert(!mkdir_one("sd")&&!mkdir_one("sd/wiiu")&&!mkdir_one("sd/wiiu/apps")&&!mkdir_one("sd/wiiu/apps/Cream_Cloud"));
    bytes(running_app,true);
    const char *stage="sd/wiiu/apps/Cream_Cloud/.CreamCloud-update-9.8.7.ready";
    bytes(stage,true);
    envelope(VALID);strcpy(worker_offer.version,"9.8.7");worker_view.downgrade=false;
    assert(ready_save_verified());
    CcReadyRecord receipt={0};assert(ready_latest(&receipt)==0&&receipt.generation==1&&receipt.length==strlen(VALID));cc_ready_free(&receipt);
    reset_worker();ready_resume();assert(worker_view.phase==UPDATE_READY&&worker_view.ready_persisted&&!strcmp(staged_app,stage)&&manifest_floor.sequence==3);
    assert(!apply_authorized);
    view=worker_view;background_download=true;ready_prompt=true;
    assert(update_ready_available()&&!update_ready_fence()&&!update_take_ready_prompt(false)&&update_take_ready_prompt(true)&&!update_take_ready_prompt(true));
    update_open_ready();assert(update_ready_fence());assert(update_park_ready()&&!update_ready_fence()&&!apply_authorized);
    active=true;assert(!update_authorize_apply());active=false;assert(update_authorize_apply()&&!update_park_ready());apply_authorized=false;
    /* Latest receipt signed incorrectly, altered SD file or wrong loader/base:
       never mark READY or implicitly authorize. No fallback to an older file. */
    direct(BAD,CREAM_UPDATE_VERSION,"wiiu/apps/Cream_Cloud/Cream_Cloud.wuhb","9.8.7",2);reset_worker();ready_resume();assert(worker_view.phase!=UPDATE_READY&&!apply_authorized);
    direct(OLD,CREAM_UPDATE_VERSION,"wiiu/apps/Cream_Cloud/Cream_Cloud.wuhb","9.8.7",3);reset_worker();ready_resume();assert(worker_view.phase!=UPDATE_READY&&manifest_floor.sequence==3);
    direct(VALID,"0.0.1","wiiu/apps/Cream_Cloud/Cream_Cloud.wuhb","9.8.7",4);reset_worker();ready_resume();assert(worker_view.phase!=UPDATE_READY);
    direct(VALID,CREAM_UPDATE_VERSION,"wiiu/apps/other/Cream_Cloud.wuhb","9.8.7",5);reset_worker();ready_resume();assert(worker_view.phase!=UPDATE_READY);
    direct(VALID,CREAM_UPDATE_VERSION,"wiiu/apps/Cream_Cloud/Cream_Cloud.wuhb","9.8.7",6);
    bytes(stage,false);reset_worker();ready_resume();assert(worker_view.phase!=UPDATE_READY);
    bytes(stage,true);checkpoint_blocked=true;reset_worker();ready_resume();assert(worker_view.phase!=UPDATE_READY);
    checkpoint_blocked=false;canceled=true;reset_worker();ready_resume();assert(worker_view.phase!=UPDATE_READY);canceled=false;
    reset_worker();ready_resume();assert(worker_view.phase==UPDATE_READY&&worker_view.ready_persisted);
    /* A torn second slot preserves first valid receipt. */
    FILE *f=fopen(ready_paths[1],"wb");assert(f);fputs("CCREADY1 999 999\n",f);fclose(f);
    reset_worker();ready_resume();assert(worker_view.phase==UPDATE_READY);
    free(signed_catalog.data);
    puts("Ready receipt: exact signed fresh identity + shared replay floor + loader path + WUHB bytes, torn slot, failed checkpoint, cancel and explicit apply authorization passed.");
}
'''
with tempfile.TemporaryDirectory() as td:
 p=Path(td);(p/'check.c').write_text(code,'utf8');exe='check.exe' if os.name=='nt' else 'check'
 cmd=['cl','/nologo','/std:c11','/utf-8','/I'+str(root),'/I'+str(root/'tests'),'check.c',str(root/'third_party/cJSON.c'),'/link','bcrypt.lib','crypt32.lib'] if shutil.which('cl') else ['cc','-std=c11','-I',str(root),'-I',str(root/'tests'),'check.c',str(root/'third_party/cJSON.c'),'-lm','-lcrypto','-o',exe]
 subprocess.run(cmd,cwd=p,check=True);subprocess.run([str(p/exe)],cwd=p,check=True)
