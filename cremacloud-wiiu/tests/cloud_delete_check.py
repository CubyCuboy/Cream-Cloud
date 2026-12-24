"""Cloud trash: explicit confirmation, real mutation receipt and finite motion."""
from pathlib import Path
import os,shutil,tempfile,subprocess
root=Path(__file__).resolve().parents[1]
drive=(root/'drive.c').read_text('utf8')
ui=(root/'ui.c').read_text('utf8')
main=(root/'main.c').read_text('utf8')
def cut(s,a,b):
 i=s.index(a);return s[i:s.index(b,i+len(a))]
mutate=cut(drive,'static void mutate_file(void)','static bool upload_session(')
progress=cut(ui,'static void draw_cloud_progress(','static void cloud_skeleton_block(')
motion=cut(ui,'static void draw_cloud_trash_motion(','static bool present_online_modal(')
assert 'MOTION_PULSE' not in progress and 'ICON_CHECK:ICON_INFO' in progress
assert 'drive_trash_result_message()' in progress and 'HTTP %ld' in progress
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
#include "third_party/cJSON.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
enum {RENAME=1,TRASH,CURLE_OK=0,CURLE_BAD_FUNCTION_ARGUMENT=43,CURLE_OUT_OF_MEMORY=27,CURLE_REMOTE_FILE_EXISTS=73};
static int action=TRASH,result=CURLE_OK;
static long http=0;
static char selected_id[160]="example-id",selected_parent[160]="example-parent",new_name[32]="rename";
static unsigned calls;
static bool trash_confirmed,outcome;
static bool safe_id(const char *id){return *id&&strspn(id,"ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789_-")==strlen(id);}
static cJSON *children(const char*a,bool b){(void)a;(void)b;return cJSON_CreateArray();}
static bool taken(cJSON*a,const char*b,const char*c){(void)a;(void)b;(void)c;return false;}
static bool request_method(const char *url,const char *body,const char *method){
 ++calls;assert(strstr(url,"/example-id?fields=id"));assert(!strcmp(method,"PATCH"));
 cJSON *payload=cJSON_Parse(body);assert(payload);
 assert(cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(payload,"trashed")));
 assert(cJSON_GetArraySize(payload)==1);cJSON_Delete(payload);
 http=outcome?200:403;result=CURLE_OK;return outcome;
}
"""+mutate+r"""
int main(void){
 outcome=false;trash_confirmed=false;mutate_file();
 assert(calls==1&&!trash_confirmed&&http==403);
 assert(cloud_trash_error(http,true,false,"insufficientFilePermissions")==CLOUD_TRASH_ERROR_PERMISSION);
 assert(cloud_trash_error(403,true,false,"appNotAuthorizedToFile")==CLOUD_TRASH_ERROR_PERMISSION);
 assert(cloud_trash_error(403,true,false,"userRateLimitExceeded")==CLOUD_TRASH_ERROR_LIMIT);
 assert(cloud_trash_error(403,true,false,"")==CLOUD_TRASH_ERROR_PERMISSION);
 assert(cloud_trash_error(429,true,false,"")==CLOUD_TRASH_ERROR_LIMIT);
 assert(cloud_trash_error(401,true,false,"")==CLOUD_TRASH_ERROR_AUTH);
 assert(cloud_trash_error(404,true,false,"")==CLOUD_TRASH_ERROR_NOT_FOUND);
 assert(cloud_trash_error(503,true,false,"")==CLOUD_TRASH_ERROR_UNCONFIRMED);
 assert(cloud_trash_error(0,false,false,"")==CLOUD_TRASH_ERROR_UNCONFIRMED);
 assert(cloud_trash_error(0,false,true,"")==CLOUD_TRASH_ERROR_UNCONFIRMED);
 outcome=true;trash_confirmed=false;mutate_file();
 assert(calls==2&&trash_confirmed&&http==200);
 strcpy(selected_id,"../invalid");trash_confirmed=false;mutate_file();
 assert(calls==2&&!trash_confirmed&&result==CURLE_BAD_FUNCTION_ARGUMENT);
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
