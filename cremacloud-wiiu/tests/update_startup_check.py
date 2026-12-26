"""Run shipping auto-offer policy and post-install receipt logic against real temporary files.
No HTTP, console, real card, or loader. The simulated loader supplies only a local filename."""
from pathlib import Path
import os,shutil,subprocess,tempfile
r=Path(__file__).resolve().parents[1];s=(r/'update.c').read_text('utf-8')
def cut(a,b):
 start=s.index(a);return s[start:s.index(b,start)]
header=r"""
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <stdbool.h>
#include <string.h>
#include <errno.h>
#include <sys/stat.h>
#include "update.h"
#include "update_transaction.h"
#include "cream_paths.h"
#ifdef _WIN32
#include <direct.h>
#include <io.h>
#define mkdir(p,m) _mkdir(p)
#include <windows.h>
struct dirent {char d_name[MAX_PATH];};
typedef struct {HANDLE h;WIN32_FIND_DATAA d;bool first;struct dirent item;} DIR;
static DIR *opendir(const char *p){
    char pat[768];snprintf(pat,sizeof(pat),"%s/*",p);DIR *dir=(DIR*)calloc(1,sizeof(DIR));
    if(!dir)return NULL;dir->h=FindFirstFileA(pat,&dir->d);if(dir->h==INVALID_HANDLE_VALUE){free(dir);return NULL;}
    dir->first=true;return dir;
}
static struct dirent *readdir(DIR *dir){
    if(dir->first)dir->first=false;else if(!FindNextFileA(dir->h,&dir->d))return NULL;
    snprintf(dir->item.d_name,sizeof(dir->item.d_name),"%s",dir->d.cFileName);return &dir->item;
}
static void closedir(DIR *dir){FindClose(dir->h);free(dir);}
#undef S_ISDIR
#define S_ISDIR(m) (((m)&_S_IFMT)==_S_IFDIR)
#else
#include <dirent.h>
#endif
typedef struct {unsigned part[4];} Version;
typedef struct{unsigned tag;char version[32];} UpdateOffer;
static CcUpdatePolicy policy;static CcUpdateSession boot_session;
static bool active,install_job,boot_marked,auto_job,legacy_result,foreground_seen,recovery_job,recovery_ready,recovery_authorized;
static bool background_download,ready_screen,ready_prompt,ready_probe_pending,ready_probe_job,apply_authorized;
static char ready_paths[2][448];
typedef struct {char *data;size_t length,capacity;bool overflow;} Metadata;static Metadata signed_catalog;
bool update_ready_available(void){return false;}
static struct {unsigned count;} release_catalog,worker_catalog;
static struct {uint32_t sequence;} manifest_floor;static uint32_t release_catalog_sequence;
static UpdateView worker_view;
static UpdateOffer worker_offer;
static bool worker_maintenance,retention_discover,launch_ok=true,canceled,finished;
static unsigned manifest_loads;static void manifest_floor_load(const char *mount){assert(mount);manifest_loads++;}
static unsigned worker_phase,worker_progress,worker_received;
static uint64_t worker_retry_ms,download_start_ms,mono;
static int64_t policy_last_flush;
static int thread;
#define atomic_load(ptr) (*(ptr))
#define atomic_store(ptr,value) (*(ptr)=(value))
#define pthread_join(t,p) ((void)(t),(void)(p))
#define OSGetSystemTime() mono
#define OSTicksToMilliseconds(x) (x)
static uint64_t update_ms(void){return mono;}
static void resolve_boot_backup(void);
static void clear_metadata_cache(void){}
static char recovery_candidate[768];
static char installed_notes[16384],worker_installed_notes[16384];
static char legacy_name[72],mount_path[256],result_path[448],running_app[352],staged_app[448],policy_paths[2][448],
boot_target[352],boot_backup[448],trial_path[448],boot_marker_path[448],loader_path[352];
static int policy_slot=-1,launch_calls,loader_reads;static UpdateView view;static UpdateOffer offer;
enum { CC_TX_UPDATE_COMMIT_FAILED,CC_TX_UPDATE_RECOVERY_REQUIRED };
static const char *cc_text(int ignored){(void)ignored;return "Commit failed";}
static bool flush_file(FILE *f){return fflush(f)==0;}
static int64_t now=864000;static int64_t update_now(void){return now;}
static bool launch(bool installing){
    launch_calls++;install_job=installing;active=launch_ok;canceled=finished=false;worker_retry_ms=0;
    if(active&&!auto_job)view=(UpdateView){.phase=UPDATE_CHECKING};
    return active;
}
static bool loader_destination(void){
 ++loader_reads;if(!loader_path[0])return false;snprintf(running_app,sizeof(running_app),"%s",loader_path);return true;
}
static bool apply_file(const char *path){struct stat st;return stat(path,&st)==0&&!S_ISDIR(st.st_mode);}
static bool apply_absent(const char *p){struct stat st;return stat(p,&st)!=0 && errno==ENOENT;}
static int probe_path(const char *p,struct stat *st){return stat(p,st);}
static void put(const char *p,const char *text){FILE *f=fopen(p,"wb");assert(f);fputs(text,f);assert(fclose(f)==0);}
"""
archive=(r/'update_recovery_archive.inc').read_text('utf-8')
directory=archive[:archive.index('static bool recovery_receipt')]
impl=directory+cut("static bool parse_version(","static const char *json_text(")+cut("static int hex_digit(","static bool parse_digest(")+cut("static bool save_policy(","bool update_notice_select(")+cut("bool update_set_automatic(","bool update_release_step(")+cut("bool update_tick(void)\n{","/* Deterministic archive mapping")+cut("static void resolve_boot_backup(void)\n{","void update_shutdown(")+cut("const char *update_backup_name(","static int apply_staged_update(")
checks=r"""
static void complete(UpdatePhase phase,const char *version,uint64_t at){
    assert(active);mono=at;worker_view=(UpdateView){.phase=phase,.release_count=1};
    worker_catalog.count=1;
    snprintf(worker_view.version,sizeof(worker_view.version),"%s",version);
    strcpy(worker_view.notes,"verified synthetic notes");
    if(phase==UPDATE_ERROR)strcpy(worker_view.status,"synthetic failure");
    worker_offer=(UpdateOffer){0};finished=true;update_tick();assert(!active);
}
int main(void){
 mkdir("sd",0777);mkdir("sd/wiiu",0777);mkdir("sd/wiiu/apps",0777);mkdir("sd/wiiu/apps/Cream_Cloud",0777);mkdir("sd/wiiu/apps/Cream_Cloud/confi",0777);
 retention_discover=true;update_init("sd");assert(policy.automatic&&!launch_calls&&!loader_reads&&!boot_marked&&!retention_discover&&manifest_loads==1);
 update_startup_poll(false,true,1000);update_startup_poll(true,false,1000);assert(!launch_calls);
 update_startup_poll(true,true,1000);update_startup_poll(true,true,1001);assert(launch_calls==1&&auto_job&&active);
 assert(view.phase==UPDATE_IDLE); /* no visible state overwritten for an idle probe */
 complete(UPDATE_AVAILABLE,"9.8.7",1100);
 assert(policy.notice_count==1&&!strcmp(policy.notices[0].version,"9.8.7")&&update_notice_visible(policy.notices));
 bool resumed=false;char toast[32];
 assert(!update_take_notice_toast(toast));
 assert(!update_take_prompt(false,&resumed));assert(update_take_prompt(true,&resumed)&&!resumed);
 assert(!update_take_prompt(true,&resumed));
 update_defer_prompt();assert(update_take_prompt(true,&resumed)&&resumed);
 assert(update_offer_action(UPDATE_OFFER_LATER));update_defer_prompt();assert(!update_take_prompt(true,&resumed));
 update_startup_poll(true,true,31099);assert(launch_calls==1);
 update_startup_poll(true,true,31100);assert(launch_calls==2&&active);
 complete(UPDATE_AVAILABLE,"9.8.7",31200);assert(!update_take_prompt(true,&resumed)&&policy.notice_count==1);
 update_startup_poll(true,true,61200);assert(launch_calls==3);
 complete(UPDATE_AVAILABLE,"9.8.7-fix2",61300);assert(!update_take_prompt(true,&resumed)&&policy.notice_count==2);
 assert(update_take_notice_toast(toast)&&!strcmp(toast,"9.8.7-fix2")&&!update_take_notice_toast(toast));
 update_startup_poll(true,true,91300);assert(launch_calls==4);
 complete(UPDATE_ERROR,"",91400);assert(view.phase==UPDATE_AVAILABLE&&!strcmp(view.version,"9.8.7-fix2"));
 update_startup_poll(true,true,151399);assert(launch_calls==4);
 update_startup_poll(true,true,151400);assert(launch_calls==5&&active);
 worker_retry_ms=600000;complete(UPDATE_ERROR,"",151500);
 update_startup_poll(true,true,751499);assert(launch_calls==5);
 update_startup_poll(true,true,751500);assert(launch_calls==6);
 update_background_pause(true);assert(canceled);
 complete(UPDATE_IDLE,"",751600);assert(view.phase==UPDATE_AVAILABLE);
 update_startup_poll(true,true,781600);assert(launch_calls==7);
 assert(update_promote_background()&&!auto_job&&view.phase==UPDATE_CHECKING);
 complete(UPDATE_AVAILABLE,"9.8.8",781700);assert(!update_take_prompt(true,&resumed));
 ++now;update_init("sd");assert(policy.snooze_until>now&&!strcmp(policy.snoozed,"9.8.7"));
 assert(!cc_policy_offer(&policy,"9.8.7",now));assert(cc_policy_offer(&policy,"9.8.8",now));
 assert(policy.notice_count==3&&update_notice_flag("9.8.8",CC_UPDATE_NOTICE_READ,true));
 assert(update_set_notification_popups(false));update_init("sd");assert(policy.notice_count==3&&!policy.popups&&(policy.notices[2].flags&CC_UPDATE_NOTICE_READ));
 assert(update_set_notification_popups(true));assert(update_notice_flag("9.8.7-fix2",CC_UPDATE_NOTICE_DISMISSED,true));
 update_init("sd");assert(policy.popups&&!update_notice_visible(policy.notices+1));
 strcpy(view.version,"9.8.7");assert(update_offer_action(UPDATE_OFFER_SKIP));update_init("sd");
 assert(!cc_policy_offer(&policy,"9.8.7",1000000));assert(cc_policy_offer(&policy,"9.8.8",now));
 assert(update_set_automatic(false));update_init("sd");assert(!policy.automatic);
 update_startup_poll(true,true,900000);assert(launch_calls==7);
 assert(update_check()&&launch_calls==8&&!auto_job&&!boot_session.offer_pending);
 complete(UPDATE_CURRENT,CREAM_UPDATE_VERSION,900100);
 /* Popup preference does not stop metadata nor erase important center records. */
 assert(update_set_automatic(true)&&update_set_notification_popups(false));
 int prior=launch_calls;update_startup_poll(true,true,930100);assert(launch_calls==prior+1&&auto_job);
 complete(UPDATE_AVAILABLE,"9.8.9",930200);assert(policy.notice_count==4&&update_notice_visible(policy.notices+3)&&!update_take_prompt(true,&resumed));
 assert(!update_take_notice_toast(toast));
 assert(update_set_automatic(false)&&update_set_notification_popups(true));
 /* A record already persisted from an earlier run must still get the initial
    offer on next launch. Opening, snoozing, disabling and dismissal stay exact. */
 assert(update_notice_flag("9.8.9",CC_UPDATE_NOTICE_READ,true));
 update_init("sd");assert(update_set_automatic(true));
 update_startup_poll(true,true,950000);assert(active);complete(UPDATE_AVAILABLE,"9.8.9",950100);
 assert(policy.notice_count==4&&update_take_prompt(true,&resumed)&&!resumed&&!update_take_notice_toast(toast));
 assert(update_offer_action(UPDATE_OFFER_LATER));
 update_init("sd");update_startup_poll(true,true,980100);assert(active);complete(UPDATE_AVAILABLE,"9.8.9",980200);
 assert(!update_take_prompt(true,&resumed)&&!update_take_notice_toast(toast)&&policy.notice_count==4);
 /* If the owner leaves Home before the first check finishes, only a center
    record and its one transient notice appear. */
 update_init("sd");update_startup_poll(true,true,1010200);assert(active);update_startup_abandon();
 complete(UPDATE_AVAILABLE,"9.8.10",1010300);
 assert(!update_take_prompt(true,&resumed)&&update_take_notice_toast(toast)&&!strcmp(toast,"9.8.10")&&policy.notice_count==5);
 assert(!update_take_notice_toast(toast));
 /* A successful startup with no update resolves the initial window too. */
 update_init("sd");update_startup_poll(true,true,1040300);assert(active);complete(UPDATE_CURRENT,CREAM_UPDATE_VERSION,1040400);
 assert(!update_take_prompt(true,&resumed)&&!update_take_notice_toast(toast));
 update_startup_poll(true,true,1070400);assert(active);complete(UPDATE_AVAILABLE,"9.8.11",1070500);
 assert(!update_take_prompt(true,&resumed)&&update_take_notice_toast(toast)&&!strcmp(toast,"9.8.11"));
 assert(update_set_automatic(false));
 /* Foreground failure is a real error, retaining the last authenticated
    catalog for an explicit exact-version request; never resurrect a catalog
    whose durable sequence was advanced before a cancelled probe. */
 update_init("sd");manifest_floor.sequence=3;assert(update_check());
 complete(UPDATE_AVAILABLE,"9.8.11",1100000);assert(release_catalog.count==1&&release_catalog_sequence==3);
 assert(update_check());complete(UPDATE_ERROR,"",1100100);
 assert(view.phase==UPDATE_ERROR&&!view.release_count&&release_catalog.count==1&&release_catalog_sequence==3&&!offer.version[0]);
 assert(update_check());complete(UPDATE_AVAILABLE,"9.8.11",1100200);
 assert(update_set_automatic(true));update_startup_poll(true,true,1130200);assert(active&&auto_job);
 manifest_floor.sequence=4;update_background_pause(true);complete(UPDATE_IDLE,"",1130300);
 assert(view.phase==UPDATE_IDLE&&!release_catalog.count&&!release_catalog_sequence&&!offer.version[0]);
 assert(update_set_automatic(false));
 FILE *old=tmpfile();assert(old);fputs("CCUP1 5 1 100 0\n\n\n\nEND\n",old);rewind(old);CcUpdatePolicy migrated;
 assert(cc_policy_decode(old,&migrated)&&migrated.automatic&&migrated.popups&&!migrated.notice_count);fclose(old);
 /* Failed starts also back off; deadlines saturate safely and never wrap. */
 CcUpdateSession schedule={0};CcUpdatePolicy enabled=cc_policy_defaults();
 uint64_t t=1;
 for(unsigned k=0;k<12;++k){
    assert(cc_policy_start(&schedule,&enabled,true,true,t));
    cc_policy_finished(&schedule,t,CC_UPDATE_CHECK_FAILED,0);
    assert(schedule.next_check_ms>t&&schedule.next_check_ms-t<=CC_UPDATE_BACKOFF_MAX_MS);
    t=schedule.next_check_ms;
 }
 assert(schedule.next_check_ms-t==0&&schedule.failures==6);
 assert(cc_policy_start(&schedule,&enabled,true,true,t));
 cc_policy_finished(&schedule,t,CC_UPDATE_CHECK_OK,0);
 assert(!schedule.failures&&schedule.next_check_ms-t==CC_UPDATE_POLL_MS);
 assert(cc_update_deadline(UINT64_MAX-10,100)==UINT64_MAX);
 /* Simulate a power cut while the inactive slot is being written. */
 put(policy_paths[policy_slot^1],"CCUP1 999 1 1 0\n\n");update_init("sd");assert(!policy.automatic);
 /* Exact installed path + expected version + backup + displayed frame. */
 mkdir("sd/wiiu/apps/CreamCloud-Recovery",0777);
 put("sd/wiiu/apps/CreamCloud-Recovery/Previous-ab.wuhb","WUHB previous");
 put(trial_path,CREAM_UPDATE_VERSION "\nwiiu/apps/Cream_Cloud/Cream_Cloud.wuhb\nwiiu/apps/CreamCloud-Recovery/Previous-ab.wuhb\nEND\n");
 update_init("sd");assert(!update_boot_verified()&&!*running_app&&!loader_reads);
 strcpy(loader_path,"sd/wiiu/apps/elsewhere/Cream_Cloud.wuhb");update_mark_foreground_ready();assert(!update_boot_verified()&&apply_absent(boot_marker_path));
 update_init("sd");strcpy(loader_path,"sd/wiiu/apps/Cream_Cloud/Cream_Cloud.wuhb");update_mark_foreground_ready();
 assert(update_boot_verified()&&apply_file(boot_marker_path));assert(!strcmp(update_backup_name(),"wiiu/apps/CreamCloud-Recovery/Previous-ab.wuhb"));
 /* Simulate power loss immediately after migrating the payload, with the old
    journal untouched. A restart finds the hidden archive instead. */
 char archive_dir[352];assert(recovery_directory(archive_dir));
 assert(rename("sd/wiiu/apps/CreamCloud-Recovery/Previous-ab.wuhb","sd/CreamCloud SD/Recovery/Previous-ab.bak")==0);
 update_init("sd");update_mark_foreground_ready();
 assert(update_boot_verified()&&!strcmp(update_backup_name(),"CreamCloud SD/Recovery/Previous-ab.bak"));
 put(trial_path,"99.3.0\nwiiu/apps/Cream_Cloud/Cream_Cloud.wuhb\nwiiu/apps/CreamCloud-Recovery/Previous-ab.wuhb\nEND\n");
 update_init("sd");assert(!boot_target[0]&&!boot_marked);
 /* A legacy receipt alone cannot establish a known backup. Offer only a
    unique WUHB beside the current binary; no visible copy until confirmation. */
 remove(trial_path);remove(boot_marker_path);put(result_path,"1 " CREAM_UPDATE_VERSION "\n");
 put("sd/wiiu/apps/Cream_Cloud/.CreamCloud-previous-1122.bak","WUHB previous");
 update_init("sd");assert(!boot_backup[0]);update_find_legacy_backup();assert(!legacy_name[0]);
 update_mark_foreground_ready();update_find_legacy_backup();assert(!strcmp(legacy_name,".CreamCloud-previous-1122.bak"));
 put("sd/wiiu/apps/Cream_Cloud/.CreamCloud-previous-1234.bak","WUHB other");assert(!update_enable_legacy_backup());
 assert(apply_file("sd/wiiu/apps/Cream_Cloud/.CreamCloud-previous-1122.bak"));
 remove("sd/wiiu/apps/Cream_Cloud/.CreamCloud-previous-1234.bak");update_find_legacy_backup();
 put("sd/wiiu/apps/CreamCloud-Recovery/Previous-1122.wuhb","do not overwrite");assert(!update_enable_legacy_backup());remove("sd/wiiu/apps/CreamCloud-Recovery/Previous-1122.wuhb");
 update_find_legacy_backup();assert(update_enable_legacy_backup());assert(boot_marked&&apply_file("sd/CreamCloud SD/Recovery/Previous-1122.bak"));
 update_init("sd");update_mark_foreground_ready();assert(boot_marked);assert(!strcmp(boot_backup,"CreamCloud SD/Recovery/Previous-1122.bak"));
 char other[448];assert(cc_update_recovery_sibling(boot_target,boot_backup,other,sizeof(other)));
 assert(!strcmp(other,"wiiu/apps/Cream_Cloud/CreamCloud-Recovery-1122.wuhb"));
 assert(!cc_update_recovery_sibling("wiiu/apps/../X",boot_backup,other,sizeof(other)));
 assert(!cc_update_backup_path("wiiu/apps/CreamCloud-Recovery/Previous-../evil.wuhb"));return 0;
}
"""
with tempfile.TemporaryDirectory() as td:
 d=Path(td);(d/'check.c').write_text(header+impl+checks,'utf-8');exe='check.exe' if os.name=='nt' else 'check'
 cmd=['cl','/nologo','/std:c11','/utf-8','/I'+str(r),'check.c'] if shutil.which('cl') else ['cc','-std=c11','-I',str(r),'check.c','-o',exe]
 subprocess.run(cmd,cwd=d,check=True);subprocess.run([str(d/exe)],cwd=d,check=True)
print('Startup policy: 30-second idle cadence, joined worker, backoff, exact-version notice, manual override and recovery receipts passed.')
