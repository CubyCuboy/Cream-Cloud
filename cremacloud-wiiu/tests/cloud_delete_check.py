"""Cloud trash: explicit confirmation, real mutation receipt and finite motion."""
from pathlib import Path
import os,shutil,tempfile,subprocess
root=Path(__file__).resolve().parents[1]
drive=(root/'drive.c').read_text('utf8')
ui=(root/'ui.c').read_text('utf8')
main=(root/'main.c').read_text('utf8')
def cut(s,a,b):
 i=s.index(a);return s[i:s.index(b,i+len(a))]
mutate=cut(drive,'static void trash_capture(CloudTrashStage','static bool upload_session(')
progress=cut(ui,'static void draw_cloud_progress(','static void cloud_skeleton_block(')
motion=cut(ui,'static void draw_cloud_trash_motion(','static bool present_online_modal(')
assert 'MOTION_PULSE' not in progress and 'ICON_CHECK:ICON_INFO' in progress
assert 'drive_trash_result_message()' in progress and 'HTTP %ld' in progress
assert 'cloud_trash_panel={168,107,672,325}' in ui
assert 'trash?cloud_trash_panel:cloud_progress_panel' in progress and 'cloud_trash_panel' in motion
assert 'panel.y+193' in progress and 'panel.y+209' in progress and 'cloud_center_wrap' in progress and 'drive_trash_message_label()' in progress
assert 'trash&&!active&&!success?305:238' in progress
assert 'cloud_trash_visual_begin' in motion and 'cloud_trash_visual_presented' in motion
assert 'CLOUD_TRASH_FAILED&&!reduce&&elapsed<CLOUD_TRASH_ERROR_MS' in motion
assert 'draw_cloud_trash_motion(renderer,view,OSTicksToMilliseconds(notch_present))' in ui
assert 'draw_cloud_trash_motion(pad_renderer,view,OSTicksToMilliseconds(notch_present))' in ui
assert 'draw_cloud_trash_motion(NULL,view,OSTicksToMilliseconds(OSGetSystemTime()))' in ui
assert 'cloud_trash_visual_due(&cloud_trash_visual,true,drive_view()->trash_state,reduce_hud)' in ui
assert 'if(view->cloud_progress==2)return CLOUD_TRASH_SCENE' in ui
assert 'const bool regular_slide=' in ui and '!trash_edge' in ui
assert 'view.trash_state=trash_confirmed&&ok()?CLOUD_TRASH_OK:CLOUD_TRASH_FAILED;' in drive
assert 'if(job==TRASH){trash_confirmed=false;' in drive
assert 'if(job==TRASH){\n        /* An ambiguous reply' in drive
assert 'if(trashed&&!active)view.list_error=true;' in drive
assert 'auth%%2Fdrive.file' in drive and 'auth%%2Fdrive"' not in drive
assert 'case 2: if(drive_trash())view.cloud_progress=2; break;' in main
assert 'view.delete_dialog = 0;' in main and 'cloud_trash_dismiss(drive->trash_state' in main
code=r"""
#include "cloud_delete.h"
#include "cloud_trash_policy.h"
#include "third_party/cJSON.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
enum {RENAME=1,TRASH,CURLE_OK=0,CURLE_BAD_FUNCTION_ARGUMENT=43,CURLE_OUT_OF_MEMORY=27,CURLE_REMOTE_FILE_EXISTS=73,CURLE_ABORTED_BY_CALLBACK=42};
static int action=TRASH,result=CURLE_OK;
static long http=0;
static char selected_id[160]="example-id",selected_parent[160]="example-parent",new_name[32]="rename";
static unsigned gets,patches,verifies;
static bool trash_confirmed,trash_already,trash_expected_folder,trash_patching,cancel;
static CloudTrashError trash_preflight_error;
static CloudTrashDiagnostic trash_diagnostic;
#define atomic_load(x) (*(x))
#define atomic_store(x,y) (*(x)=(y))
static struct {char body[1500];size_t size;bool truncated;const char *auth_reason;} response;
static const char *get_body,*patch_body,*verify_body,*auth_reason;
static long get_http=200,patch_http=200,verify_http=200;
static bool cancel_on_get;
static void reset(void){
 gets=patches=verifies=0;trash_confirmed=trash_already=trash_patching=cancel=cancel_on_get=false;
 trash_expected_folder=false;trash_preflight_error=CLOUD_TRASH_ERROR_NONE;
 trash_diagnostic=(CloudTrashDiagnostic){0};memset(&response,0,sizeof(response));auth_reason="";
 get_http=patch_http=verify_http=200;
 get_body="{\"id\":\"example-id\",\"parents\":[\"example-parent\"],\"mimeType\":\"application/zip\",\"trashed\":false,\"ownedByMe\":true,\"isAppAuthorized\":true,\"capabilities\":{\"canTrash\":true}}";
 patch_body="{\"id\":\"example-id\",\"trashed\":true}";
 verify_body="{\"id\":\"example-id\",\"trashed\":false}";
}

static bool safe_id(const char *id){return *id&&strspn(id,"ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789_-")==strlen(id);}
static cJSON *children(const char*a,bool b){(void)a;(void)b;return cJSON_CreateArray();}
static bool taken(cJSON*a,const char*b,const char*c){(void)a;(void)b;(void)c;return false;}

static bool request_method(const char *url,const char *body,const char *method){
 assert(strstr(url,"/example-id?"));
 assert(strstr(url,"supportsAllDrives=true"));
 if(!method&&strstr(url,"capabilities%28canTrash%29")){
    ++gets;assert(body==NULL);assert(strstr(url,"isAppAuthorized"));
    http=get_http;snprintf(response.body,sizeof(response.body),"%s",get_body);
    if(cancel_on_get)cancel=true;
 }else if(!method){
    ++verifies;assert(body==NULL);assert(gets==1&&patches==1&&verifies==1);
    assert(strstr(url,"fields=id%2Ctrashed"));
    http=verify_http;snprintf(response.body,sizeof(response.body),"%s",verify_body);
 }else{
    ++patches;assert(gets==1&&patches==1);
    assert(strstr(url,"fields=id%2Ctrashed"));assert(!strcmp(method,"PATCH"));
    cJSON *payload=cJSON_Parse(body);assert(payload);
    assert(cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(payload,"trashed")));
    assert(cJSON_GetArraySize(payload)==1);cJSON_Delete(payload);
    http=patch_http;snprintf(response.body,sizeof(response.body),"%s",patch_body);
 }
 response.size=strlen(response.body);response.auth_reason=auth_reason;
 result=CURLE_OK;return http>=200&&http<300;
}
"""+mutate+r"""
int main(void){
 reset();patch_http=403;patch_body="{\"error\":{\"errors\":[{\"reason\":\"insufficientFilePermissions\"}]}}";
 mutate_file();assert(gets==1&&patches==1&&!verifies&&!trash_confirmed&&http==403);
 assert(trash_diagnostic.stage==CLOUD_TRASH_STAGE_PATCH&&trash_diagnostic.http==403&&
        trash_diagnostic.reply==CLOUD_TRASH_REPLY_REASON&&!strcmp(trash_diagnostic.reason,"insufficientFilePermissions"));
 cJSON *doc=cJSON_Parse(response.body);
 assert(!strcmp(cloud_trash_safe_reason(cJSON_GetObjectItemCaseSensitive(doc,"error")),"insufficientFilePermissions"));cJSON_Delete(doc);
 assert(cloud_trash_error(http,true,false,"insufficientFilePermissions")==CLOUD_TRASH_ERROR_PERMISSION);
 assert(cloud_trash_error(403,true,false,"appNotAuthorizedToFile")==CLOUD_TRASH_ERROR_APP);
 assert(cloud_trash_error(403,true,false,"domainPolicy")==CLOUD_TRASH_ERROR_POLICY);
 assert(cloud_trash_error(403,true,false,"userRateLimitExceeded")==CLOUD_TRASH_ERROR_LIMIT);
 assert(cloud_trash_error(403,true,false,"")==CLOUD_TRASH_ERROR_FORBIDDEN_UNKNOWN);
 assert(cloud_trash_error(403,true,false,"PERMISSION_DENIED")==CLOUD_TRASH_ERROR_FORBIDDEN_UNKNOWN);
 assert(cloud_trash_error(403,true,false,"insufficient_scope")==CLOUD_TRASH_ERROR_APP);
 assert(cloud_trash_error(400,true,false,"invalid_grant")==CLOUD_TRASH_ERROR_AUTH);
 assert(cloud_trash_error(429,true,false,"")==CLOUD_TRASH_ERROR_LIMIT);
 assert(cloud_trash_error(401,true,false,"")==CLOUD_TRASH_ERROR_AUTH);
 assert(cloud_trash_error(404,true,false,"")==CLOUD_TRASH_ERROR_NOT_FOUND);
 assert(cloud_trash_error(503,true,false,"")==CLOUD_TRASH_ERROR_UNCONFIRMED);
 assert(cloud_trash_error(0,false,false,"")==CLOUD_TRASH_ERROR_UNCONFIRMED);
 assert(cloud_trash_error(0,false,true,"")==CLOUD_TRASH_ERROR_UNCONFIRMED);
 reset();mutate_file();assert(gets==1&&patches==1&&trash_confirmed&&http==200);
 /* A 2xx header, stale selected row or malformed body can never be a receipt. */
 reset();patch_body="{\"id\":\"example-id\",\"trashed\":false}";mutate_file();
 assert(patches==1&&verifies==1&&!trash_confirmed&&trash_preflight_error==CLOUD_TRASH_ERROR_UNCONFIRMED);
 reset();patch_body="{\"id\":\"another-file\",\"trashed\":true}";mutate_file();
 assert(patches==1&&!trash_confirmed&&trash_preflight_error==CLOUD_TRASH_ERROR_UNCONFIRMED);
 reset();patch_body="{}";mutate_file();assert(patches==1&&!trash_confirmed);
 reset();patch_body="";verify_body="{\"id\":\"example-id\",\"trashed\":true}";mutate_file();
 assert(gets==1&&patches==1&&verifies==1&&trash_confirmed&&trash_diagnostic.stage==CLOUD_TRASH_STAGE_RECEIPT);
 reset();patch_body="{}";verify_http=403;verify_body="";mutate_file();
 assert(patches==1&&verifies==1&&!trash_confirmed&&trash_diagnostic.stage==CLOUD_TRASH_STAGE_RECEIPT&&trash_diagnostic.http==403);
 reset();patch_http=403;patch_body="<html>private account</html>";mutate_file();
 assert(patches==1&&!verifies&&!trash_confirmed&&trash_diagnostic.reply==CLOUD_TRASH_REPLY_NON_JSON&&!*trash_diagnostic.reason);
 reset();patch_http=403;patch_body="";auth_reason="insufficient_scope";mutate_file();
 assert(patches==1&&!verifies&&!trash_confirmed&&trash_diagnostic.reply==CLOUD_TRASH_REPLY_REASON&&!strcmp(trash_diagnostic.reason,"insufficient_scope"));
 reset();get_http=403;get_body="{\"error\":{\"errors\":[{\"reason\":\"appNotAuthorizedToFile\"}]}}";mutate_file();
 assert(gets==1&&patches==0&&!verifies&&!trash_confirmed&&http==403&&trash_diagnostic.stage==CLOUD_TRASH_STAGE_METADATA);
 reset();get_body="{\"id\":\"example-id\",\"parents\":[\"example-parent\"],\"mimeType\":\"application/zip\",\"trashed\":false,\"ownedByMe\":false,\"capabilities\":{\"canTrash\":false}}";
 mutate_file();assert(gets==1&&patches==0&&trash_preflight_error==CLOUD_TRASH_ERROR_OWNER);
 reset();get_body="{\"id\":\"example-id\",\"parents\":[\"example-parent\"],\"mimeType\":\"application/zip\",\"trashed\":false,\"ownedByMe\":true,\"isAppAuthorized\":false,\"capabilities\":{\"canTrash\":true}}";
 mutate_file();assert(gets==1&&patches==0&&trash_preflight_error==CLOUD_TRASH_ERROR_APP);
 reset();get_body="{\"id\":\"example-id\",\"parents\":[\"example-parent\"],\"mimeType\":\"application/zip\",\"trashed\":false,\"driveId\":\"shared-drive\",\"capabilities\":{\"canTrash\":false}}";
 mutate_file();assert(gets==1&&patches==0&&trash_preflight_error==CLOUD_TRASH_ERROR_CAPABILITY);
 reset();get_body="{\"id\":\"example-id\",\"parents\":[\"example-parent\"],\"mimeType\":\"application/zip\",\"trashed\":false,\"driveId\":\"shared-drive\",\"capabilities\":{\"canTrash\":true}}";
 mutate_file();assert(gets==1&&patches==1&&trash_confirmed); /* shared organizer */
 reset();get_body="{\"id\":\"example-id\",\"parents\":[\"new-parent\"],\"mimeType\":\"application/zip\",\"trashed\":false,\"capabilities\":{\"canTrash\":true}}";
 mutate_file();assert(gets==1&&patches==0&&trash_preflight_error==CLOUD_TRASH_ERROR_CHANGED);
 reset();get_body="{\"id\":\"example-id\",\"parents\":[\"example-parent\"],\"mimeType\":\"application/zip\",\"trashed\":false}";
 mutate_file();assert(gets==1&&patches==0&&trash_preflight_error==CLOUD_TRASH_ERROR_METADATA);
 reset();trash_expected_folder=true;mutate_file();assert(gets==1&&patches==0&&trash_preflight_error==CLOUD_TRASH_ERROR_CHANGED);
 reset();trash_expected_folder=true;get_body="{\"id\":\"example-id\",\"parents\":[\"example-parent\"],\"mimeType\":\"application/vnd.google-apps.folder\",\"trashed\":false,\"capabilities\":{\"canTrash\":true}}";
 mutate_file();assert(gets==1&&patches==1&&trash_confirmed); /* exactly one folder PATCH, never enumerate children */
 reset();get_body="{\"id\":\"example-id\",\"mimeType\":\"application/zip\",\"trashed\":true}";mutate_file();
 assert(gets==1&&patches==0&&trash_already&&trash_confirmed);
 reset();cancel_on_get=true;mutate_file();assert(gets==1&&patches==0&&!trash_confirmed&&result==CURLE_ABORTED_BY_CALLBACK);
 reset();strcpy(selected_id,"../invalid");mutate_file();assert(gets==0&&patches==0&&!trash_confirmed&&result==CURLE_BAD_FUNCTION_ARGUMENT);
 doc=cJSON_Parse("{\"error\":{\"message\":\"private filename and ID\",\"errors\":[{\"reason\":\"private-ID\"}],\"status\":\"PERMISSION_DENIED\"}}");
 assert(!strcmp(cloud_trash_safe_reason(cJSON_GetObjectItemCaseSensitive(doc,"error")),"PERMISSION_DENIED"));cJSON_Delete(doc);
 doc=cJSON_Parse("{\"error\":{\"details\":[{\"reason\":\"ACCESS_TOKEN_SCOPE_INSUFFICIENT\"}],\"errors\":[{\"reason\":\"forbidden\"}]}}");
 assert(!strcmp(cloud_trash_safe_reason(cJSON_GetObjectItemCaseSensitive(doc,"error")),"ACCESS_TOKEN_SCOPE_INSUFFICIENT"));cJSON_Delete(doc);
 const char *oauth="{\"error\":\"invalid_grant\",\"error_description\":\"private secret\"}";
 CloudTrashDiagnostic diag=cloud_trash_diagnostic(CLOUD_TRASH_STAGE_SESSION,400,oauth,strlen(oauth),false,NULL);
 assert(diag.stage==CLOUD_TRASH_STAGE_SESSION&&diag.http==400&&diag.reply==CLOUD_TRASH_REPLY_REASON&&!strcmp(diag.reason,"invalid_grant"));
 const char *unknown="{\"error\":{\"errors\":[{\"reason\":\"private-id\"}],\"message\":\"private token\"}}";
 diag=cloud_trash_diagnostic(CLOUD_TRASH_STAGE_PATCH,403,unknown,strlen(unknown),false,NULL);
 assert(diag.reply==CLOUD_TRASH_REPLY_JSON_UNKNOWN&&!*diag.reason);
 diag=cloud_trash_diagnostic(CLOUD_TRASH_STAGE_PATCH,403,"",0,false,NULL);assert(diag.reply==CLOUD_TRASH_REPLY_EMPTY);
 diag=cloud_trash_diagnostic(CLOUD_TRASH_STAGE_PATCH,403,unknown,strlen(unknown),true,NULL);assert(diag.reply==CLOUD_TRASH_REPLY_TRUNCATED);
 const char *header="Bearer realm=\"private\", error=\"insufficient_scope\", error_description=\"secret\"\r\n";
 assert(!strcmp(cloud_trash_auth_reason(header,strlen(header)),"insufficient_scope"));
 header="Bearer error_description=\"error=invalid_token\", realm=\"private\"\r\n";
 assert(!*cloud_trash_auth_reason(header,strlen(header)));
 header="Bearer error=\"private-token\"\r\n";assert(!*cloud_trash_auth_reason(header,strlen(header)));
 doc=cJSON_Parse("{\"scope\":\"https://www.googleapis.com/auth/drive.readonly\"}");
 assert(!cloud_trash_granted_scope(doc));cJSON_Delete(doc);
 doc=cJSON_Parse("{\"scope\":\"openid https://www.googleapis.com/auth/drive.file\"}");
 assert(cloud_trash_granted_scope(doc));cJSON_Delete(doc);
 doc=cJSON_Parse("{}");assert(cloud_trash_granted_scope(doc));cJSON_Delete(doc);
 CloudTrashVisual v={0};
 assert(cloud_trash_visual_due(&v,true,CLOUD_TRASH_RUNNING,false));
 assert(!cloud_trash_visual_due(&v,false,CLOUD_TRASH_RUNNING,false));
 assert(!cloud_trash_visual_due(&v,true,CLOUD_TRASH_RUNNING,true));
 cloud_trash_visual_begin(&v,CLOUD_TRASH_RUNNING,1000);
 assert(cloud_trash_busy_offset(&v,1000,false,188)==0);
 assert(cloud_trash_busy_offset(&v,1460,false,188)==188);
 assert(cloud_trash_busy_offset(&v,1920,false,188)==0);
 assert(cloud_trash_busy_offset(&v,1000,true,188)==94);
 assert(!cloud_trash_dismiss(CLOUD_TRASH_RUNNING,false,true));
 assert(cloud_trash_dismiss(CLOUD_TRASH_RUNNING,true,false)); /* only hide */
 for(unsigned phase=CLOUD_TRASH_OK;phase<=CLOUD_TRASH_FAILED;++phase){
    cloud_trash_visual_begin(&v,phase,2000);
    unsigned duration=phase==CLOUD_TRASH_OK?CLOUD_TRASH_RESULT_MS:CLOUD_TRASH_ERROR_MS;
    unsigned prior=0;
    for(unsigned i=0;i<=duration;++i){
        unsigned span=cloud_trash_result_span(&v,2000+i,false,240);
        assert(span>=prior&&span<=240);prior=span;
        cloud_trash_visual_presented(&v,2000+i,false);
        assert(v.settled==(i==duration));
    }
    assert(prior==240&&!cloud_trash_visual_due(&v,true,phase,false));
    assert(cloud_trash_dismiss(phase,false,true));
 }
 cloud_trash_visual_begin(&v,CLOUD_TRASH_RUNNING,2500);
 cloud_trash_visual_begin(&v,CLOUD_TRASH_FAILED,2600);
 cloud_trash_visual_presented(&v,2600,true);
 assert(v.settled&&cloud_trash_result_span(&v,2600,true,240)==240);
 puts("Cloud trash: real PATCH acknowledgment, permission / quota / network outcomes, cancel-before-dispatch and finite terminal visuals passed.");
}
"""
with tempfile.TemporaryDirectory() as d:
 p=Path(d);(p/'check.c').write_text(code,'utf8')
 cjson=str(root/'third_party/cJSON.c');cl=shutil.which('cl')
 cmd=['cl','/nologo','/std:c11','/utf-8','/I'+str(root),'check.c',cjson] if cl else ['cc','-std=c11','-I'+str(root),'check.c',cjson,'-o','check']
 subprocess.run(cmd,cwd=p,check=True)
 subprocess.run([str(p/('check.exe' if os.name=='nt' else 'check'))],cwd=p,check=True)
