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
static bool active,install_job,boot_marked,auto_job,legacy_result,foreground_seen,offer_dismissed_this_session,recovery_job,recovery_ready,recovery_authorized;
static struct {unsigned count;} release_catalog,worker_catalog;
static char recovery_candidate[768];
static char installed_notes[16384],worker_installed_notes[16384];
static char legacy_name[72],mount_path[256],result_path[448],running_app[352],staged_app[448],policy_paths[2][448],
boot_target[352],boot_backup[448],trial_path[448],boot_marker_path[448],loader_path[352];
static int policy_slot=-1,launch_calls,loader_reads;static UpdateView view;static UpdateOffer offer;
enum { CC_TX_UPDATE_COMMIT_FAILED,CC_TX_UPDATE_RECOVERY_REQUIRED };
static const char *cc_text(int ignored){(void)ignored;return "Commit failed";}
static bool flush_file(FILE *f){return fflush(f)==0;}
static int64_t now=864000;static int64_t update_now(void){return now;}
static bool launch(bool installing){launch_calls++;install_job=installing;return true;}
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
impl=directory+cut("static bool parse_version(","static const char *json_text(")+cut("static int hex_digit(","static bool parse_digest(")+cut("static bool save_policy(","bool update_release_step(")+cut("static void resolve_boot_backup(void)\n{","void update_shutdown(")+cut("const char *update_backup_name(","static int apply_staged_update(")
checks=r"""
int main(void){
 mkdir("sd",0777);mkdir("sd/wiiu",0777);mkdir("sd/wiiu/apps",0777);mkdir("sd/wiiu/apps/Cream_Cloud",0777);mkdir("sd/wiiu/apps/Cream_Cloud/confi",0777);
 update_init("sd");assert(policy.automatic&&!launch_calls&&!loader_reads&&!boot_marked);
 update_startup_poll(false,true);update_startup_poll(true,false);assert(!launch_calls);
 update_startup_poll(true,true);update_startup_poll(true,true);assert(launch_calls==1&&auto_job);
 view.phase=UPDATE_AVAILABLE;strcpy(view.version,"9.8.7");update_defer_prompt();
 assert(!update_take_prompt(false));assert(update_take_prompt(true));assert(!update_take_prompt(true));
 view.downgrade=true;update_defer_prompt();assert(!update_take_prompt(true));view.downgrade=false;
 assert(update_offer_action(UPDATE_OFFER_LATER));update_defer_prompt();assert(!update_take_prompt(true));
 ++now;update_init("sd");assert(policy.snooze_until==0);
 assert(cc_policy_offer(&policy,"9.8.7",now));assert(cc_policy_offer(&policy,"9.8.8",now));
 assert(cc_policy_offer(&policy,"9.8.7",950401));
 strcpy(view.version,"9.8.7");assert(update_offer_action(UPDATE_OFFER_SKIP));update_init("sd");
 assert(!cc_policy_offer(&policy,"9.8.7",1000000));assert(cc_policy_offer(&policy,"9.8.8",now));
 assert(update_set_automatic(false));update_init("sd");assert(!policy.automatic);
 update_startup_poll(true,true);assert(launch_calls==1);
 assert(update_check()&&launch_calls==2&&!auto_job&&!boot_session.offer_pending);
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
print('Startup policy, persistent skip/snooze, manual override, exact boot receipt, legacy and visible recovery passed.')
