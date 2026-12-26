"""Native updater transaction with real host files and injected rename failures."""
from pathlib import Path
import os,shutil,subprocess,tempfile
r=Path(__file__).resolve().parents[1]
m=(r/'main.c').read_text('utf8')
u=(r/'update.c').read_text('utf8')
assert m.index('audio_shutdown();',m.index('    update_shutdown();'))<m.index('update_apply_on_exit();')<m.index('WHBUnmountSdCard();',m.index('update_apply_on_exit();'))
assert m.index('SYSLaunchMenu();',m.index('update_apply_on_exit();'))<m.index('WHBProcShutdown();',m.index('update_apply_on_exit();'))
assert 'RL_GetPathOfRunningExecutable' in u and 'RL_UnmountCurrentRunningBundle' in u
# Retention is only invoked after the swap succeeds, the old exact receipt
# is written and the transaction result is durably recorded.
apply=u[u.index('static int apply_staged_update(void)'):u.index('void update_release_loader(void)')]
assert apply.index('cc_update_swap(&fs')<apply.index('recovery_write_receipt(receipt,&recovery_current)&&result==CC_UPDATE_APPLY_OK')
assert apply.index('recorded=fprintf(')<apply.index('if(recorded&&result==CC_UPDATE_APPLY_OK&&retention_anchor[0])')<apply.index('retain_recovery(&release_catalog')
assert 'retention_anchor[0]=0;' in apply
assert '.CreamCloud-update-%s.ready' in u
assert 'wiiu/apps/cremacloud' not in u
c=r"""
#include <assert.h>
#include <errno.h>
#include <sys/stat.h>
#include "update_transaction.h"
static int calls,fail_at,fail_second,verifies,fail_verify_at;
static bool file(const char *p){struct stat s;return stat(p,&s)==0;}
static bool absent(const char *p){errno=0;struct stat s;return stat(p,&s)!=0 && errno==ENOENT;}
static bool verify(const char *p,void *unused){
    if(++verifies==fail_verify_at)return false;
    FILE *f=fopen(p,"rb");if(!f)return false;
    char x[4]={0};size_t n=fread(x,1,3,f);fclose(f);
    return n==3 && !strcmp(x,unused?(const char *)unused:"new");
}
static int move(const char *a,const char *b){ ++calls;if(calls==fail_at||calls==fail_second)return -1;return rename(a,b); }
static const CcUpdateFs fs={file,absent,verify,move};
static void put(const char *p,const char *s){FILE *f=fopen(p,"wb");assert(f);assert(fwrite(s,1,strlen(s),f)==strlen(s));assert(!fclose(f));}
static void reset(void){remove("current");remove("stage");remove("recovery.wuhb");remove("backup");put("current","old");put("stage","new");calls=fail_at=fail_second=verifies=fail_verify_at=0;}
static void old_at(const char *p){char x[4]={0};FILE *f=fopen(p,"rb");assert(f);assert(fread(x,1,3,f)==3);fclose(f);assert(!strcmp(x,"old"));}
int main(void){
 char p[352];
 assert(cc_update_app_path("/wiiu/apps/Cream_Cloud/Cream_Cloud.wuhb",p,sizeof(p)));
 assert(!strcmp(p,"wiiu/apps/Cream_Cloud/Cream_Cloud.wuhb"));
 assert(cc_update_app_path("wiiu/apps/cremacloud/Cream-Cloud-WiiU-0.9.0.wuhb",p,sizeof(p)));
 assert(cc_update_app_path("sd:/wiiu/apps/Cream Cloud/Cream Cloud.wuhb",p,sizeof(p)));
 assert(!cc_update_app_path("wiiu/apps/../../Cream_Cloud.wuhb",p,sizeof(p)));
 assert(!cc_update_app_path("wiiu/apps/other.wuhb",p,sizeof(p)));
 assert(!cc_update_app_path("wiiu/apps/foo/other.rpx",p,sizeof(p)));
 assert(cc_update_backup_path("wiiu/apps/CreamCloud-Recovery/Previous-ab.wuhb"));
 assert(cc_update_archive_path("wiiu/apps/CreamCloud-Recovery/Previous-ab.wuhb",p,sizeof(p)));
 assert(!strcmp(p,"CreamCloud SD/Recovery/Previous-ab.bak"));
 assert(cc_update_backup_path(p));
 assert(!cc_update_backup_path("CreamCloud SD/Recovery/Previous-ab.wuhb"));
 assert(!cc_update_backup_path("CreamCloud SD/Recovery/Previous-../ab.bak"));
 assert(cc_update_recovery_sibling("wiiu/apps/Cream_Cloud/Cream_Cloud.wuhb",p,p,sizeof(p)));
 assert(!strcmp(p,"wiiu/apps/Cream_Cloud/CreamCloud-Recovery-ab.wuhb"));
 assert(!cc_update_sibling_archive("wiiu/apps/elsewhere/Cream_Cloud.wuhb",p,p,sizeof(p)));
 assert(cc_update_sibling_archive("wiiu/apps/Cream_Cloud/Cream_Cloud.wuhb",p,p,sizeof(p)));
 assert(!strcmp(p,"CreamCloud SD/Recovery/Previous-ab.bak"));
 assert(!cc_update_app_path("wiiu/apps/anything\\Cream_Cloud.wuhb",p,sizeof(p)));
 reset();assert(cc_update_swap(&fs,"current","stage","recovery.wuhb","backup",0)==CC_UPDATE_APPLY_OK);assert(verify("current",0)&&absent("stage")&&absent("recovery.wuhb"));old_at("backup");
 reset();assert(cc_update_hide_backup(&fs,"current","backup",(void*)"old"));old_at("backup");assert(absent("current"));
 reset();put("backup","other");assert(!cc_update_hide_backup(&fs,"current","backup",(void*)"old"));old_at("current");
 reset();fail_at=1;assert(!cc_update_hide_backup(&fs,"current","backup",(void*)"old"));old_at("current");
 reset();assert(!cc_update_hide_backup(&fs,"current","backup",(void*)"not old"));old_at("current");
 reset();fail_verify_at=2;assert(!cc_update_hide_backup(&fs,"current","backup",(void*)"old"));old_at("current");assert(absent("backup"));
 reset();fail_verify_at=2;fail_at=2;assert(!cc_update_hide_backup(&fs,"current","backup",(void*)"old"));old_at("backup");assert(absent("current"));
 reset();put("stage","bad");assert(cc_update_swap(&fs,"current","stage","recovery.wuhb","backup",0)==CC_UPDATE_APPLY_BAD_STAGE);old_at("current");assert(calls==0);
 reset();put("backup","other");assert(cc_update_swap(&fs,"current","stage","recovery.wuhb","backup",0)==CC_UPDATE_APPLY_BAD_STAGE);old_at("current");assert(calls==0);
 reset();fail_at=1;assert(cc_update_swap(&fs,"current","stage","recovery.wuhb","backup",0)==CC_UPDATE_APPLY_MOVE_OLD_FAILED);old_at("current");assert(verify("stage",0));
 reset();fail_at=2;assert(cc_update_swap(&fs,"current","stage","recovery.wuhb","backup",0)==CC_UPDATE_APPLY_ROLLED_BACK);old_at("current");assert(verify("stage",0));
 reset();fail_at=2;fail_second=3;assert(cc_update_swap(&fs,"current","stage","recovery.wuhb","backup",0)==CC_UPDATE_APPLY_RECOVERY_REQUIRED);old_at("recovery.wuhb");assert(verify("stage",0));
 reset();assert(cc_update_swap(&fs,"current","stage","recovery.wuhb","backup",0)==CC_UPDATE_APPLY_OK);
 calls=0;assert(cc_update_swap(&fs,"current","backup","recovery.wuhb","other",(void*)"old")==CC_UPDATE_APPLY_OK);
 old_at("current");assert(verify("other",0)&&absent("backup")&&absent("recovery.wuhb"));remove("other");
 reset();assert(cc_update_swap(&fs,"current","stage","recovery.wuhb","backup",0)==CC_UPDATE_APPLY_OK);
 calls=0;fail_at=2;assert(cc_update_swap(&fs,"current","backup","recovery.wuhb","other",(void*)"old")==CC_UPDATE_APPLY_ROLLED_BACK);
 assert(verify("current",0)&&verify("backup",(void*)"old")&&absent("other"));
 reset();fail_at=3;assert(cc_update_swap(&fs,"current","stage","recovery.wuhb","backup",0)==CC_UPDATE_APPLY_RECOVERY_VISIBLE);old_at("recovery.wuhb");assert(verify("current",0));
 return 0;
}
"""
with tempfile.TemporaryDirectory() as d:
 p=Path(d);(p/'check.c').write_text(c,'utf8')
 exe='check.exe' if os.name=='nt' else 'check'
 cmd=['cl','/nologo','/std:c11','/utf-8','/I'+str(r),'check.c'] if shutil.which('cl') else ['cc','-std=c11','-I',str(r),'check.c','-o',exe]
 subprocess.run(cmd,cwd=p,check=True)
 subprocess.run([str(p/exe)],cwd=p,check=True)
print("Update transaction: restricted running path, verified staging, rollback/recovery and menu lifecycle passed.")
