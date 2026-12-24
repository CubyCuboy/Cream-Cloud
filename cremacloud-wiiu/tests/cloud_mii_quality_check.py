"""Native production record read/write with synthetic portraits & real zlib.
No cloud services, account files or user credentials are used."""
from pathlib import Path
import os,shutil,subprocess,tempfile

root=Path(__file__).resolve().parents[1]
drive=(root/"drive.c").read_text(encoding="utf8")
source=r'''
#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include "cloud_mii.h"
#include "cJSON.h"
#ifdef _WIN32
#include <windows.h>
#include <direct.h>
#define mkdir(path,mode) _mkdir(path)
typedef unsigned long uLong;
typedef uLong uLongf;
#define Z_OK 0
#define Z_BEST_COMPRESSION 9
static int (__cdecl *compress2)(uint8_t*,uLongf*,const uint8_t*,uLong,int);
static int (__cdecl *uncompress2)(uint8_t*,uLongf*,const uint8_t*,uLong*);
#else
#include <zlib.h>
#include <sys/stat.h>
#endif
#define DRIVE_META_NAME ".creamcloud-meta-v1.txt"
#define DRIVE_AVATAR_NAME ".creamcloud-avatar-v3.json"
#define CREAM_TEMP_DIR "/stage"
#define CURLE_OUT_OF_MEMORY 1
#define CURLE_WRITE_ERROR 2
#define CURLE_ABORTED_BY_CALLBACK 3
typedef int CURLcode;
static CURLcode result;
static long http=200;
static bool cancel;
#define atomic_load(a) (*(a))
static unsigned creates,patches,mode;
static const char *mount_path=".";
static struct {char body[65536];size_t size;} response;
static char record[8192],description[CLOUD_MII_DESC_LIMIT+1],full_record[CLOUD_MII_FULL_LIMIT+1];static unsigned full_creates;
static struct { bool account,all_accounts;size_t count,game_count;struct{uint32_t id;} profiles[1]; } console_upload;
static CloudMiiRaster source_image;
static bool saves_cloud_avatar(uint32_t id,CloudMiiRaster *raster){
    assert(id==0x80000001);*raster=source_image;return true;
}
static const char *string(const cJSON *doc,const char *key){
    const cJSON *f=cJSON_GetObjectItemCaseSensitive(doc,key);
    return cJSON_IsString(f)?f->valuestring:"";
}
static bool safe_id(const char *id){return *id&&strspn(id,"ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789_-")==strlen(id);}
static bool ok(void){return result==0&&http==200;}
static void upload_blob(const char *path,const char *display,const char *parent,const char *id,const char *mime){
    assert(!id&&!strcmp(mime,"text/plain"));bool full=!strcmp(display,DRIVE_AVATAR_NAME);
    assert(full||!strcmp(display,DRIVE_META_NAME));if(full)++full_creates;else{++creates;full_record[0]=0;}
    FILE *f=fopen(path,"rb");assert(f);char *dest=full?full_record:record;size_t max=full?sizeof(full_record):sizeof(record);
    size_t n=fread(dest,1,max-1,f);assert(!ferror(f)&&feof(f));fclose(f);
    dest[n]=0;result=0;http=200;strcpy(response.body,full?"{\"id\":\"avatar\"}":"{\"id\":\"marker\"}");
}
static bool request_method(const char *url,const char *data,const char *method){
    assert(strstr(url,"/marker?fields=id")&&!strcmp(method,"PATCH"));++patches;
    cJSON *doc=cJSON_Parse(data);const char *desc=string(doc,"description");
    assert(*desc&&strlen(desc)<=CLOUD_MII_DESC_LIMIT);
    if(mode==1){cJSON_Delete(doc);result=2;http=400;return false;} // reject extension
    strcpy(description,desc);cJSON_Delete(doc);result=0;http=200;return true;
}
static bool request_json(const char *url,const char *unused){
    result=0;http=200;
    if(strstr(url,"?q=")){
        bool full=strstr(url,DRIVE_AVATAR_NAME)!=NULL;
        cJSON *doc=cJSON_CreateObject(),*files=cJSON_AddArrayToObject(doc,"files");
        unsigned count=full?(*full_record?1:0):(mode==3?2u:1u);
        for(unsigned i=0;i<count;++i){
            cJSON *entry=cJSON_CreateObject();cJSON_AddItemToArray(files,entry);
            cJSON_AddStringToObject(entry,"id",full?"avatar":"marker");cJSON_AddStringToObject(entry,"name",full?DRIVE_AVATAR_NAME:DRIVE_META_NAME);
            cJSON_AddStringToObject(entry,"mimeType","text/plain");
            char n[32];snprintf(n,sizeof(n),"%u",(unsigned)strlen(full?full_record:record));cJSON_AddStringToObject(entry,"size",n);
            if(description[0]&&!full)cJSON_AddStringToObject(entry,"description",description);
        }
        char *list=cJSON_PrintUnformatted(doc);assert(strlen(list)<sizeof(response.body));strcpy(response.body,list);
        cJSON_free(list);cJSON_Delete(doc);
    }else if(strstr(url,"/avatar?alt=media"))strcpy(response.body,full_record);
    else{assert(strstr(url,"/marker?alt=media"));strcpy(response.body,record);}
    response.size=strlen(response.body);return true;
}
/* Deterministic synthetic digest for testing data binding only. The shipped
 * cloud_mii_hash is the existing mbedtls SHA-256, exercised on the target. */
static bool cloud_mii_hash(const uint8_t *rgba,size_t bytes,char hex[65]){
    uint32_t h=2166136261u;for(size_t i=0;i<bytes;++i)h=(h^rgba[i])*16777619u;
    for(unsigned i=0;i<8;++i)snprintf(hex+i*8,9,"%08x",(unsigned)(h^i));
    return true;
}
'''
start=drive.index("static bool cloud_record_text_valid(")
hash_start=drive.index("static bool cloud_mii_hash(",start)
high_start=drive.index("static bool cloud_mii_high_read(",hash_start)
origin=drive.index("static void restore_origin_from_record(",high_start)
write=drive.index("static bool write_folder_metadata(",origin)
end=drive.index("\nstatic bool ensure_folder(",write)
source+=drive[start:hash_start]+drive[high_start:origin]+drive[write:end]
source+=r'''
int main(void){
#ifdef _WIN32
    HMODULE z=LoadLibraryA(getenv("CREAM_ZLIB_HOST_DLL"));
    assert(z);compress2=(void*)GetProcAddress(z,"compress2");uncompress2=(void*)GetProcAddress(z,"uncompress2");
    assert(compress2&&uncompress2);
#endif
    console_upload.account=true;console_upload.count=1;console_upload.profiles[0].id=0x80000001;
    // High entropy raster forces optional description (64..96 real samples).
    source_image.side=96;uint32_t rng=1;
    for(unsigned i=0;i<96*96*4;++i){
        rng=rng*1664525u+1013904223u;
        source_image.rgba[i]=i%4==3?255:(uint8_t)(rng>>24);
    }
    assert(write_folder_metadata("parent","account","Wii U","2026-12-23T22:10:00Z","","50",NULL));
    assert(creates==1&&full_creates==1&&patches==1&&description[0]&&strlen(record)<=8192&&ok());
    cJSON *v1=cJSON_Parse(record);
    cJSON *details=cJSON_GetObjectItemCaseSensitive(v1,"details");
    assert(!strcmp(string(details,"miiAvatarFormat"),CLOUD_MII_FORMAT));
    uint8_t low[CLOUD_MII_BYTES];assert(cloud_mii_decode(string(details,"miiAvatarData"),low));
    const char *legacy=string(details,"miiAvatarSha256");
    cJSON *hi=cJSON_Parse(description);CloudMiiRaster high;
    assert(cloud_mii_high_read(hi,"80000001",legacy,&high)&&high.side>=64&&high.side<=96);
    CloudMii expected={0},actual={0};
    cloud_mii_prepare(&expected,source_image.rgba,96);
    read_cloud_mii_record("folder",&actual);
    assert(actual.valid&&actual.source_side==96&&!memcmp(expected.inspect,actual.inspect,sizeof(actual.inspect)));
    cJSON_ReplaceItemInObjectCaseSensitive(hi,"profile",cJSON_CreateString("80000002"));
    assert(!cloud_mii_high_read(hi,"80000001",legacy,&high));
    cJSON_ReplaceItemInObjectCaseSensitive(hi,"profile",cJSON_CreateString("80000001"));
    cJSON_ReplaceItemInObjectCaseSensitive(hi,"sha256",cJSON_CreateString("bad"));
    assert(!cloud_mii_high_read(hi,"80000001",legacy,&high));
    char *invalid=cJSON_PrintUnformatted(hi);strcpy(description,invalid);cJSON_free(invalid);cJSON_Delete(hi);cJSON_Delete(v1);
    // An old or failed marker still has a genuine local source when its exact digest matches.
    full_record[0]=0;read_cloud_mii_record("folder",&actual);assert(actual.valid&&actual.source_side==96);
    source_image.rgba[0]^=255;source_image.rgba[8]^=255;source_image.rgba[16]^=255;
    cloud_mii_prepare(&expected,low,32);
    read_cloud_mii_record("folder",&actual);assert(actual.valid&&actual.source_side==32&&!memcmp(expected.inspect,actual.inspect,sizeof(actual.inspect)));
    source_image.rgba[0]^=255;source_image.rgba[8]^=255;source_image.rgba[16]^=255;
    // A remote refusal of optional metadata preserves v1 and never creates twice.
    description[0]=0;mode=1;
    assert(write_folder_metadata("parent","account","Wii U","date","","50",NULL));
    assert(creates==2&&full_creates==2&&patches==2&&!description[0]&&ok());
    read_cloud_mii_record("folder",&actual);assert(actual.valid&&actual.source_side==96);
    // Compressible portrait fits the optional field inside the legacy limit.
    mode=0;for(unsigned y=0;y<96;++y)for(unsigned x=0;x<96;++x){
        uint8_t tone=(x/8+y/8)%2?100:200;uint8_t *p=source_image.rgba+(y*96+x)*4;
        p[0]=tone;p[1]=tone;p[2]=tone;p[3]=255;
    }
    assert(write_folder_metadata("parent","account","Wii U","date","","50",NULL));
    assert(creates==3&&patches==2&&strstr(record,"\"miiAvatarHigh\"")&&strlen(record)<=8192);
    read_cloud_mii_record("folder",&actual);assert(actual.valid);
    cloud_mii_prepare(&expected,source_image.rgba,96);
    assert(!memcmp(expected.inspect,actual.inspect,sizeof(actual.inspect)));
    // Duplicate marker and all-account bundle with no portrait.
    mode=3;read_cloud_mii_record("folder",&actual);assert(!actual.valid);
    mode=0;console_upload.all_accounts=true;console_upload.count=2;console_upload.game_count=1;
    assert(write_folder_metadata("parent","account","Wii U","date","","50",NULL));
    read_cloud_mii_record("folder",&actual);assert(!actual.valid&&actual.all_with_saves&&!description[0]);
    console_upload.game_count=0;
    assert(write_folder_metadata("parent","account","Wii U","date","","50",NULL));
    read_cloud_mii_record("folder",&actual);assert(!actual.valid&&!actual.all_with_saves);
    return 0;
}
'''
with tempfile.TemporaryDirectory() as tmp:
    tmp=Path(tmp);(tmp/"check.c").write_text(source,encoding="utf8")
    for n in ("cJSON.c","cJSON.h"):shutil.copyfile(root/"third_party"/n,tmp/n)
    env=os.environ.copy()
    if shutil.which("cl"):
        if "CREAM_ZLIB_HOST_DLL" not in env:
            paths=[Path(os.environ.get("ProgramFiles","C:/Program Files"))/"obs-studio/bin/64bit/zlib.dll",
                   Path(os.environ.get("ProgramFiles","C:/Program Files"))/"Git/mingw64/bin/zlib1.dll"]
            env["CREAM_ZLIB_HOST_DLL"]=str(next(p for p in paths if p.is_file()))
        cmd=["cl","/nologo","/std:c11","/I"+str(root),"check.c","cJSON.c"]
    else:cmd=["cc","-std=c11","-I"+str(root),"check.c","cJSON.c","-lz","-o","check"]
    subprocess.run(cmd,cwd=tmp,check=True)
    subprocess.run([str(tmp/("check.exe" if os.name=="nt" else "check"))],cwd=tmp,env=env,check=True)
print("Native real-zlib portrait: v1 fallback, optional in-record/description, integrity, refusal, and account bundle passed.")
