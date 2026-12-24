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
static bool saves_cloud_avatar_for_preview(uint32_t id,CloudMiiRaster *out,const uint8_t *low){
    if(!saves_cloud_avatar(id,out))return false;
    return cloud_mii_source_matches(out->rgba,out->side,out->side,out,low);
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
# Exercise the same candidate chooser that receives ACT and SD portrait bytes.
# Stub only the platform decode operation; all above/below-size, matching and
# cache decisions use production logic. No console filesystem is involved.
saves=(root/"saves.c").read_text(encoding="utf8")
import re
cap=re.search(r"static uint8_t image_data\[([0-9 *]+)\]",saves).group(1)
source+="static uint8_t image_data["+cap+"];\n"
source+=r"""
static uint8_t mii_pixels[256*256*4];static unsigned mock_w,mock_h;
static bool decode_account_raster(int bytes,unsigned *w,unsigned *h){
    if(bytes!=(int)(mock_w*mock_h*4+18))return false;
    *w=mock_w;*h=mock_h;return true;
}
"""+saves[saves.index("static void cloud_avatar_source("):saves.index("bool saves_cloud_avatar_for_preview(")]
source+=r'''
static void test_original_sources(void){
    CloudMiiRaster out={0};unsigned best=0;
    uint8_t expected[CLOUD_MII_BYTES],other[CLOUD_MII_BYTES];
    mock_w=256;mock_h=256;
    for(unsigned i=0;i<sizeof(mii_pixels);++i)mii_pixels[i]=i%4==3?255:(uint8_t)(i/4+i/1024);
    // A full 256-square RGBA TGA exceeds the old 256 KiB limit by 18 bytes.
    assert(sizeof(image_data)>=mock_w*mock_h*4+18);
    cloud_avatar_source(mock_w*mock_h*4+18,&out,&best,NULL);
    assert(best==65536&&out.side==96);
    mock_w=63;mock_h=94;
    // Independent fixture: 63 and 94 give exactly 2 and 3 source pixels
    // per step in the Android/PC edge-aligned 32px thumbnail.
    for(unsigned y=0;y<32;++y)for(unsigned x=0;x<32;++x)
        memcpy(expected+4*(32*y+x),mii_pixels+4*(3*y*mock_w+2*x),4);
    memcpy(other,expected,sizeof(other));other[0]^=127;
    best=0;out.side=0;cloud_avatar_source(mock_w*mock_h*4+18,&out,&best,other);
    assert(!best&&!out.side);
    cloud_avatar_source(mock_w*mock_h*4+18,&out,&best,expected);
    assert(best==63*94&&out.side==94);
    // A larger rendition of the same profile that does not match must not
    // replace a previous verified portrait.
    mock_w=mock_h=128;
    cloud_avatar_source(mock_w*mock_h*4+18,&out,&best,expected);
    assert(best==63*94&&out.side==94);
}
int main(void){
    test_original_sources();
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
    assert(cloud_mii_high_read(hi,"80000001",legacy,&high)&&high.side>=64&&high.side<96);
    CloudMii expected={0},actual={0};
    cloud_mii_prepare(&expected,source_image.rgba,96);
    read_cloud_mii_record("folder",&actual);
    assert(actual.valid&&actual.source_side==96&&!memcmp(expected.inspect,actual.inspect,sizeof(actual.inspect)));
    // A valid but smaller v2 remote preview must not hide a matching original.
    full_record[0]=0;read_cloud_mii_record("folder",&actual);
    assert(actual.source_side==96&&!memcmp(expected.inspect,actual.inspect,sizeof(actual.inspect)));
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
    assert(actual.inspect[3]==0&&actual.inspect[(22*76+22)*4+3]==255);
    source_image.rgba[0]^=255;source_image.rgba[8]^=255;source_image.rgba[16]^=255;
    // Feed an authentic historical Wii U v1: for a 96px source it copied
    // every third texel instead of averaging nine. Exercise the Drive reader.
    v1=cJSON_Parse(record);details=cJSON_GetObjectItemCaseSensitive(v1,"details");
    uint8_t old[CLOUD_MII_BYTES];char enc[CLOUD_MII_BASE64+1],sig[65];
    for(unsigned y=0;y<32;++y)for(unsigned x=0;x<32;++x)
        memcpy(old+4*(32*y+x),source_image.rgba+4*(3*y*96+3*x),4);
    cloud_mii_base64(old,enc);cloud_mii_hash(old,sizeof(old),sig);
    cJSON_ReplaceItemInObjectCaseSensitive(details,"miiAvatarData",cJSON_CreateString(enc));
    cJSON_ReplaceItemInObjectCaseSensitive(details,"miiAvatarSha256",cJSON_CreateString(sig));
    char *v1old=cJSON_PrintUnformatted(v1);strcpy(record,v1old);cJSON_free(v1old);cJSON_Delete(v1);
    read_cloud_mii_record("folder",&actual);assert(actual.valid&&actual.source_side==96);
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
