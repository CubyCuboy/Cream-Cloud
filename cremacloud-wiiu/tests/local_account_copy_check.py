"""Real local-copy orchestration with synthetic registered account trees and SD
fixtures. The existing restoration transaction suite separately tests the
production publish/rollback code with 384 interruption cases."""
from pathlib import Path
import tempfile, shutil, subprocess, os
r=Path(__file__).resolve().parents[1]
restore=(r/'restore.c').read_text('utf8')
drive=(r/'drive.c').read_text('utf8')
main=(r/'main.c').read_text('utf8')
ui=(r/'ui.c').read_text('utf8')
wrapper=restore[restore.index('static bool local_copy_current('):]
code=r'''
#define _CRT_SECURE_NO_WARNINGS
#include "restore.h"
#include <assert.h>
#include <errno.h>
#include <fcntl.h>
#include <stdatomic.h>
#include <sys/stat.h>
#include <stdio.h>
#include <string.h>
#ifdef _WIN32
#include <io.h>
#define open _open
#define close _close
#define fdopen _fdopen
#define fileno _fileno
#define fsync _commit
#else
#include <unistd.h>
#endif
#ifndef ENOTSUP
#define ENOTSUP EINVAL
#endif
typedef struct{uint32_t id;char name[256];} ArchiveProfile;
static atomic_uint local_copy_stage;
static bool alive=true,source_ready=true,target_ready=true,fail_pack,wrong_scope,fail_crc,fail_compare,change_target,cancel_after_pack,fail_apply,retain_retry,previous_pending;
static uint64_t epoch=10;static unsigned archive_calls,apply_calls,compare_calls,backup_calls,expected_target,expected_source;
static bool expected_usb;
static char temp_path[420],prev_backup[420],account1[24]="one",account2[24]="two",common[24]="shared",other[24]="other";
static LocalCopyAccount one={.id=0x80000001,.name="Uno",.ready=true,.bytes=3,.root_entry=1,.root_modified=1,.root_created=1,.last_modified=1};
static LocalCopyAccount two={.id=0x80000002,.name="Dos",.ready=true,.bytes=3,.root_entry=2,.root_modified=2,.root_created=2,.last_modified=2};
static uint64_t OSGetTime(void){return ++epoch;}
static bool running(void){return alive;}
static bool disk_path(char *out,size_t cap,const char *mount,const char*name){int n=snprintf(out,cap,"%s/%s",mount,name);return n>0&&(size_t)n<cap;}
static void incident_text(RestoreIncident *i,const char *s){snprintf(i->message,sizeof(i->message),"%s",s);}
void restore_inspect(const char *mount,RestoreIncident *i){(void)mount;*i=(RestoreIncident){.pending=previous_pending};}
bool restore_local_account(const SaveExport *g,LocalCopyAccount *a){
 assert(g->title_id==0x0005000012345678ull&&g->usb==expected_usb);
 if(a->id==one.id){*a=one;return source_ready;}
 if(a->id==two.id){*a=two;return target_ready;}return false;
}
static const char *text(uint32_t id){return id==one.id?account1:account2;}
bool archive_save(FILE *f,const SaveExport *g,const ArchiveProfile *profile,size_t count,bool(*is_running)(void),bool local,const char **err,char *detail,size_t cap){
 (void)err;(void)detail;(void)cap;archive_calls++;
 assert(count==1&&profile[0].id==expected_source&&g->usb==expected_usb&&local&&is_running());
 if(fail_pack)return false;
 fputs(text(expected_source),f);
 if(change_target){if(expected_target==one.id)one.last_modified++;else two.last_modified++;}
 if(cancel_after_pack)alive=false;
 return true;
}
bool backup_read(const char *path,BackupInfo *info,BackupEntry visit,void *ctx){
 (void)visit;(void)ctx;snprintf(temp_path,sizeof(temp_path),"%s",path);
 FILE *f=fopen(path,"rb");assert(f);char s[24]={0};fread(s,1,sizeof(s)-1,f);fclose(f);assert(!strcmp(s,text(expected_source)));
 *info=(BackupInfo){.title_id=0x0005000012345678ull,.count=wrong_scope?2:1,.game_count=1};
 info->profiles[0].id=expected_source;info->profiles[1].id=0;return true;
}
bool backup_verify_game(const char *path,uint64_t t,bool(*run)(void)){(void)path;assert(t==0x0005000012345678ull);return !fail_crc&&run();}
bool restore_compare(const char *p,uint64_t t,bool usb,const RestoreMap *map,size_t count,unsigned *same){
 assert(!strcmp(p,temp_path)&&t==0x0005000012345678ull&&usb==expected_usb&&count==1&&map->source==expected_source&&map->target==expected_source);
 compare_calls++;*same=fail_compare?0:1;return true;
}
bool restore_apply(const char *mount,const char *path,uint64_t t,bool usb,const RestoreMap *map,size_t count,RestoreIncident *incident){
 apply_calls++;assert(count==1&&map->source==expected_source&&map->target==expected_target&&map->source!=map->target);
 assert(t==0x0005000012345678ull&&usb==expected_usb&&!strcmp(path,temp_path)&&compare_calls>0);
 /* Production transaction is mocked here; assert the caller enters it only
    after verification and leaves it with the exact single profile mapping. */
 assert(disk_path(prev_backup,sizeof(prev_backup),mount,"fixture-destination-backup"));
 FILE *backup=fopen(prev_backup,"wb");assert(backup);fputs(text(expected_target),backup);fclose(backup);backup_calls++;
 if(fail_apply){incident->can_retry=retain_retry;return false;}
 char *target=expected_target==one.id?account1:account2;
 strcpy(target,text(expected_source));strcpy(incident->backup,"fixture-destination-backup");return true;
}
''' + wrapper + r'''
static void reset(void){
 alive=source_ready=target_ready=true;fail_pack=wrong_scope=fail_crc=fail_compare=change_target=cancel_after_pack=fail_apply=retain_retry=previous_pending=false;
 archive_calls=apply_calls=compare_calls=backup_calls=0;strcpy(account1,"one");strcpy(account2,"two");one.last_modified=1;two.last_modified=2;temp_path[0]=prev_backup[0]=0;
}
static LocalCopyPlan plan(bool reverse,bool usb){
 expected_source=reverse?two.id:one.id;expected_target=reverse?one.id:two.id;expected_usb=usb;
 return (LocalCopyPlan){.game={.title_id=0x0005000012345678ull,.usb=usb,.game="Synthetic game"},.source=reverse?two:one,.target=reverse?one:two};
}
int main(int argc,char **argv){
 assert(argc==2);const char *mount=argv[1];RestoreIncident incident;LocalCopyPlan p;
 for(unsigned rev=0;rev<2;rev++)for(unsigned usb=0;usb<2;usb++){
   reset();p=plan(rev,usb);assert(restore_local_copy(mount,&p,&incident));
   assert(archive_calls==1&&compare_calls==1&&apply_calls==1&&backup_calls==1&&local_copy_stage==2);
   assert(!strcmp(text(expected_target),rev?"two":"one")&&!strcmp(text(expected_source),rev?"two":"one"));
   struct stat st;assert(stat(temp_path,&st)!=0);char old[24]={0};FILE *f=fopen(prev_backup,"rb");assert(f);fread(old,1,sizeof(old)-1,f);fclose(f);
   assert(!strcmp(old,rev?"one":"two"));remove(prev_backup);
   assert(!strcmp(common,"shared")&&!strcmp(other,"other"));
 }
 for(unsigned fail=0;fail<10;fail++){
   reset();p=plan(false,true);
   switch(fail){
    case 0:p.target=p.source;break;case 1:p.target.id=0;break;
    case 2:source_ready=false;break;case 3:target_ready=false;break;
    case 4:fail_pack=true;break;case 5:wrong_scope=true;break;case 6:fail_crc=true;break;
    case 7:fail_compare=true;break;case 8:change_target=true;break;case 9:cancel_after_pack=true;break;
   }
   assert(!restore_local_copy(mount,&p,&incident)&&apply_calls==0&&!strcmp(account1,"one")&&!strcmp(account2,"two"));
   if(*temp_path){struct stat st;assert(stat(temp_path,&st)!=0);}
 }
 reset();p=plan(false,false);previous_pending=true;assert(!restore_local_copy(mount,&p,&incident)&&archive_calls==0&&apply_calls==0);
 reset();p=plan(false,true);char retry[420];assert(disk_path(retry,sizeof(retry),mount,"creamcloud-restauracion.reintento"));
 FILE *f=fopen(retry,"wb");assert(f);fputs("unrecognized retry",f);fclose(f);
 assert(!restore_local_copy(mount,&p,&incident)&&archive_calls==0&&apply_calls==0);remove(retry);
 reset();p=plan(false,false);fail_apply=retain_retry=true;assert(!restore_local_copy(mount,&p,&incident)&&apply_calls==1&&incident.can_retry);
 struct stat st;assert(!stat(temp_path,&st));remove(temp_path);remove(prev_backup);
 LocalCopyView v={.phase=LOCAL_COPY_SOURCE,.count=2,.game=p.game,.accounts={one,two},.source=LOCAL_COPY_ACCOUNTS,.target=LOCAL_COPY_ACCOUNTS};
 assert(!local_copy_make_plan(&v,&p));assert(local_copy_eligible(&v,0)&&local_copy_eligible(&v,1));
 v.phase=LOCAL_COPY_TARGET;v.source=0;assert(!local_copy_eligible(&v,0)&&local_copy_eligible(&v,1)&&!local_copy_make_plan(&v,&p));
 v.phase=LOCAL_COPY_REVIEW;v.target=0;assert(!local_copy_make_plan(&v,&p));v.target=1;assert(local_copy_make_plan(&v,&p));
 assert(p.source.id==one.id&&p.target.id==two.id);
 puts("Local account copy: both directions/volumes, exact single target, exclusive SD snapshot, verification failures, stale destination, cancellation, prior journal, retry retention, preserved source/common/other profiles and explicit chooser.");
}
'''
with tempfile.TemporaryDirectory(prefix='cc-local-copy-') as tmp:
 p=Path(tmp);(p/'check.c').write_text(code,'utf8')
 if shutil.which('cl'):
  cmd=['cl','/nologo','/std:c11','/experimental:c11atomics','/utf-8','/I'+str(r),'check.c']
 else:cmd=['cc','-std=c11','-D_POSIX_C_SOURCE=200809L','-I',str(r),'check.c','-o','check']
 subprocess.run(cmd,cwd=p,check=True);subprocess.run([str(p/('check.exe' if os.name=='nt' else 'check')),str(p)],cwd=p,check=True)
# Verify the real composition boundary rather than accepting a mock that
# has silently bypassed the established safety infrastructure.
assert 'if (!keep_previous_backup(mount,ctx,&archive,incident))' in restore
assert 'ok=compare_profile(ctx,temp,i,ctx->plan.profiles[i].map.target,false,&same) && same;' in restore
assert 'bool finished = finalize(mount, ctx, journal, committed, ok, incident);' in restore
assert 'restore_local_copy(mount_path,&local_copy_plan,&restore_result)' in drive
assert 'view.transfer.local_copy_painted&&' in main
assert 'same=save_parent.kind==SAVE_PARENT_TRANSFER' in main
assert 'if(view->transfer.page==TRANSFER_LOCAL_COPY)return local_copy_touch(view,x,y);' in ui
assert 'restore_local_account(&local_copy_game,&local_copy_scan[i])' in drive
assert 'view.restore=restore_result;local_copy.success=local_copy_ok' in drive

# Actual asynchronous chooser/confirmation API and production touch hitboxes.
chooser=drive[drive.index('static bool local_copy_focus_valid('):drive.index('static void cloud_copy_text(char *out',drive.index('static bool local_copy_focus_valid('))]
touch=ui[ui.index('enum { LOCAL_COPY_ROWS=4 };'):ui.index('static const Rect cloud_progress_panel=')]
fixture=r'''
#include "drive.h"
#include "ui.h"
#include "localization.h"
#include <assert.h>
#include <stdatomic.h>
#include <stdio.h>
#include <string.h>
static LocalCopyView local_copy;
static LocalCopyAccount local_copy_scan[LOCAL_COPY_ACCOUNTS];
static SaveExport local_copy_game;
static LocalCopyPlan local_copy_plan;
static size_t local_copy_count;
static const char mount_path[]="sd:fixture";
static RestoreIncident restore_result;
static DriveView view;
static bool active,local_copy_ok,allow_start=true;
static atomic_bool cancel;
enum{LOCAL_ACCOUNT_SCAN,LOCAL_ACCOUNT_APPLY};
static unsigned scan_starts,apply_starts,cancel_calls;
const LocalCopyView *drive_local_copy_view(void){return &local_copy;}
static size_t start(int job){if(!allow_start)return false;active=true;if(job==LOCAL_ACCOUNT_SCAN)scan_starts++;else apply_starts++;return true;}
size_t saves_accounts(uint32_t ids[12],char names[12][64]){
 for(unsigned i=0;i<6;i++){ids[i]=0x80000001+i;snprintf(names[i],64,"Fixture %u",i);}
 return 6;
}
void restore_request_cancel(void){cancel_calls++;}
typedef struct{int x,y,w,h;} Rect;
static bool contains(Rect r,int x,int y){return x>=r.x&&x<r.x+r.w&&y>=r.y&&y<r.y+r.h;}
'''+chooser+touch+r'''
static void publish_scan(void){
 active=false;local_copy.count=local_copy_count;
 memcpy(local_copy.accounts,local_copy_scan,sizeof(local_copy_scan));
 local_copy.accounts[0].ready=true;local_copy.accounts[5].ready=true;
 local_copy.phase=LOCAL_COPY_SOURCE;local_copy_first();
}
int main(void){
 SaveExport game={.title_id=0x0005000012345678ull,.usb=true,.game="Fixture"};
 UiView ui={0};ui.transfer.page=TRANSFER_LOCAL_COPY;
 assert(drive_local_copy_begin(&game)&&local_copy.phase==LOCAL_COPY_SCAN&&scan_starts==1&&apply_starts==0);
 assert(!drive_local_copy_confirm()&&!drive_local_copy_choose(0));
 publish_scan();assert(local_copy.focus==0);
 Rect row=local_copy_row(0);
 assert(local_copy_touch(&ui,row.x+2,row.y+2)==UI_LOCAL_COPY_ACCOUNT0);
 assert(drive_local_copy_choose(0)&&local_copy.phase==LOCAL_COPY_TARGET&&local_copy.focus==5&&apply_starts==0);
 assert(!drive_local_copy_choose(0)); /* same account forbidden */
 row=local_copy_row(1);assert(local_copy_touch(&ui,row.x+2,row.y+2)==UI_LOCAL_COPY_ACCOUNT0-5);
 assert(drive_local_copy_choose(5)&&local_copy.phase==LOCAL_COPY_REVIEW&&apply_starts==0);
 assert(local_copy_touch(&ui,local_copy_confirm_box.x+4,local_copy_confirm_box.y+4)==UI_NONE);
 ui.transfer.local_copy_painted=true;
 assert(local_copy_touch(&ui,local_copy_confirm_box.x+4,local_copy_confirm_box.y+4)==UI_LOCAL_COPY_CONFIRM);
 assert(!drive_local_copy_back()&&local_copy.phase==LOCAL_COPY_TARGET&&apply_starts==0);
 assert(drive_local_copy_choose(5)&&drive_local_copy_confirm()&&apply_starts==1&&local_copy.phase==LOCAL_COPY_RUNNING);
 assert(local_copy_plan.source.id==0x80000001&&local_copy_plan.target.id==0x80000006&&local_copy_plan.game.usb);
 assert(!drive_local_copy_back()&&cancel_calls==1&&local_copy.cancel_requested);assert(!drive_local_copy_back()&&cancel_calls==1);
 active=false;local_copy.phase=LOCAL_COPY_RESULT;assert(drive_local_copy_back()&&local_copy.phase==LOCAL_COPY_CLOSED);
 assert(drive_local_copy_begin(&game));publish_scan();drive_local_copy_page(1);assert(local_copy.focus==5);
 assert(drive_local_copy_choose(5)&&local_copy.focus==0&&drive_local_copy_choose(0)&&drive_local_copy_confirm());
 assert(local_copy_plan.source.id==0x80000006&&local_copy_plan.target.id==0x80000001);
 puts("Actual local chooser: asynchronous scan, explicit distinct source/target, controller/touch geometry, unpainted confirm fence, Back and cancel, reverse copy.");
}
'''
with tempfile.TemporaryDirectory(prefix='cc-local-chooser-') as tmp:
 p=Path(tmp);(p/'choose.c').write_text(fixture,'utf8')
 if shutil.which('cl'):
  cmd=['cl','/nologo','/std:c11','/experimental:c11atomics','/utf-8','/I'+str(r),'choose.c','/link','/STACK:16777216']
 else:cmd=['cc','-std=c11','-I',str(r),'choose.c','-o','choose']
 subprocess.run(cmd,cwd=p,check=True);subprocess.run([str(p/('choose.exe' if os.name=='nt' else 'choose'))],cwd=p,check=True)
