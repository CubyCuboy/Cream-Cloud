"""Exercise the Wii U updater's real GitHub selection, filesystem and SHA flow on a host."""
from pathlib import Path
import hashlib
import json
import os
import shutil
import subprocess
import tempfile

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
latest=release("0.10.0")
wrong_url=release("0.12.0")
wrong_url["assets"][0]["browser_download_url"]="https://github.com/Other/Cream-Cloud/releases/download/wiiu-v0.12.0/Cream-Cloud-WiiU-0.12.0.wuhb"
bad_digest=release("0.11.0")
bad_digest["assets"][0]["digest"]="sha1:"+digest
huge=release("0.13.0")
huge["assets"][0]["size"]=900_000_000
common=r"""
#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <errno.h>
#include <fcntl.h>
#include <stdatomic.h>
#include "update.h"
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
funcs=cut("static bool parse_version","static void fail(")+cut("static int exclusive_file","static size_t download_cb")+cut("static bool verify_asset","static void install_release")
checks=r"""
static OfferResult offer(const char *json,UpdateOffer *out,char notes[2048]){
    cJSON *doc=cJSON_Parse(json);
    OfferResult status=read_offer(doc,out,notes,2048);
    cJSON_Delete(doc);return status;
}
int main(void){
    char notes[2048];
    UpdateOffer parsed={0},update;
    Version plain,fix,next,invalid;
    assert(parse_version("0.9.8",&plain)&&parse_version("0.9.8-fix2",&fix)&&parse_version("0.9.9",&next));
    assert(compare_version(plain,fix)<0&&compare_version(fix,next)<0);
    assert(!parse_version("0.9.8-fix0",&invalid)&&!parse_version("0.9.8-fix01",&invalid)&&!parse_version("0.9.8-beta",&invalid));
    assert(!parse_version("0.9.8-fix2/../bad",&invalid)&&!parse_version("12345678.12345678.12345678-fix999",&invalid));
    assert(offer(FIX_RELEASES,&parsed,notes)==OFFER_AVAILABLE&&!strcmp(parsed.version,"0.9.8-fix4"));
    bounded_notes(notes,2048,"# CreamCloud\n## Android\nmobile only\n## Wii U\nNetwork fix\n### Gallery\nSmooth scroll\n### Windows\ninstaller");
    assert(!strcmp(notes,"Network fix\n### Gallery\nSmooth scroll"));
    bounded_notes(notes,2048,"## PC\nPC only\n## Android\nAndroid only");assert(notes[0]==0);
    char tiny[4];bounded_notes(tiny,sizeof(tiny),"ab\xc3\xa9Z");assert(!strcmp(tiny,"ab"));
    assert(offer(DEFAULT_RELEASES,&parsed,notes)==OFFER_AVAILABLE);
    assert(!strcmp(parsed.version,"0.10.0") && parsed.bytes==128);
    assert(!strcmp(notes,"Cambios\nDos Tres"));
    update=parsed;
    assert(offer(CURRENT_RELEASES,&parsed,notes)==OFFER_CURRENT);
    cJSON *list=cJSON_Parse("[{\"tag_name\":\"wiiu-v" CREAM_UPDATE_VERSION "\",\"draft\":false,\"prerelease\":false,\"body\":\"Installed notes\"},{\"tag_name\":\"wiiu-v9.9.9\",\"draft\":false,\"prerelease\":false,\"body\":\"Other notes\"}]");
    assert(read_installed_notes(list,notes,sizeof(notes))&&!strcmp(notes,"Installed notes"));
    cJSON_Delete(list);
    assert(offer(BAD_DIGEST,&parsed,notes)==OFFER_BAD);
    assert(offer(WRONG_URL,&parsed,notes)==OFFER_BAD);
    assert(offer(HUGE,&parsed,notes)==OFFER_BAD);
    assert(offer(NO_PUBLISHED,&parsed,notes)==OFFER_BAD);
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
    return 0;
}
"""
defines={
    "DEFAULT_RELEASES":quote_json([latest,release("0.9.99"),release("9.0.0",prerelease=True),release("8.0.0",draft=True),
                                  release("7.0.0",tag_name="v7.0.0"),release("6.0.0",tag_name="wiiu-v06.0.0")]),
    "FIX_RELEASES":quote_json([release("0.9.8-fix4"),release("0.9.8-fix3"),release("0.9.8-fix2"),release("0.9.8"),release("0.9.8-fix99",prerelease=True)]),
    "CURRENT_RELEASES":quote_json([release("0.9.8-fix3"),release("0.9.8-fix2"),release("0.9.8"),release("0.9.0"),release("0.7.0")]),
    "BAD_DIGEST":quote_json([bad_digest,latest]), "WRONG_URL":quote_json([wrong_url,latest]),
    "HUGE":quote_json([huge]),"NO_PUBLISHED":quote_json([release("0.15.0",assets=[])]),
    "PAYLOAD":",".join(map(str,payload))
}
with tempfile.TemporaryDirectory() as d:
    tmp=Path(d)
    code=common+decl+funcs+"\n".join(f"#define {k} {val}\n" for k,val in defines.items())+checks
    (tmp/"check.c").write_text(code,encoding="utf8")
    if shutil.which("cl"):
        name="check.exe"
        cmd=["cl","/nologo","/std:c11","/experimental:c11atomics",f"/I{root}","check.c",
             str(root/"third_party/cJSON.c"),"/link","bcrypt.lib"]
    else:
        name="check"
        cmd=["cc","-std=c11",f"-I{root}","check.c",str(root/"third_party/cJSON.c"),"-lcrypto","-o",name]
    subprocess.run(cmd,cwd=tmp,check=True)
    subprocess.run([str(tmp/name)],cwd=tmp,check=True)
print("Updater: stable version/asset, secure origin, SHA-256, size, WUHB magic and exclusive destination passed.")
