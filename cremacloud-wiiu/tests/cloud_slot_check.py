"""Actual scoped Drive slot discovery/publication with synthetic transport; no Drive data or network."""
from pathlib import Path
from locale_fixture import spanish_c
import os,shutil,subprocess,tempfile
root=Path(__file__).resolve().parents[1]
d=(root/'drive.c').read_text('utf8')
a=d.index('static bool set_folder_status(');b=d.index('\ntypedef struct {',a)
fixture=r"""
#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include "cloud_slot_policy.h"
#include "account_export_choice.h"
#include "backup.h"
#define CREAM_CONFIG_DIR ""
enum{ARCHIVE_PROFILES=128,CURLE_OK=0,CURLE_BAD_FUNCTION_ARGUMENT=43,CURLE_WEIRD_SERVER_REPLY=8,CURLE_OUT_OF_MEMORY=27,CURLE_REMOTE_FILE_EXISTS=73,CURLE_ABORTED_BY_CALLBACK=42};
typedef struct{uint64_t title_id;bool usb;char game[256];} SaveExport;
typedef struct{uint32_t id;char name[256];} ArchiveProfile;
typedef struct{SaveExport game;ArchiveProfile profiles[ARCHIVE_PROFILES];SaveExport *games;size_t count,game_count;bool account,all_accounts;AccountOnlineChoice account_online;const char *network;} ConsoleUpload;
static ConsoleUpload console_upload;
static bool slot_active,slot_replacing,slot_result_more,slot_prepare_published;
static char slot_scope[65],slot_library_id[160],slot_publish_parent[160],folder_id[160]="root",mount_path[10]=".";
static CloudSlotTarget slot_target,slot_result[CC_SLOT_LIMIT];static size_t slot_result_count;
static char prepare_error[125],upload_slot_note[241]="optional note";
static int result;static long http=200;static uint64_t total_bytes=19;
static struct{char body[65536];}response;
static unsigned calls,patches,markers;static bool stale,wrong_parent,partial,duplicate;
static const char *version="7";static cJSON *published;
static uint64_t OSGetTime(void){return 500;}static uint64_t OSGetSystemTime(void){return 200;}static unsigned OSGetTick(void){return 123;}
static int mbedtls_sha256_ret(const unsigned char *data,size_t n,unsigned char out[32],int is224){(void)data;(void)n;(void)is224;memset(out,17,32);return 0;}
static bool cloud_mii_hash(const uint8_t *data,size_t n,char out[65]){uint32_t h=2166136261u;for(size_t i=0;i<n;i++)h=(h^data[i])*16777619u;for(unsigned j=0;j<8;j++)snprintf(out+j*8,3+6,"%08x",h^j);return true;}
static bool ok(void){return !result&&http==200;}static bool drive_running(void){return true;}
static bool lookup_cloud_root(void){return true;}
static const char *string(const cJSON *o,const char*k){return cc_slot_str(o,k);}
static cJSON *make_file(const char *id,const char *name,const char *parent,const char *v,bool legacy){
 cJSON *o=cJSON_CreateObject();cJSON_AddStringToObject(o,"id",id);cJSON_AddStringToObject(o,"name",name);
 cJSON_AddStringToObject(o,"mimeType","application/vnd.google-apps.folder");cJSON_AddFalseToObject(o,"trashed");
 cJSON_AddTrueToObject(o,"isAppAuthorized");cJSON_AddStringToObject(o,"version",v);
 cJSON_AddItemToObject(o,"parents",cJSON_CreateStringArray(&parent,1));cJSON *props=cJSON_AddObjectToObject(o,"appProperties");
 cJSON_AddStringToObject(props,"kind",console_upload.account?"account":"save");if(!legacy){cJSON_AddStringToObject(props,"ccSlotScope",slot_scope);cJSON_AddStringToObject(props,"ccSlotGroup","group");cJSON_AddStringToObject(props,"ccSlotName","Mi slot");}
 return o;}
static cJSON *children(const char *parent,bool folders){(void)folders;cJSON *doc=cJSON_CreateObject(),*f=cJSON_AddArrayToObject(doc,"files");
 if(!strcmp(parent,"root")){cJSON_AddItemToArray(f,make_file("saves","Saves","root","1",true));cJSON_AddItemToArray(f,make_file("accounts","Cuentas","root","1",true));}
 else if(duplicate)cJSON_AddItemToArray(f,make_file("other","Mi slot - v1f4",parent,"1",true));return doc;}
static bool taken(const cJSON *doc,const char *name,const char *exclude){const cJSON *e=NULL;cJSON_ArrayForEach(e,cJSON_GetObjectItemCaseSensitive(doc,"files")){if(strcmp(string(e,"id"),exclude)&&!strcmp(string(e,"name"),name))return true;}return false;}
typedef int CURL;static CURL handle;static CURL *curl_easy_init(void){return &handle;}static char *curl_easy_escape(CURL *c,const char *s,int ignored){char *p=malloc(strlen(s)+1);strcpy(p,s);return p;}static void curl_free(void*p){free(p);}static void curl_easy_cleanup(CURL*c){}
static bool request_json(const char *url,const char *body){assert(!body);++calls;result=0;http=200;cJSON *doc=NULL;
 if(strstr(url,"?q=")){assert(strstr(url,"ccSlotScope")&&strstr(url,slot_scope));doc=cJSON_CreateObject();cJSON *files=cJSON_AddArrayToObject(doc,"files");
    cJSON_AddItemToArray(files,make_file("old","Mi slot",console_upload.account?"accounts":"game-parent",version,false));
    cJSON_AddItemToArray(files,make_file("legacy","Legacy",console_upload.account?"accounts":"game-parent","1",true));
    if(partial)cJSON_AddTrueToObject(doc,"incompleteSearch");}
 else if(strstr(url,"/game-parent?")||strstr(url,"/accounts?")){const char *id=strstr(url,"/accounts?")?"accounts":"game-parent";
    doc=make_file(id,"container",wrong_parent?"different":console_upload.account?"root":"saves","1",true);cJSON *cap=cJSON_AddObjectToObject(doc,"capabilities");cJSON_AddTrueToObject(cap,"canAddChildren");}
 else if(strstr(url,"/old?")){doc=make_file("old","Mi slot",console_upload.account?"accounts":"game-parent",stale?"8":version,false);}
 else if(strstr(url,"/new?")){assert(published);doc=make_file("new",string(published,"name"),slot_publish_parent,"1",false);cJSON_ReplaceItemInObjectCaseSensitive(doc,"appProperties",cJSON_Duplicate(cJSON_GetObjectItemCaseSensitive(published,"appProperties"),true));}
 else assert(0);
 char *text=cJSON_PrintUnformatted(doc);assert(strlen(text)<sizeof(response.body));strcpy(response.body,text);cJSON_free(text);cJSON_Delete(doc);return true;}
static bool request_method(const char *url,const char *data,const char *method){assert(strstr(url,"/new?")&&!strcmp(method,"PATCH"));
 ++patches;cJSON_Delete(published);published=cJSON_Parse(data);assert(!cJSON_GetObjectItemCaseSensitive(published,"trashed"));result=0;http=200;return true;}
static void cloud_iso_now(char out[28]){strcpy(out,"2026-12-24T17:00:00Z");}
static bool write_folder_metadata(const char *id,const char *kind,const char *origin,const char *created,const char *updated,const char *size,const char *title){assert(!strcmp(id,"new"));++markers;return true;}
#include "drive_slot.inc"
"""+d[a:b]+r"""
int main(void){
 console_upload.count=1;console_upload.profiles[0].id=0x80000028;console_upload.game.title_id=0x0005000012345678ULL;
 slot_active=true;slot_discover();assert(slot_result_count==1&&!slot_result_more&&!strcmp(slot_result[0].id,"old"));
 char first[65],changed[65];strcpy(first,slot_scope);console_upload.profiles[0].id=0x80000027;assert(slot_build_scope(changed)&&strcmp(first,changed));console_upload.profiles[0].id=0x80000028;
 console_upload.game.usb=true;assert(slot_build_scope(changed)&&strcmp(first,changed));console_upload.game.usb=false;
 partial=true;slot_discover();assert(slot_result_count==1&&slot_result_more);partial=false;
 wrong_parent=true;slot_discover();assert(!slot_result_count&&slot_result_more);wrong_parent=false;
 slot_discover();slot_target=slot_result[0];slot_replacing=true;strcpy(slot_publish_parent,"game-parent");char label[160];
 assert(slot_revision_label("game-parent",label)&&strcmp(label,slot_target.name));
 duplicate=true;assert(!slot_revision_label("game-parent",label));duplicate=false;result=0;
 stale=true;assert(!slot_revision_label("game-parent",label));stale=false;result=0;
 assert(slot_revision_label("game-parent",label));BackupInfo info={.title_id=console_upload.game.title_id};
 stale=true;assert(!set_folder_status("new",label,&info,false));assert(!patches);stale=false;result=0;
 assert(set_folder_status("new",label,&info,false));assert(patches==1&&slot_prepare_published);
 cJSON *props=cJSON_GetObjectItemCaseSensitive(published,"appProperties");assert(!strcmp(string(props,"ccSlotGroup"),"group")&&!strcmp(string(props,"ccSlotPrev"),"old")&&!strcmp(string(props,"ccSlotName"),"Mi slot")&&!strcmp(string(published,"description"),"optional note"));
 cJSON *r=cJSON_Parse("{\"id\":\"new\",\"size\":\"19\"}");assert(cc_slot_upload_receipt(r,19)&&!cc_slot_upload_receipt(r,20));cJSON_Delete(r);
 console_upload.account=true;console_upload.network="both";console_upload.account_online=ACCOUNT_ONLINE_EXCLUDE;assert(slot_build_scope(first));
 console_upload.account_online=ACCOUNT_ONLINE_INCLUDE;assert(slot_build_scope(changed)&&strcmp(first,changed));
 console_upload.account_online=ACCOUNT_ONLINE_UNDECIDED;assert(!slot_build_scope(changed));
 puts("Scoped slots: exact profile/game/online scope, read-only discovery, stale/parent/legacy rejection, new-only publish, previous revision retained, notes and exact receipt passed.");
 cJSON_Delete(published);
}
"""
with tempfile.TemporaryDirectory() as td:
 p=Path(td);(p/'check.c').write_text(spanish_c(fixture),'utf8');exe=p/('check.exe' if os.name=='nt' else 'check')
 cmd=['cl','/nologo','/std:c11','/utf-8','/I'+str(root),'check.c',str(root/'third_party/cJSON.c')] if shutil.which('cl') else ['cc','-std=c11','-I'+str(root),'check.c',str(root/'third_party/cJSON.c'),'-o',str(exe)]
 subprocess.run(cmd,cwd=p,check=True);subprocess.run([str(exe)],cwd=p,check=True)
