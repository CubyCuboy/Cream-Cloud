"""Exercise Drive library switch and exact read-only lookup without a linked account."""
from pathlib import Path
import os
import shutil
import subprocess
import tempfile

root=Path(__file__).resolve().parents[1]
src=(root/"drive.c").read_text(encoding="utf-8")
def cut(a,b):
    i=src.index(a);return src[i:src.index(b,i)]
code=r"""
#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <stdatomic.h>
enum { DRIVE_LIB_SAVES, DRIVE_LIB_MEDIA, DRIVE_LIB_ACCOUNTS, DRIVE_LIB_COUNT,
       DRIVE_CLOUD=1,LIST=11,UPLOAD=12,CURLE_WEIRD_SERVER_REPLY=8 };
typedef struct { int kind; const char *id; } cJSON;
static cJSON item, array={1},doc;
static unsigned requests,opens,cloud_library,folder_depth;
static int result,pending_library=-1,pending_page=-1,action;
static bool active,success=true,malformed,pending_cloud_back;
static atomic_bool cancel;
static char reselect_on_up[160],folder_id[160]="cream_root";
static struct { char body[512]; } response;
static struct { unsigned count,selected;char folder[160];bool slot_chooser,upload_prompt; } view;
static bool lookup_cloud_root(void){return true;}
static bool request_json(const char *url,const char *body) {
    assert(!body); assert(strstr(url,"cream_root"));
    assert(strstr(url,"name%3D%27Cuentas%27"));
    assert(strstr(url,"pageSize=1") && strstr(url,"&fields=files(id)"));
    ++requests;return success;
}
static bool safe_id(const char *s){return s && *s && !strchr(s,' ');}
static cJSON *cJSON_Parse(const char *body){(void)body;return &doc;}
static void cJSON_Delete(cJSON *obj){(void)obj;}
static const cJSON *cJSON_GetObjectItemCaseSensitive(const cJSON *obj,const char *key) {
    assert(obj==&doc && !strcmp(key,"files"));return malformed?NULL:&array;
}
static bool cJSON_IsArray(const cJSON *obj){return obj==&array;}
static const cJSON *cJSON_GetArrayItem(const cJSON *obj,int index){assert(!index);return obj && item.id?&item:NULL;}
static const char *string(const cJSON *obj,const char *name) {
    assert(!strcmp(name,"id"));return obj && obj->id?obj->id:"";
}
static void drive_show_page(unsigned page){assert(page==DRIVE_CLOUD);++opens;}
""" + cut("static const char *const library_names[]","static char library_ids") + cut(
    "static bool lookup_cloud_library(char id[160])","static void list_drive(void)") + cut(
    "void drive_library(unsigned library)", "void drive_show_page(unsigned page)") + r"""
int main(void) {
    drive_library(DRIVE_LIB_ACCOUNTS);
    assert(opens==1 && cloud_library==DRIVE_LIB_ACCOUNTS && !folder_depth);
    char id[160]="";
    assert(lookup_cloud_library(id) && !*id && requests==1); /* absent is empty */
    item.id="remote_account_folder";
    assert(lookup_cloud_library(id) && !strcmp(id,item.id) && requests==2);
    assert(lookup_cloud_library(id) && requests==2); /* cached */
    id[0]=0;malformed=true;
    assert(!lookup_cloud_library(id) && !*id && result==CURLE_WEIRD_SERVER_REPLY);
    malformed=false;success=false;
    assert(!lookup_cloud_library(id) && !*id);
    active=true;action=UPLOAD;cloud_library=DRIVE_LIB_SAVES;view.count=3;
    drive_library(DRIVE_LIB_ACCOUNTS);
    assert(pending_library==DRIVE_LIB_ACCOUNTS && pending_page==DRIVE_CLOUD);
    assert(cloud_library==DRIVE_LIB_SAVES && !atomic_load(&cancel) && view.count==3);
    action=LIST;drive_library(DRIVE_LIB_ACCOUNTS);
    assert(!view.count && atomic_load(&cancel));
    /* A slot chooser or its note/name keyboard owns the current workflow. */
    active=false;pending_library=pending_page=-1;view.slot_chooser=true;unsigned before=opens;
    drive_library(DRIVE_LIB_MEDIA);assert(opens==before&&pending_library==-1);
    view.slot_chooser=false;view.upload_prompt=true;
    drive_library(DRIVE_LIB_MEDIA);assert(opens==before&&pending_library==-1);
    view.upload_prompt=false;drive_library(DRIVE_LIB_MEDIA);assert(opens==before+1);
    return 0;
}
"""
with tempfile.TemporaryDirectory() as directory:
    tmp=Path(directory)
    (tmp/"check.c").write_text(code,encoding="utf8")
    name="check.exe" if os.name=="nt" else "check"
    cmd=["cl","/nologo","/std:c11","/experimental:c11atomics","check.c"] if shutil.which("cl") else ["cc","-std=c11","check.c","-o",name]
    subprocess.run(cmd,cwd=tmp,check=True)
    subprocess.run([str(tmp/name)],cwd=tmp,check=True)
print("Cuentas canonical Drive path, read-only empty/malformed handling and queued library switching passed.")
