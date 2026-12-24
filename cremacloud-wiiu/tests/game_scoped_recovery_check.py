"""Scope recovery to one physical game and verify the exact existing journal
before any live filesystem operation. All fixtures below are in-memory."""
from pathlib import Path
import tempfile,shutil,subprocess,os
r=Path(__file__).resolve().parents[1]
restore=(r/'restore.c').read_text('utf8')
drive=(r/'drive.c').read_text('utf8')
main=(r/'main.c').read_text('utf8')
ui=(r/'ui.c').read_text('utf8')
def part(s,a,b):
 i=s.index(a);return s[i:s.index(b,i)]
review=part(restore,'static bool recovery_matches(','static bool restore_recover_checked(')
code=r'''
#include "restore.h"
#include <assert.h>
#include <string.h>
#include <stdio.h>
typedef unsigned char Bytef;
typedef struct {
 uint64_t title;bool usb;size_t count;unsigned job;
 char zip[100];
 struct {RestoreMap map;unsigned long long modified,created;} profiles[BACKUP_PROFILES];
} RestorePlan;
static RestorePlan saved={.title=0x0005000012345678ull,.usb=true,.count=2,.job=123,
 .profiles={{{0x80000001,0x80000002},12,15},{{0x80000003,0x80000004},22,25}}};
static bool pending=true,can_retry=false,corrupt=false;
static unsigned crc32(unsigned seed,const Bytef *data,size_t len){
 for(size_t i=0;i<len;i++)seed=(seed*33)^data[i];return seed;
}
static bool inspect_restore(const char *mount,RestoreIncident *i,RestorePlan *plan){
 (void)mount;i->pending=pending;i->can_retry=can_retry;
 if(pending&&!corrupt){*plan=saved;return true;}return false;
}
static bool disk_path(char *path,size_t cap,const char *mount,const char *base){return snprintf(path,cap,"%s/%s",mount,base)>0;}
static bool read_plan(const char *path,RestorePlan *plan){(void)path;if(corrupt)return false;*plan=saved;return true;}
'''+review+r'''
int main(){
 RestoreRecoveryReview approval;const uint64_t title=saved.title;
 assert(!restore_recovery_review("sd:fixture",title+1,true,&approval));
 assert(!restore_recovery_review("sd:fixture",title,false,&approval));
 assert(restore_recovery_review("sd:fixture",title,true,&approval)&&approval.pending&&approval.count==2);
 assert(approval.maps[0].source==0x80000001&&approval.maps[0].target==0x80000002);
 assert(recovery_matches(&saved,&approval,true)&&!recovery_matches(&saved,&approval,false));
 RestorePlan changed=saved;changed.profiles[0].map.target=0x80000009;
 assert(!recovery_matches(&changed,&approval,true));changed=saved;changed.profiles[0].modified++;
 assert(!recovery_matches(&changed,&approval,true));changed=saved;changed.title++;
 assert(!recovery_matches(&changed,&approval,true));changed=saved;changed.usb=false;
 assert(!recovery_matches(&changed,&approval,true));changed=saved;changed.job++;
 assert(!recovery_matches(&changed,&approval,true));
 corrupt=true;assert(!restore_recovery_review("sd:fixture",title,true,&approval));
 pending=false;can_retry=true;assert(!restore_recovery_review("sd:fixture",title,true,&approval));
 corrupt=false;assert(restore_recovery_review("sd:fixture",title,true,&approval)&&!approval.pending);
 assert(recovery_matches(&saved,&approval,false)&&!recovery_matches(&saved,&approval,true));
 can_retry=false;assert(!restore_recovery_review("sd:fixture",title,true,&approval));
 puts("Exact title / USB-MLC scoped recovery review, pending vs retry, changed map and changed journal rejection passed.");
}
'''
# Actual mapping helpers; no filesystem or network.
mapping=part(drive,'bool drive_set_target(','void drive_target(')
storage=part(drive,'void drive_storage(','void drive_incident_discard(')
entry=part(drive,'bool drive_history_game(','void drive_page(')
code2=r'''
#include "drive.h"
#include "localization.h"
#include <assert.h>
#include <string.h>
#include <stdio.h>
static DriveView view;
static bool active,manual_storage;
static unsigned history_generation,starts,requested_page;
static RestoreRecoveryReview history_recovery_approved;
static RestoreIncident restore_result;
static bool restore_ok;
enum{SCOPED_RECOVERY=1};
static bool start(int action){assert(action==SCOPED_RECOVERY);starts++;return true;}
static void drive_show_page(unsigned page){requested_page=page;view.page=page;}
bool drive_history_scoped(void){return view.page==DRIVE_HISTORY&&view.history_scope.title!=0;}
size_t saves_accounts(uint32_t ids[12],char names[12][64]){
 ids[0]=0x80000011;ids[1]=0x80000022;strcpy(names[0],"A");strcpy(names[1],"B");return 2;
}
'''+entry+mapping+storage+r'''
int main(){
 const uint64_t title=0x0005000012345678ull;
 assert(!drive_history_game(0,true,true,"fixture"));
 assert(drive_history_game(title,true,true,"fixture")&&requested_page==DRIVE_HISTORY&&view.history_scope.title==title&&view.history_scope.usb&&view.history_scope.recovery);
 view.detail=true;view.backup.title_id=title;view.backup.count=3;view.usb=true;
 view.backup.profiles[0].id=0x80000001;view.backup.profiles[1].id=0x80000002;view.backup.profiles[2].id=0;
 view.profile=0;assert(!drive_set_target(0x80000001,"A")); /* source ID never assumed local */
 assert(!drive_set_target(0x80000011,"B"));assert(drive_set_target(0x80000022,"B"));
 assert(view.include[0]&&view.targets[0]==0x80000022&&!view.include[1]);
 view.profile=1;assert(drive_set_target(0x80000011,"A")&&!view.include[0]&&view.include[1]&&view.targets[1]==0x80000011);
 drive_storage();assert(view.usb); /* cannot silently switch physical volume */
 view.profile=2;assert(drive_history_select_common()&&!view.include[0]&&!view.include[1]&&view.include[2]&&view.targets[2]==0);
 view.detail=false;view.history_recovery_ready=true;
 view.history_recovery=(RestoreRecoveryReview){.title=title+1,.usb=true,.pending=true,.count=1};
 assert(drive_history_recovery()&&view.history_recovery_review&&starts==0);
 assert(!drive_history_recovery()&&starts==0);view.history_recovery.title=title;view.history_recovery.usb=false;
 assert(!drive_history_recovery()&&starts==0);view.history_recovery.usb=true;
 assert(drive_history_recovery()&&starts==1&&history_recovery_approved.title==title&&history_recovery_approved.usb);
 puts("Actual scoped entry, explicit individual account mapping, fixed physical storage, read-only first recovery step and exact confirm scope passed.");
}
'''
for k,source in enumerate((code,code2)):
 with tempfile.TemporaryDirectory() as tmp:
  p=Path(tmp);(p/'check.c').write_text(source,'utf8')
  cmd=['cl','/nologo','/std:c11','/utf-8','/I'+str(r),'check.c','/link','/STACK:16777216'] if shutil.which('cl') else ['cc','-std=c11','-I',str(r),'check.c','-o','check']
  subprocess.run(cmd,cwd=p,check=True);subprocess.run([str(p/('check.exe' if os.name=='nt' else 'check'))],cwd=p,check=True)
recovery=part(restore,'static bool restore_recover_checked(','bool restore_recover(')
retry=part(restore,'static bool restore_retry_checked(','bool restore_retry(')
assert recovery.index('recovery_matches(&plan,review,true)')<recovery.index('open_context(&plan)')
assert retry.index('recovery_matches(&plan,review,false)')<retry.index('open_context(&plan)')
assert 'digest_zip(opened_path,digest)' in drive
assert 'history_version_current(&history_open_version)' in drive
assert 'view.game_backup_review_painted&&(accept||hit==UI_GAME_BACKUP_RECOVERY)' in main
assert 'view.game_backup_review_painted&&(accept||hit==UI_DRIVE)' in main
assert 'if(d->page==DRIVE_HISTORY&&d->history_scope.title)' in ui
assert 'drive_history_game(origin.title,origin.usb,action==UI_SAVE_REVIEW,game.game)' in main
