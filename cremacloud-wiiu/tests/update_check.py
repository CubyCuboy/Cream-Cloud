"""Exercise the Wii U updater's real GitHub selection, filesystem and SHA flow on a host."""
from pathlib import Path
import hashlib
import json
import re
import os
import shutil
import subprocess
import tempfile
from locale_fixture import spanish_c

root=Path(__file__).resolve().parents[1]
src=(root/"update.c").read_text(encoding="utf8")
def cut(a,b):
    i=src.index(a);return src[i:src.index(b,i)]
assert 'CURLOPT_SSL_VERIFYPEER,1L' in src and 'CURLOPT_SSL_VERIFYHOST,2L' in src
assert 'CURLOPT_CAINFO_BLOB,&trust' in src and 'CURLOPT_REDIR_PROTOCOLS_STR,"https"' in src
assert "unlink(final); /* Only the file reserved by this attempt. */" in src
payload=b"WUHB"+bytes(range(124))
digest=hashlib.sha256(payload).hexdigest()
def release(version,**changes):
    name=f"Cream-Cloud-WiiU-{version}.wuhb"
    return dict(draft=False,prerelease=False,tag_name=f"wiiu-v{version}",body="Cambios\nDos\tTres",
        assets=[dict(name=name,browser_download_url=f"https://github.com/CubyCuboy/Cream-Cloud/releases/download/wiiu-v{version}/{name}",size=len(payload),digest=f"sha256:{digest}")]) | changes

def quote_json(obj):return json.dumps(json.dumps(obj,ensure_ascii=True,separators=(",",":")))
current=re.search(r'#define CREAM_UPDATE_VERSION "([^"]+)"',(root/"update.h").read_text("utf8")).group(1)
base,_,revision=current.partition("-fix")
major,minor,patch=map(int,base.split("."))
future=lambda offset:f"{major}.{minor+offset}.0"
next_fix=max(2,int(revision or 0)+1)
fix_a=f"{base}-fix{next_fix}"
fix_b=f"{base}-fix{max(next_fix+1,10)}"
older="0.0.1"
latest=release(future(1))
wrong_url=release(future(3))
wrong_url["assets"][0]["browser_download_url"]=wrong_url["assets"][0]["browser_download_url"].replace("/CubyCuboy/","/Other/")
bad_digest=release(future(2))
bad_digest["assets"][0]["digest"]="sha1:"+digest
huge=release(future(4))
huge["assets"][0]["size"]=900_000_000
common=r"""
#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <errno.h>
#include <fcntl.h>
#include <stdatomic.h>
#include "update.h"
#include "update_manifest_limits.h"
#include "display_bytes.h"
#include "third_party/cJSON.h"
#if defined(_WIN32)
#include <windows.h>
#include <bcrypt.h>
#include <io.h>
#define open _open
#define close _close
#define write _write
#define unlink _unlink
#define O_NOFOLLOW 0
typedef struct {BCRYPT_ALG_HANDLE alg;BCRYPT_HASH_HANDLE hash;} mbedtls_sha256_context;
static void mbedtls_sha256_init(mbedtls_sha256_context *c){memset(c,0,sizeof(*c));}
static int mbedtls_sha256_starts_ret(mbedtls_sha256_context *c,int mode){
    return (int)BCryptOpenAlgorithmProvider(&c->alg,BCRYPT_SHA256_ALGORITHM,NULL,0) ||
        (int)BCryptCreateHash(c->alg,&c->hash,NULL,0,NULL,0,0);
}
static int mbedtls_sha256_update_ret(mbedtls_sha256_context *c,unsigned char *data,size_t size){
    return (int)BCryptHashData(c->hash,data,(ULONG)size,0);
}
static int mbedtls_sha256_finish_ret(mbedtls_sha256_context *c,unsigned char *out){
    return (int)BCryptFinishHash(c->hash,out,32,0);
}
static void mbedtls_sha256_free(mbedtls_sha256_context *c){
    if(c->hash)BCryptDestroyHash(c->hash);
    if(c->alg)BCryptCloseAlgorithmProvider(c->alg,0);
}
#else
#include <unistd.h>
#include <openssl/evp.h>
typedef EVP_MD_CTX *mbedtls_sha256_context;
static void mbedtls_sha256_init(mbedtls_sha256_context *c){*c=EVP_MD_CTX_new();}
static int mbedtls_sha256_starts_ret(mbedtls_sha256_context *c,int mode){return !*c || EVP_DigestInit_ex(*c,EVP_sha256(),NULL)!=1;}
static int mbedtls_sha256_update_ret(mbedtls_sha256_context *c,unsigned char *bytes,size_t n){return EVP_DigestUpdate(*c,bytes,n)!=1;}
static int mbedtls_sha256_finish_ret(mbedtls_sha256_context *c,unsigned char *out){
    unsigned n;return EVP_DigestFinal_ex(*c,out,&n)!=1 || n!=32;
}
static void mbedtls_sha256_free(mbedtls_sha256_context *c){EVP_MD_CTX_free(*c);}
#endif
static atomic_bool canceled;
"""
decl=cut("#define UPDATE_REPO","typedef struct { char *data")
funcs=cut("static bool parse_version","static void fail(")+cut("static bool select_catalog(","static size_t update_header_cb(")+cut("static int exclusive_file","static size_t download_cb")+cut("static bool verify_asset",'#include "update_recovery_archive.inc"')
selection_globals=r"""
static UpdateCatalog release_catalog;
static UpdateView view;
static UpdateOffer offer;
static CcUpdateSession boot_session;
static bool active,recovery_ready,background_download,ready_screen,ready_prompt,ready_probe_job,apply_authorized,install_job;
static atomic_bool committing,finished;
static char running_app[64]="sd/fake.wuhb",mount_path[16]="sd";
static unsigned launches,loader_calls;
static bool launch(bool installing){assert(installing);++launches;return true;}
static bool loader_destination(void){++loader_calls;return false;}
"""
archive_fixture=r"""
#include "update_transaction.h"
#include "cream_paths.h"
#ifdef _WIN32
#include <direct.h>
#define mkdir(p,m) _mkdir(p)
#define fdopen _fdopen
struct dirent {char d_name[MAX_PATH];};
typedef struct {HANDLE h;WIN32_FIND_DATAA d;bool first;struct dirent item;} DIR;
static DIR *opendir(const char *p){char pat[768];snprintf(pat,sizeof(pat),"%s/*",p);DIR *d=calloc(1,sizeof(DIR));assert(d);
    d->h=FindFirstFileA(pat,&d->d);if(d->h==INVALID_HANDLE_VALUE){free(d);return NULL;}d->first=true;return d;}
static struct dirent *readdir(DIR *d){if(d->first)d->first=false;else if(!FindNextFileA(d->h,&d->d))return NULL;
    snprintf(d->item.d_name,sizeof(d->item.d_name),"%s",d->d.cFileName);return &d->item;}
static int closedir(DIR *d){int ok=FindClose(d->h);free(d);return ok?0:-1;}
#define S_ISDIR(m) (((m)&_S_IFMT)==_S_IFDIR)
#define S_ISREG(m) (((m)&_S_IFMT)==_S_IFREG)
#else
#include <dirent.h>
#endif
static char migration_sibling[448],migration_target[352];
static int probe_path(const char *p,struct stat *st){return stat(p,st);}
static bool apply_file(const char *p){struct stat st;return !probe_path(p,&st)&&S_ISREG(st.st_mode);}
static bool apply_absent(const char *p){struct stat st;return probe_path(p,&st)!=0&&errno==ENOENT;}
static bool flush_file(FILE *f){return fflush(f)==0;}
static bool apply_verify(const char *p,void *expected){if(!apply_file(p))return false;FILE *f=fopen(p,"rb");if(!f)return false;
    bool ok=verify_asset(f,NULL,(UpdateOffer*)expected);fclose(f);return ok;}
#include "update_recovery_archive.inc"
static char staged_app[768],recovery_candidate[768];
static const char *fail_unlink;
static int retention_unlink(const char *p){if(fail_unlink&&strstr(p,fail_unlink)){errno=EACCES;return -1;}return unlink(p);}
#undef unlink
#define unlink retention_unlink
#include "update_retention.inc"
#undef unlink
static void test_payload(const char *p,const unsigned char *bytes,size_t n){FILE *f=fopen(p,"wb");assert(f&&fwrite(bytes,1,n,f)==n);assert(!fclose(f));}
static void archive_checks(const unsigned char *payload,const UpdateOffer *identity){
    #define OLD "sd/" CC_UPDATE_LEGACY_DIR "/"
    #define NEW "sd/" CC_UPDATE_ARCHIVE_DIR "/"
    mkdir("sd",0777);mkdir("sd/wiiu",0777);mkdir("sd/wiiu/apps",0777);mkdir("sd/" CC_UPDATE_LEGACY_DIR,0777);
    mkdir("sd/wiiu/apps/active",0777);
    char dir[352];assert(recovery_directory(dir));
    test_payload(OLD "Previous-1.wuhb",payload,128);assert(recovery_write_receipt(OLD "Previous-1.wuhb.meta",identity));
    test_payload(OLD "Previous-2.wuhb",payload,128); /* Catalog only, no receipt */
    test_payload(OLD "Previous-3.wuhb",(unsigned char*)"unknown",7);
    assert(recovery_write_receipt(OLD "Previous-3.wuhb.meta",identity)); /* forged/stale digest */
    test_payload(OLD "Previous-4.wuhb",payload,128);assert(recovery_write_receipt(OLD "Previous-4.wuhb.meta",identity));
    test_payload(NEW "Previous-4.bak",(unsigned char*)"collision",9);
    test_payload(OLD "Previous-5.wuhb",payload,128);assert(recovery_write_receipt(OLD "Previous-5.wuhb.meta",identity));
    test_payload(NEW "Previous-5.bak",payload,128); /* redundant but verified */
    test_payload(NEW "Previous-6.bak",payload,128);assert(recovery_write_receipt(OLD "Previous-6.wuhb.meta",identity)); /* interrupted */
    test_payload(OLD "manual.wuhb",payload,128);
    test_payload("sd/wiiu/apps/active/CreamCloud-Recovery-7.wuhb",payload,128);assert(recovery_write_receipt("sd/wiiu/apps/active/CreamCloud-Recovery-7.wuhb.meta",identity));
    test_payload("sd/wiiu/apps/active/Cream_Cloud.wuhb",payload,128);
    /* Without proven healthy boot journal, same-folder recovery is deliberately untouched. */
    UpdateOffer recorded;assert(recovery_receipt(OLD "Previous-1.wuhb.meta",&recorded));
    assert(apply_verify(OLD "Previous-1.wuhb",&recorded));
    migrate_archive(CC_UPDATE_LEGACY_DIR "/Previous-1.wuhb",CC_UPDATE_ARCHIVE_DIR "/Previous-1.bak",NULL);
    assert(apply_absent(OLD "Previous-1.wuhb")&&apply_verify(NEW "Previous-1.bak",(void*)identity));
    migrate_recovery(NULL);
    assert(apply_absent(OLD "Previous-1.wuhb")&&apply_verify(NEW "Previous-1.bak",(void*)identity));
    assert(apply_file(NEW "Previous-1.bak.meta")&&apply_file(OLD "Previous-2.wuhb"));
    assert(apply_file(OLD "Previous-3.wuhb")&&apply_absent(NEW "Previous-3.bak"));
    assert(apply_file(OLD "Previous-4.wuhb")&&!apply_verify(NEW "Previous-4.bak",(void*)identity));
    assert(apply_absent(OLD "Previous-5.wuhb")&&apply_verify(NEW "Previous-5.bak",(void*)identity));
    assert(apply_file(NEW "Previous-6.bak.meta")&&apply_absent(OLD "Previous-6.wuhb.meta"));
    assert(apply_file(OLD "manual.wuhb")&&apply_file("sd/wiiu/apps/active/CreamCloud-Recovery-7.wuhb"));
    snprintf(migration_target,sizeof(migration_target),"wiiu/apps/active/Cream_Cloud.wuhb");
    snprintf(migration_sibling,sizeof(migration_sibling),"wiiu/apps/active/CreamCloud-Recovery-7.wuhb");
    atomic_store(&canceled,true);migrate_recovery(&release_catalog);assert(apply_file(OLD "Previous-2.wuhb"));
    atomic_store(&canceled,false);migrate_recovery(&release_catalog);
    assert(apply_absent(OLD "Previous-2.wuhb")&&apply_verify(NEW "Previous-2.bak",(void*)identity));
    assert(apply_file(NEW "Previous-2.bak.meta")&&apply_file("sd/wiiu/apps/active/Cream_Cloud.wuhb"));
    assert(apply_absent("sd/wiiu/apps/active/CreamCloud-Recovery-7.wuhb")&&apply_verify(NEW "Previous-7.bak",(void*)identity));
    /* Directly attempting to migrate any manual bundle cannot affect it. */
    migrate_archive("wiiu/apps/active/Cream_Cloud.wuhb",CC_UPDATE_ARCHIVE_DIR "/Previous-8.bak",&release_catalog);
    assert(apply_file("sd/wiiu/apps/active/Cream_Cloud.wuhb")&&apply_absent(NEW "Previous-8.bak"));

}
#define RREL CC_UPDATE_ARCHIVE_DIR "/"
#define RROOT "retain-sd/" RREL
static UpdateCatalog retained_catalog;
static void retention_pair(const char *name,const char *v,const unsigned char *payload,const UpdateOffer *base,bool published){
    UpdateOffer id=*base;Version parsed;snprintf(id.version,sizeof(id.version),"%s",v);
    assert(parse_version(v,&parsed));
    char path[160],meta[165];snprintf(path,sizeof(path),"%s/%s%s",mount_path,RREL,name);
    snprintf(meta,sizeof(meta),"%s.meta",path);
    test_payload(path,payload,(size_t)base->bytes);assert(recovery_write_receipt(meta,&id));
    if(published&&catalog_find(&retained_catalog,v)==retained_catalog.count){
        /* Same exact asset validator as the real HTTPS metadata path. */
        char hash[65],json[1024],name[96];UpdateOffer verified;
        for(unsigned i=0;i<32;i++)snprintf(hash+2*i,3,"%02x",id.sha[i]);
        snprintf(name,sizeof(name),"Cream-Cloud-WiiU-%s.wuhb",v);
        snprintf(json,sizeof(json),"{\"tag_name\":\"wiiu-v%s\",\"draft\":false,\"prerelease\":false,\"assets\":[{\"name\":\"%s\",\"browser_download_url\":\"" UPDATE_ASSETS "wiiu-v%s/%s\",\"size\":%llu,\"digest\":\"sha256:%s\"}]}",v,name,v,name,(unsigned long long)id.bytes,hash);
        cJSON *release=cJSON_Parse(json);assert(release&&release_asset(release,&verified));cJSON_Delete(release);
        catalog_insert(&retained_catalog,parsed,&verified,"");
    }
}
static void retention_checks(const unsigned char *payload,const UpdateOffer *base){
    snprintf(mount_path,sizeof(mount_path),"retain-sd");mkdir(mount_path,0777);
    char folder[352];assert(recovery_directory(folder));
    /* The just-created rollback is authoritative even when its release was
     * the installed synthetic catalog entry. The older journal is protected. */
    retention_pair("Previous-1.bak","0.8.0",payload,base,false); /* anchor outside catalog */
    retention_pair("Previous-2.bak","0.7.0",payload,base,true); /* old boot journal */
    retention_pair("Previous-3.bak","0.9.9-fix2",payload,base,true);
    retention_pair("Previous-8.bak","0.9.9-fix2",payload,base,true); /* exact duplicate */
    retention_pair("Previous-4.bak","0.9.8",payload,base,true);
    retention_pair("Previous-5.bak","0.6.0",payload,base,true);
    retention_pair("Previous-6.bak","0.5.0",payload,base,false); /* not downloadable */
    retention_pair("Previous-7.bak","0.4.0",payload,base,true);
    test_payload(RROOT "Previous-7.bak",(const unsigned char*)"bad",3); /* invalid bytes/valid receipt */
    test_payload(RROOT "Previous-9.bak",payload,(size_t)base->bytes); /* no receipt */
    test_payload(RROOT "manual.wuhb",payload,(size_t)base->bytes);
    mkdir(RROOT "Previous-a.bak",0777); /* directory, never recursive */
    test_payload(RROOT "Previous-a.bak/keep",payload,(size_t)base->bytes);
    test_payload(RROOT "Previous-b.bak.meta",(const unsigned char*)"orphan",6);
    /* No anchor, bad anchor, cancellation: no action at all. */
    retain_recovery(&retained_catalog,RREL "Previous-f.bak",NULL,"0.10.0");
    retain_recovery(&retained_catalog,RREL "Previous-7.bak",NULL,"0.10.0");
    atomic_store(&canceled,true);retain_recovery(&retained_catalog,RREL "Previous-1.bak",RREL "Previous-2.bak","0.10.0");
    atomic_store(&canceled,false);
    assert(apply_file(RROOT "Previous-4.bak")&&apply_file(RROOT "Previous-5.bak")&&apply_file(RROOT "Previous-8.bak"));
    fail_unlink="Previous-5.bak";
    retain_recovery(&retained_catalog,RREL "Previous-1.bak",RREL "Previous-2.bak","0.10.0");
    assert(apply_file(RROOT "Previous-1.bak")&&apply_file(RROOT "Previous-2.bak")&&apply_file(RROOT "Previous-3.bak"));
    assert(apply_absent(RROOT "Previous-8.bak")&&apply_absent(RROOT "Previous-8.bak.meta"));
    assert(apply_absent(RROOT "Previous-4.bak")&&apply_absent(RROOT "Previous-4.bak.meta"));
    assert(apply_file(RROOT "Previous-5.bak")&&apply_file(RROOT "Previous-5.bak.meta"));
    fail_unlink=NULL;
    retain_recovery(&retained_catalog,RREL "Previous-1.bak",RREL "Previous-2.bak","0.10.0");
    assert(apply_absent(RROOT "Previous-5.bak")&&apply_absent(RROOT "Previous-5.bak.meta"));
    assert(apply_file(RROOT "Previous-6.bak")&&apply_file(RROOT "Previous-6.bak.meta"));
    assert(apply_file(RROOT "Previous-7.bak")&&apply_file(RROOT "Previous-7.bak.meta"));
    assert(apply_file(RROOT "Previous-9.bak")&&apply_file(RROOT "manual.wuhb"));
    assert(apply_file(RROOT "Previous-a.bak/keep")&&apply_file(RROOT "Previous-b.bak.meta"));
    /* Only while the exact staged rollback is active, retain it too. A newer
     * duplicate is safe to evict, but its release is still browsable. */
    retention_pair("Previous-c.bak","0.3.0",payload,base,true);
    snprintf(staged_app,sizeof(staged_app),"%s",RROOT "Previous-c.bak");
    retain_recovery(&retained_catalog,RREL "Previous-1.bak",RREL "Previous-2.bak","0.10.0");
    assert(apply_file(staged_app)&&apply_absent(RROOT "Previous-3.bak"));
    assert(retention_downloadable(&retained_catalog,&catalog_at(&retained_catalog,catalog_find(&retained_catalog,"0.9.9-fix2"))->asset));
    staged_app[0]=0;
    /* A replaced release digest cannot prove downloading the archived bytes. */
    retention_pair("Previous-d.bak","0.2.0",payload,base,true);
    unsigned changed=catalog_find(&retained_catalog,"0.2.0");
    retained_catalog.item[retained_catalog.order[changed]].asset.sha[0]^=0xff;
    retain_recovery(&retained_catalog,RREL "Previous-1.bak",RREL "Previous-2.bak","0.10.0");
    assert(apply_file(RROOT "Previous-d.bak")&&apply_file(RROOT "Previous-d.bak.meta"));
    /* Incomplete bounded directory inventory: no partial deletion plan. */
    for(unsigned i=0;i<CC_RECOVERY_SCAN_MAX+1;i++){
        char name[32];snprintf(name,sizeof(name),"Previous-%x.bak",0x100+i);
        retention_pair(name,"0.9.9-fix2",payload,base,true);
    }
    retain_recovery(&retained_catalog,RREL "Previous-1.bak",NULL,"0.10.0");
    retain_recovery(&retained_catalog,NULL,NULL,"0.10.0");
    for(unsigned i=0;i<CC_RECOVERY_SCAN_MAX+1;i++){
        char path[128];snprintf(path,sizeof(path),RROOT "Previous-%x.bak",0x100+i);assert(apply_file(path));
    }
    snprintf(mount_path,sizeof(mount_path),"sd");
}
#define NJROOT "retain-nj/" RREL
static void retention_manual_no_journal(const unsigned char *payload,const UpdateOffer *base){
    retained_catalog.count=0;
    snprintf(mount_path,sizeof(mount_path),"retain-nj");mkdir(mount_path,0777);
    char folder[352];assert(recovery_directory(folder));
    retention_pair("Previous-1.bak","0.9.9-fix9",payload,base,true); /* selected staged package */
    retention_pair("Previous-2.bak","0.9.9-fix3",payload,base,true); /* deterministic newest anchor */
    retention_pair("Previous-5.bak","0.9.9-fix3",payload,base,true); /* duplicate */
    retention_pair("Previous-3.bak","0.9.8",payload,base,true);
    retention_pair("Previous-4.bak","0.9.6",payload,base,true);
    retention_pair("Previous-6.bak","0.9.4",payload,base,true);
    retention_pair("Previous-7.bak","0.8.1",payload,base,false); /* not downloadable */
    retention_pair("Previous-8.bak","0.8.0",payload,base,true);
    test_payload(NJROOT "Previous-8.bak",(const unsigned char*)"bad",3);
    test_payload(NJROOT "Previous-9.bak",payload,(size_t)base->bytes);
    snprintf(staged_app,sizeof(staged_app),"%s",NJROOT "Previous-1.bak");
    /* The no-journal route never adopts stale/unavailable or corrupt files. */
    UpdateCatalog unavailable={0};
    retain_recovery(&unavailable,NULL,NULL,"0.10.0");
    assert(apply_file(NJROOT "Previous-4.bak")&&apply_file(NJROOT "Previous-5.bak"));
    retain_recovery(&retained_catalog,NULL,NULL,"0.10.0");
    assert(apply_file(NJROOT "Previous-1.bak")&&apply_file(NJROOT "Previous-2.bak")&&apply_file(NJROOT "Previous-3.bak"));
    assert(apply_absent(NJROOT "Previous-4.bak")&&apply_absent(NJROOT "Previous-4.bak.meta"));
    assert(apply_absent(NJROOT "Previous-5.bak")&&apply_absent(NJROOT "Previous-6.bak"));
    assert(apply_file(NJROOT "Previous-7.bak")&&apply_file(NJROOT "Previous-8.bak")&&apply_file(NJROOT "Previous-9.bak"));
    /* No boot marker or trial journal was invented for the FTP installation. */
    assert(apply_absent("retain-nj" CREAM_CONFIG_DIR "/update-trial.txt"));
    assert(apply_absent("retain-nj" CREAM_CONFIG_DIR "/update-boot-ok.txt"));
    staged_app[0]=0;snprintf(mount_path,sizeof(mount_path),"sd");
}
"""
selection=cut("bool update_notice_select(","bool update_metadata_active(")+cut("bool update_select_previous(","bool update_set_automatic(")+cut("bool update_release_step(","bool update_recovery_available(")
checks=r"""
static OfferResult fixture_offer(const char *json,UpdateOffer *out,char notes[2048]){
    cJSON *doc=cJSON_Parse(json);
    OfferResult status=read_offer(doc,out,notes,2048);
    cJSON_Delete(doc);return status;
}
int main(void){
    char notes[2048];
    UpdateOffer parsed={0},update;
    Version plain,first_fix,fix,next,invalid;
    assert(parse_version(CREAM_UPDATE_VERSION,&invalid));
    assert(parse_version("0.9.8",&plain)&&parse_version("0.9.8-fix1",&first_fix)&&parse_version("0.9.8-fix2",&fix)&&parse_version("0.9.9",&next));
    assert(compare_version(first_fix,plain)>0&&compare_version(fix,first_fix)>0);
    assert(compare_version(plain,fix)<0&&compare_version(fix,next)<0);
    assert(!parse_version("0.9.8-fix0",&invalid)&&!parse_version("0.9.8-fix01",&invalid)&&!parse_version("0.9.8-beta",&invalid));
    assert(!parse_version("0.9.8-fix2/../bad",&invalid)&&!parse_version("12345678.12345678.12345678-fix999",&invalid));
    assert(fixture_offer(FIX_RELEASES,&parsed,notes)==OFFER_AVAILABLE&&!strcmp(parsed.version,FIX_B));
    bounded_notes(notes,2048,"# CreamCloud\n## Android\nmobile only\n## Wii U\nNetwork fix\n### Gallery\nSmooth scroll\n### Windows\ninstaller");
    assert(!strcmp(notes,"Network fix\n### Gallery\nSmooth scroll"));
    bounded_notes(notes,2048,"## PC\nPC only\n## Android\nAndroid only");assert(notes[0]==0);
    char tiny[4];bounded_notes(tiny,sizeof(tiny),"ab\xc3\xa9Z");assert(!strcmp(tiny,"ab"));
    assert(fixture_offer(DEFAULT_RELEASES,&parsed,notes)==OFFER_AVAILABLE);
    assert(!strcmp(parsed.version,LATEST) && parsed.bytes==128);
    assert(!strcmp(notes,"Cambios\nDos Tres"));
    update=parsed;
    assert(fixture_offer(CURRENT_RELEASES,&parsed,notes)==OFFER_CURRENT);
    cJSON *list=cJSON_Parse("[{\"tag_name\":\"wiiu-v" CREAM_UPDATE_VERSION "\",\"draft\":false,\"prerelease\":false,\"body\":\"Installed notes\"},{\"tag_name\":\"wiiu-v9.9.9\",\"draft\":false,\"prerelease\":false,\"body\":\"Other notes\"}]");
    assert(read_installed_notes(list,notes,sizeof(notes))&&!strcmp(notes,"Installed notes"));
    cJSON_Delete(list);
    assert(fixture_offer(BAD_DIGEST,&parsed,notes)==OFFER_BAD);
    assert(fixture_offer(WRONG_URL,&parsed,notes)==OFFER_BAD);
    assert(fixture_offer(HUGE,&parsed,notes)==OFFER_BAD);
    assert(fixture_offer(NO_PUBLISHED,&parsed,notes)==OFFER_BAD);
    list=cJSON_Parse(CATALOG_RELEASES);
    assert(read_catalog(list,&release_catalog)&&release_catalog.count==4);
    assert(!strcmp(catalog_at(&release_catalog,0)->asset.version,FIX_B));
    assert(!strcmp(catalog_at(&release_catalog,1)->asset.version,FIX_A));
    assert(!strcmp(catalog_at(&release_catalog,2)->asset.version,CREAM_UPDATE_VERSION));
    assert(!strcmp(catalog_at(&release_catalog,3)->asset.version,OLDER));
    assert(catalog_find(&release_catalog,"0.0.2")==release_catalog.count); /* Duplicate tag excluded. */
    assert(catalog_find(&release_catalog,BAD_VERSION)==release_catalog.count);
    assert(update_notice_select(FIX_A)&&!strcmp(view.version,FIX_A)&&!strcmp(view.notes,"Fix A notes")&&!launches);
    assert(!update_notice_select(BAD_VERSION)&&!strcmp(view.version,FIX_A));
    assert(update_select_previous()&&view.downgrade&&!strcmp(view.version,OLDER)&&!launches);
    assert(!update_install()&&!launches);
    assert(update_notice_select(FIX_B)&&view.phase==UPDATE_AVAILABLE&&!view.downgrade);
    assert(!strcmp(view.notes,"Fix B notes")&&!strcmp(offer.version,FIX_B));
    assert(!update_install_older()&&launches==0);
    boot_session.offer_pending=true;
    assert(update_release_step(1)&&!boot_session.offer_pending&&!boot_session.visible_version[0]);
    assert(!strcmp(view.notes,"Fix A notes")&&!strcmp(offer.version,FIX_A));
    assert(!strcmp(view.filename,offer.name)&&view.expected_bytes==128);
    assert(strcmp(catalog_at(&release_catalog,0)->asset.url,offer.url));
    assert(catalog_at(&release_catalog,0)->asset.sha[0]!=offer.sha[0]);
    assert(update_release_step(1)&&view.phase==UPDATE_CURRENT&&!view.downgrade&&!offer.bytes&&!update_install());
    assert(update_release_step(1)&&view.downgrade&&view.phase==UPDATE_AVAILABLE);
    assert(!strcmp(view.notes,"Older exact notes")&&!strcmp(view.version,OLDER)&&!update_release_step(1));
    assert(!update_install()&&launches==0);
    offer.sha[0]^=1;assert(!update_install_older());offer.sha[0]^=1; /* no stale/hybrid asset */
    assert(update_install_older()&&launches==1&&!loader_calls);
    active=true;assert(!update_release_step(-1)&&!update_install_older());active=false;
    view.phase=UPDATE_VERIFYING;assert(!update_release_step(-1));
    cJSON_Delete(list);
    list=cJSON_Parse(CURRENT_RELEASES);assert(read_catalog(list,&release_catalog));
    assert(select_catalog(&view,&offer,&release_catalog,catalog_find(&release_catalog,CREAM_UPDATE_VERSION)));
    assert(view.phase==UPDATE_CURRENT&&view.release_count>1&&update_release_step(1)&&view.downgrade);
    cJSON_Delete(list);
    unsigned char payload[]={ PAYLOAD };
    FILE *f=fopen("test.part","w+b");assert(f);
    assert(fwrite(payload,1,128,f)==128 && fflush(f)==0);
    assert(verify_asset(f,NULL,&update));
    update.sha[0]^=1;assert(!verify_asset(f,NULL,&update));update.sha[0]^=1;
    --update.bytes;assert(!verify_asset(f,NULL,&update));++update.bytes;
    atomic_store(&canceled,true);assert(!verify_asset(f,NULL,&update));atomic_store(&canceled,false);
    assert(fseek(f,0,SEEK_SET)==0 && fputc('X',f)=='X' && fflush(f)==0);
    assert(!verify_asset(f,NULL,&update));fclose(f);
    int fd=exclusive_file("already.wuhb");assert(fd>=0 && write(fd,"previous",8)==8);close(fd);
    assert(exclusive_file("already.wuhb")==-1 && errno==EEXIST);
    f=fopen("already.wuhb","rb");char keep[9]={0};
    assert(f && fread(keep,1,8,f)==8 && !strcmp(keep,"previous"));fclose(f);
    archive_checks(payload,&update);
    retention_checks(payload,&update);
    retention_manual_no_journal(payload,&update);
    return 0;
}
"""
defines={
    "DEFAULT_RELEASES":quote_json([latest,release(f"{major}.{minor}.{patch+99}"),release(future(10),prerelease=True),release(future(9),draft=True),
                                  release("7.0.0",tag_name="v7.0.0"),release("6.0.0",tag_name="wiiu-v06.0.0")]),
    "FIX_RELEASES":quote_json([release(fix_a),release(current),release(fix_b),release(base),release(future(8),prerelease=True)]),
    "CURRENT_RELEASES":quote_json([release(current),release(older)]),
    "FIX_A":json.dumps(fix_a),"FIX_B":json.dumps(fix_b),"LATEST":json.dumps(latest["tag_name"][6:]),"OLDER":json.dumps(older),
    "BAD_VERSION":json.dumps(bad_digest["tag_name"][6:]),
    "BAD_DIGEST":quote_json([bad_digest,latest]), "WRONG_URL":quote_json([wrong_url,latest]),
    "HUGE":quote_json([huge]),"NO_PUBLISHED":quote_json([release(future(5),assets=[])]),
    "PAYLOAD":",".join(map(str,payload))
}
fix_a_doc=release(fix_a,body="Fix A notes")
fix_a_doc["assets"][0]["digest"]="sha256:"+("ff" if digest[:2]!="ff" else "00")+digest[2:]
defines["CATALOG_RELEASES"]=quote_json([release(older,body="Older exact notes"),release(fix_b,body="Fix B notes"),
    release("0.0.2"),fix_a_doc,bad_digest,release(current),release("0.0.2"),release(future(11),prerelease=True)])
with tempfile.TemporaryDirectory() as d:
    tmp=Path(d)
    code=common+decl+funcs+selection_globals+archive_fixture+selection+"\n".join(f"#define {k} {val}\n" for k,val in defines.items())+checks
    (tmp/"check.c").write_text(spanish_c(code),encoding="utf8")
    if shutil.which("cl"):
        name="check.exe"
        cmd=["cl","/nologo","/std:c11","/utf-8","/experimental:c11atomics",f"/I{root}","check.c",
             str(root/"third_party/cJSON.c"),"/link","bcrypt.lib"]
    else:
        name="check"
        cmd=["cc","-std=c11","-D_POSIX_C_SOURCE=200809L",f"-I{root}","check.c",str(root/"third_party/cJSON.c"),"-lcrypto","-o",name]
    subprocess.run(cmd,cwd=tmp,check=True)
    subprocess.run([str(tmp/name)],cwd=tmp,check=True)
print("Updater: ordered independently selectable fixes, exact tag/notes/SHA, explicit downgrade gate, stable secure origin, exclusive destination, verified hidden archive migration, collisions and bounded rollback retention passed.")
