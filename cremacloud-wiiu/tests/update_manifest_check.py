"""Native manifest parser, pinned signatures, exact catalog and durable replay floor.
Uses ephemeral TEST keys and temporary files, not the real SD or any service.
Optional argument: read-only production public feed file, never a private key.
"""
from pathlib import Path
import base64,copy,hashlib,os,shutil,subprocess,sys,tempfile
from manifest_fixture import new_test_key,sign,encode,payload,c_string,c_key,wiiu_release
root=Path(__file__).resolve().parents[1]
s=(root/'update.c').read_text('utf8')
def cut(a,b):
    i=s.index(a);return s[i:s.index(b,i+1)]
assert 'source==CC_FEED_PRIMARY?CC_MANIFEST_URL:CC_MANIFEST_MIRROR_URL' in s and 'update_connection(url,false)' in s and 'api.github.com' not in s
assert 'cc_manifest_open(input.data,input.length,&pinned,&reply.manifest)' in s
assert s.index('manifest_floor_accept(&reply.manifest)')<s.index('reply.ok=true;')<s.index('const cJSON *doc=chosen->manifest.wiiu;')
key,der,key_id=new_test_key()
good_raw=b' \r\n'+encode(payload(7,('9.8.7-fix10','9.8.7-fix2','9.8.7','0.9.7')))+b'\n'
good=sign(key,key_id,good_raw)
def signed(d):return encode(sign(key,key_id,encode(d)))
def signed_raw(raw):return encode(sign(key,key_id,raw))
cases=[]
def add(label,blob,opened=False,valid=False):cases.append((label,blob,int(opened),int(valid)))
add('valid signed exact bytes',encode(good),True,True)
for field,value in [('schema',2),('alg','none'),('alg','PS256'),('keyId','0'*64),('payload',good['payload']+' '),('signature',good['signature'][:-1]),('signature',('A' if good['signature'][0]!='A' else 'B')+good['signature'][1:])]:
    bad=dict(good);bad[field]=value;add('wrong '+field+' '+str(value)[:10],encode(bad))
bad=dict(good);bad['payload']=base64.b64encode(good_raw+b' ').decode();add('changed exact payload',encode(bad))
bad=dict(good);bad['unsigned']='extra';add('extra outer field',encode(bad))
add('duplicate outer field',encode(good)[:-1]+b',"schema":1}')
add('untrusted raw JSON',encode(payload(7)))
add('PSS is not RS256',encode(sign(key,key_id,good_raw,pss=True)))
add('trailing garbage',encode(good)+b'\x00')
raw_padded=good_raw
while len(raw_padded)%3==0:raw_padded+=b' '
bad=sign(key,key_id,raw_padded);abc="ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/"
base=bad['payload'];i=len(base.rstrip('='))-1;bad['payload']=base[:i]+abc[abc.index(base[i])+1]+base[i+1:]
add('noncanonical base64 tail bits',encode(bad))
add('signed malformed UTF8',signed_raw(good_raw.replace(b'Cambios',b'\xc0\x80')))
add('signed escaped NUL',signed_raw(good_raw.replace(b'Cambios',b'\\u0000')))
add('signed duplicate inner key',signed_raw(encode(payload(7))[:-1]+b',"sequence":7}'))
for val in (0,-1,2147483648,1.5,'7'):
    add('invalid sequence '+str(val),signed(dict(payload(7),sequence=val)))
for val in (0,253402300800,1.2,'1798158006'):
    add('invalid epoch '+str(val),signed(dict(payload(7),publishedAt=val)))
bad=payload(7);bad['channels'].pop('windows');add('missing channel',signed(bad))
bad=payload(7);bad['channels']['extra']=[];add('unknown channel',signed(bad))
bad=payload(7);bad['channels']['android']={};add('non-array channel',signed(bad))
bad=payload(7);bad['channels']['wiiu']=[wiiu_release('1.2.'+str(i)) for i in range(31)];add('too many releases',signed(bad))
bad=payload(7);bad['channels']['wiiu']*=2;add('duplicate stable tag',signed(bad),True,False)
for field,val in [('draft',True),('prerelease',True),('tag_name','wiiu-v9.8.7-rc1'),('body',None),('assets',[])]:
    bad=payload(7);bad['channels']['wiiu'][0][field]=val;add('invalid release '+field,signed(bad),True,False)
for field,val in [('size',193*1024*1024),('size',128.5),('digest','sha1:'+'0'*40),('browser_download_url','https://attacker.invalid/unsafe.wuhb'),('name','other.wuhb')]:
    bad=payload(7);bad['channels']['wiiu'][0]['assets'][0][field]=val;add('invalid asset '+field+' '+str(val)[:10],signed(bad),True,False)
bad=payload(7);bad['channels']['wiiu'][0]['assets']*=2;add('duplicate official asset',signed(bad),True,False)
add('duplicate release key',signed_raw(encode(payload(7)).replace(b'"draft":false',b'"draft":false,"draft":false',1)),True,False)
defs=c_key(der,key_id)+'\nstatic const CcManifestKey test_key={cc_update_key_spki,sizeof(cc_update_key_spki),cc_update_key_id};\n'
defs+='static const struct {const char *label,*json;size_t length;bool opened,valid;} cases[]={\n'+''.join('{'+c_string(a)+','+c_string(b)+f',{len(b)},{o},{v}'+'},\n' for a,b,o,v in cases)+'};\n'
defs+='#define EXPECT_HASH "'+hashlib.sha256(good_raw).hexdigest()+'"\n'
code=r"""
#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <sys/stat.h>
#include "update.h"
#include "cream_paths.h"
#include "manifest_test_crypto.h"
#include "update_manifest.h"
#include "update_manifest_checkpoint.h"
#ifdef _WIN32
#include <direct.h>
#define mkdir1(p) _mkdir(p)
#ifndef S_ISREG
#define S_ISREG(m) (((m)&_S_IFMT)==_S_IFREG)
#endif
#else
#include <unistd.h>
#define mkdir1(p) mkdir(p,0700)
#endif
#define cc_update_key_id prod_key_id
#define cc_update_key_spki prod_key_spki
#include "update_manifest_key.h"
#undef cc_update_key_id
#undef cc_update_key_spki
"""+cut('#define UPDATE_REPO','typedef struct { char *data')+cut('static bool parse_version','static void fail(')+defs+r"""
#include "update_manifest_catalog.inc"
static int probe_path(const char *path,struct stat *st){return stat(path,st);}
static bool fail_flush;
static bool flush_file(FILE *f){return !fail_flush&&fflush(f)==0;}
#include "update_manifest_store.inc"
static UpdateCatalog catalog;
static void overwrite(const char *path,const char *text){
    FILE *f=fopen(path,"wb");assert(f);assert(fputs(text,f)>=0);assert(!fclose(f));
}
static void write_floor(const char *path,CcManifestFloor *record){
    FILE *f=fopen(path,"wb");assert(f);assert(cc_manifest_floor_encode(f,cc_update_key_id,record));assert(!fclose(f));
}
static void replay(CcManifest *good){
    assert(mkdir1("sd")==0);assert(mkdir1("sd/wiiu")==0);assert(mkdir1("sd/wiiu/apps")==0);
    assert(mkdir1("sd" CREAM_APP_DIR)==0);assert(mkdir1("sd" CREAM_CONFIG_DIR)==0);
    manifest_floor_load("sd");assert(!manifest_floor_blocked&&manifest_floor_slot==-1);
    assert(manifest_floor_accept(good)==CC_MANIFEST_FLOOR_OK&&manifest_floor.sequence==7&&manifest_floor_slot==0);
    CcManifest altered=*good;altered.sequence=6;
    assert(manifest_floor_accept(&altered)==CC_MANIFEST_FLOOR_STALE);
    altered.sequence=7;altered.fingerprint[0]^=1;
    assert(manifest_floor_accept(&altered)==CC_MANIFEST_FLOOR_STALE);
    assert(manifest_floor_accept(good)==CC_MANIFEST_FLOOR_OK&&manifest_floor_slot==0);
    altered.sequence=8;
    assert(manifest_floor_accept(&altered)==CC_MANIFEST_FLOOR_OK&&manifest_floor_slot==1);
    manifest_floor_load("sd");assert(!manifest_floor_blocked&&manifest_floor.sequence==8&&manifest_floor_slot==1);
    overwrite(manifest_floor_paths[0],"partially written");
    manifest_floor_load("sd");assert(!manifest_floor_blocked&&manifest_floor.sequence==8&&manifest_floor_slot==1);
    altered.sequence=9;fail_flush=true;
    assert(manifest_floor_accept(&altered)==CC_MANIFEST_FLOOR_UNAVAILABLE&&manifest_floor.sequence==8);
    fail_flush=false;
    assert(manifest_floor_accept(&altered)==CC_MANIFEST_FLOOR_OK&&manifest_floor.sequence==9&&manifest_floor_slot==0);
    manifest_floor_load("sd");assert(!manifest_floor_blocked&&manifest_floor.sequence==9);
    CcManifestFloor conflicting=manifest_floor;conflicting.hash[0]^=1;
    write_floor(manifest_floor_paths[1],&conflicting);
    manifest_floor_load("sd");assert(manifest_floor_blocked&&manifest_floor_accept(good)==CC_MANIFEST_FLOOR_UNAVAILABLE);
    overwrite(manifest_floor_paths[0],"broken");overwrite(manifest_floor_paths[1],"also broken");
    manifest_floor_load("sd");assert(manifest_floor_blocked&&manifest_floor_accept(&altered)==CC_MANIFEST_FLOOR_UNAVAILABLE);
}
static void public_feed(const char *file){
    FILE *f=fopen(file,"rb");assert(f);
    char *envelope=malloc(CC_MANIFEST_MAX_ENVELOPE+1u);assert(envelope);
    size_t n=fread(envelope,1,CC_MANIFEST_MAX_ENVELOPE+1u,f);assert(!ferror(f));assert(!fclose(f));
    const CcManifestKey prod={prod_key_spki,sizeof(prod_key_spki),prod_key_id};
    CcManifest m={0};assert(cc_manifest_open(envelope,n,&prod,&m));assert(manifest_wiiu_catalog(m.wiiu));
    assert(read_catalog(m.wiiu,&catalog));
    printf("Production public envelope: sequence %u; %d signed Wii U releases, %u navigable versions.\n",(unsigned)m.sequence,cJSON_GetArraySize(m.wiiu),catalog.count);
    cc_manifest_close(&m);free(envelope);
}
int main(int argc,char **argv){
    CcManifest m={0};
    assert(!cc_manifest_b64_size("Zh==")&&!cc_manifest_b64_size("Zm9=")&&!cc_manifest_b64_size(" Zg="));
    assert(cc_manifest_b64_size("Zg==")==1&&cc_manifest_b64_size("Zm8=")==2&&cc_manifest_b64_size("Zm9v")==3);
    for(unsigned i=0;i<sizeof(cases)/sizeof(cases[0]);i++){
        bool opened=cc_manifest_open(cases[i].json,cases[i].length,&test_key,&m);
        bool valid=opened&&manifest_wiiu_catalog(m.wiiu);
        if(opened!=cases[i].opened||valid!=cases[i].valid){fprintf(stderr,"Unexpected result: %s (%d/%d)\n",cases[i].label,opened,valid);return 1;}
        if(!i){
            char fingerprint[65],notes[256];UpdateOffer offer;
            cc_manifest_hex(m.fingerprint,fingerprint);assert(!strcmp(fingerprint,EXPECT_HASH)&&m.sequence==7);
            assert(read_offer(m.wiiu,&offer,notes,sizeof(notes))==OFFER_AVAILABLE&&!strcmp(offer.version,"9.8.7-fix10"));
            assert(read_catalog(m.wiiu,&catalog)&&catalog.count==5&&catalog_find(&catalog,"9.8.7-fix10")==0&&catalog_find(&catalog,"9.8.7-fix2")==1);
            replay(&m);
        }
        cc_manifest_close(&m);
    }
    if(argc>1)public_feed(argv[1]);
    printf("Manifest %u checks: PKCS#1 signature, exact payload, schema/URL/hash/size, Fix ordering, and two-slot replay floor.\n",(unsigned)(sizeof(cases)/sizeof(cases[0])));
}
"""
with tempfile.TemporaryDirectory() as td:
    p=Path(td);(p/'check.c').write_text(code,'utf8');exe='check.exe' if os.name=='nt' else 'check'
    cmd=['cl','/nologo','/std:c11','/utf-8','/I'+str(root),'/I'+str(root/'tests'),'check.c',str(root/'third_party/cJSON.c'),'/link','bcrypt.lib','crypt32.lib'] if shutil.which('cl') else ['cc','-std=c11','-I',str(root),'-I',str(root/'tests'),'check.c',str(root/'third_party/cJSON.c'),'-lm','-lcrypto','-o',exe]
    subprocess.run(cmd,cwd=p,check=True);subprocess.run([str(p/exe),*(str(Path(a).resolve()) for a in sys.argv[1:])],cwd=p,check=True)
