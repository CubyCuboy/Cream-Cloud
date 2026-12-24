"""Exercise Wii U's production v1-record fallback with fake Drive responses."""
from pathlib import Path
import os,shutil,subprocess,tempfile
root=Path(__file__).resolve().parents[1]
drive=(root/"drive.c").read_text(encoding="utf8")
a=drive.index("static bool cloud_record_text_valid(")
b=drive.index("static bool write_folder_metadata(",a)
mii=drive.index("static bool cloud_mii_hash(",a)
origin=drive.index("static void restore_origin_from_record(",mii)
internal=drive[drive.index("static bool internal_metadata("):drive.index("static bool pending_cloud_folder(")]
assert 'DRIVE_META_NAME' in internal and 'DRIVE_AVATAR_NAME' in internal
assert 'pending_cloud_folder(entry)' in drive and '!strncmp(string(file,"name"),".Subiendo-",10)' in drive
# The old in-place replacement caller was removed. Historical v1 parser behavior
# is still tested directly, but a new version must never trash its old object.
assert 'set_folder_status(old_id' not in drive and 'slot_confirm_publication(id,name)' in drive
assert 'write_folder_metadata(id,info?"save":"account","Wii U",now,"",size,title)' in drive
prefix=r"""
#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "cJSON.h"
#ifdef _WIN32
#define strcasecmp _stricmp
#else
#include <strings.h>
#endif
#define DRIVE_META_NAME ".creamcloud-meta-v1.txt"
#define DRIVE_AVATAR_NAME ".creamcloud-avatar-v3.json"
typedef int CURLcode;
static CURLcode result=7;
static long http=123;
static struct{char body[9000];size_t size;} response;
static unsigned calls,scenario;
static const char *string(const cJSON *o,const char *key) {
 const cJSON *v=cJSON_GetObjectItemCaseSensitive(o,key);
 return cJSON_IsString(v)?v->valuestring:"";
}
static bool safe_id(const char *s) {
 if(!*s)return false;
 for(;*s;++s)if(!((*s>='a'&&*s<='z')||(*s>='A'&&*s<='Z')||(*s>='0'&&*s<='9')||*s=='_'||*s=='-'))return false;
 return true;
}
static bool request_json(const char *url,const char *unused) {
 (void)unused;
 ++calls;result=0;http=200;
 const char *listing="{\"files\":[{\"id\":\"system-record\",\"name\":\".creamcloud-meta-v1.txt\",\"mimeType\":\"text/plain\",\"size\":\"123\"}]}";
 const char *data="{\"schema\":1,\"details\":{\"kind\":\"save\",\"uploadedFrom\":\"Android\",\"uploadedAt\":\"2026-12-04T15:03:00Z\",\"updatedAt\":\"2026-12-21T12:00:00Z\",\"updatedFrom\":\"PC\"}}";
 if(strstr(url,"?q=")) {
   if(scenario==1)listing="{\"nextPageToken\":\"MORE\",\"files\":[]}";
   if(scenario==2)listing="{\"files\":[{\"id\":\"system-record\",\"name\":\".creamcloud-meta-v1.txt\",\"mimeType\":\"text/plain\",\"size\":\"9999999\"}]}";
 } else {
   assert(strstr(url,"system-record?alt=media"));
   if(scenario==3)data="{\"schema\":2,\"details\":{\"uploadedAt\":\"future\"}}";
   listing=data;
 }
 snprintf(response.body,sizeof(response.body),"%s",listing);
 response.size=strlen(response.body);
 return true;
}
"""
tail=r"""
int main(void) {
  cJSON *hidden=cJSON_Parse("{\"name\":\".creamcloud-meta-v1.txt\"}");assert(internal_metadata(hidden));cJSON_Delete(hidden);
  hidden=cJSON_Parse("{\"name\":\".CREAMCLOUD-AVATAR-V3.JSON\"}");assert(internal_metadata(hidden));cJSON_Delete(hidden);
  hidden=cJSON_Parse("{\"name\":\".creamcloud-avatar-v3.json.bak\"}");assert(!internal_metadata(hidden));cJSON_Delete(hidden);
  cJSON *meta=cJSON_Parse("{\"description\":\"note\"}");
  restore_origin_from_record("slot",meta);
  cJSON *props=cJSON_GetObjectItemCaseSensitive(meta,"appProperties");
  assert(!strcmp(string(props,"uploadedFrom"),"Android"));
  assert(!strcmp(string(props,"uploadedAt"),"2026-12-04T15:03:00Z"));
  assert(!strcmp(string(meta,"description"),"note"));
  assert(calls==2 && result==7 && http==123);
  restore_origin_from_record("slot",meta);assert(calls==2);
  cJSON_Delete(meta);
  meta=cJSON_Parse("{\"appProperties\":{\"uploadedFrom\":\"Wii U\"}}");
  restore_origin_from_record("slot",meta);
  props=cJSON_GetObjectItemCaseSensitive(meta,"appProperties");
  assert(!strcmp(string(props,"uploadedFrom"),"Wii U") && *string(props,"uploadedAt"));
  cJSON_Delete(meta);
  for(scenario=1;scenario<=3;++scenario) {
      meta=cJSON_Parse("{}");
      restore_origin_from_record("slot",meta);
      assert(!cJSON_GetObjectItemCaseSensitive(meta,"appProperties"));
      cJSON_Delete(meta);
  }
  assert(!cloud_record_text_valid("[[[[[[[]]]]]]]",14));
  assert(cloud_record_text_valid("{\"note\":\"{[x]}\"}",16));
  return 0;
}
"""
# Exact length of final illustrative JSON computed by C instead of literal.
tail=tail.replace('cloud_record_text_valid("{\\"note\\":\\"{[x]}\\"}",16)', 'cloud_record_text_valid("{\\"note\\":\\"{[x]}\\"}",strlen("{\\"note\\":\\"{[x]}\\"}"))')
with tempfile.TemporaryDirectory() as tmp:
    tmp=Path(tmp)
    (tmp/"check.c").write_text(prefix+internal+drive[a:mii]+drive[origin:b]+tail,encoding="utf8")
    for n in ("cJSON.c","cJSON.h"):shutil.copyfile(root/"third_party"/n,tmp/n)
    exe="check.exe" if os.name=="nt" else "check"
    cmd=["cl","/nologo","/std:c11","check.c","cJSON.c"] if shutil.which("cl") else ["cc","-std=c11","check.c","cJSON.c","-o",exe]
    subprocess.run(cmd,cwd=tmp,check=True)
    subprocess.run([str(tmp/exe)],cwd=tmp,check=True)
print("Wii U v1 record: missing properties, cross-platform origin, malformed or ambiguous record, safe bounds passed.")
