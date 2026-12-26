"""Account export choice and offline ZIP allowlist, tested with synthetic records."""
from pathlib import Path
import os,shutil,subprocess,tempfile
root=Path(__file__).resolve().parents[1]
archive=(root/'archive.c').read_text('utf8')
main=(root/'main.c').read_text('utf8')
drive=(root/'drive.c').read_text('utf8')
queue=(root/'send_queue.c').read_text('utf8')
ui=(root/'ui.c').read_text('utf8')
def section(text,start,end):
    a=text.index(start);return text[a:text.index(end,a+1)]
consent=section(main,'} else if(t->page==TRANSFER_ACCOUNT_ONLINE){','} else if (t->page == TRANSFER_TARGETS)')
actions=section(main,'} else if (t->page == TRANSFER_ACTIONS) {','} else if(t->page==TRANSFER_ACCOUNT_ONLINE)')
assert 'ACCOUNT_ONLINE_UNDECIDED' in actions and 'TRANSFER_ACCOUNT_ONLINE' in actions
assert 'enqueue_save(' not in actions and 'drive_upload_accounts(' not in actions
assert 'choose&&t->account&&account_online_valid(t->account_online)' in consent
assert 'if(!account_scope_valid(t))' in consent
assert 'enqueue_save(sd,true)' in consent and 'enqueue_save(sd,false)' in consent
assert 'drive_upload_accounts(view.account_selected,t->all,' in consent
assert 't->selection?view.marked_games:NULL,t->account_online' in consent
assert 't->action=1;t->account_online=ACCOUNT_ONLINE_UNDECIDED;t->page=TRANSFER_ACCOUNT_ONLINE;' in main
assert 'account_scope_count=count,.account_scope_selection=view.account_selected' in main
assert '!memcmp(ids,t->account_scope_ids,count*sizeof(*ids))' in main
assert 'if(!account_online_valid(online))' in queue and 'slot->account_online = online;' in queue
assert 'batch->account_network,batch->account_online' in queue
assert 'if(!account_online_valid(online))return false;' in drive
assert 'console_upload.account_online = online;' in drive
assert 'console_upload.network,console_upload.account_online' in drive
assert 'ACCOUNT_ONLINE_INCLUDE?"Online.zip":"Profile.zip"' in drive
assert 'if(!account_online_valid(online))' in archive
assert 'online==ACCOUNT_ONLINE_INCLUDE ?' in archive
assert 'archive_public_account(zip,sd_mount,accounts,count,running,local_copy,error)' in archive
assert 'contains(account_offline_card,x,y)' in ui and 'contains(account_online_card,x,y)' in ui
public=section(archive,'static bool archive_public_account(','bool archive_account(FILE')
for forbidden in ['read_console_pair','Mocha_ReadOTP','Mocha_SEEPROMRead','add_sd_dir','add_dir(','add_file(','common.dat','unpack_online','store_online','CERT_ROOT']:
    assert forbidden not in public
assert 'archive_dumpling_root(mount,dumpling,false,true)' in public
assert 'mbedtls_platform_zeroize(raw,ACCOUNT_PUBLIC_INPUT_MAX)' in public
# Execute real parser and writer orchestration on synthetic records. Mock only
# FS and PNG read; collect the actual entries passed to the ZIP writer.
code=r"""
#include "account_export_choice.h"
#include <assert.h>
#include <stdlib.h>
typedef struct {uint32_t id;char name[256];} ArchiveProfile;
typedef struct {const char *error;bool (*running)(void);}Writer;
static Writer writer;
static char synthetic[4096];
static unsigned writes,profiles,manifests,portraits,fallback_reads;
static bool use_sd,running=true,bad;
static bool run(void){return running;}
static bool alive(Writer *w){if(!w->running())w->error="cancelled";return !w->error;}
static bool start_archive(Writer *w,FILE *f,bool (*run)(void),bool local,const char **err){
 (void)f;(void)local;(void)err;w->error=NULL;w->running=run;writes=profiles=manifests=portraits=fallback_reads=0;return true;
}
static void make_source(uint32_t id){
 char name[45]={0},data[193]={0};
 memset(name,'0',44);memcpy(name,"0043007500620079",16);
 memset(data,'a',192);
 snprintf(synthetic,sizeof(synthetic),"AccountInstance_20120705\r\nPersistentId=%08x\r\nMiiName=%s\r\nMiiData=%s\r\nAccountId=SENSITIVE_ID\r\nPasswordCache=SENSITIVE_PASSWORD\r\nUuid=SENSITIVE_UUID\r\nPrincipalId=99\r\nEmailAddress=PRIVATE\r\n",
 (unsigned)id,name,data);
}
static size_t read_public_account_source(Writer *w,const char *path,char *raw){
 (void)w;
 if(use_sd)return 0;
 assert(strstr(path,"/account.dat"));
 unsigned id=0;
 assert(sscanf(path,"/vol/storage_mlc01/usr/save/system/act/%x/account.dat",&id)==1);
 make_source(bad?0x8000ffff:id);
 memcpy(raw,synthetic,strlen(synthetic));return strlen(synthetic);
}
static bool archive_dumpling_root(const char *mount,char out[360],bool pair,bool mlc){
 (void)mount;assert(!pair&&mlc);strcpy(out,"synthetic");return true;
}
static size_t read_public_account_sd(Writer *w,const char *root,uint32_t id,char *raw){
 (void)w;assert(!strcmp(root,"synthetic"));++fallback_reads;
 make_source(bad?0x8000ffff:id);memcpy(raw,synthetic,strlen(synthetic));return strlen(synthetic);
}
static void mbedtls_platform_zeroize(void *p,size_t n){memset(p,0,n);}
static void archive_component(char *out,size_t n,const char *name){snprintf(out,n,"%s",name);}
static void add_public_portrait(Writer *w,uint32_t id,const char *folder){
 (void)w;(void)id;assert(strstr(folder,"mlc01/usr/save/system/act/"));++portraits;
}
static bool add_memory_file(Writer *w,const char *path,const void *data,size_t n){
 assert(alive(w));char content[4097]={0};assert(n<sizeof(content));memcpy(content,data,n);
 assert(!strstr(content,"SENSITIVE")&&!strstr(content,"PRIVATE")&&!strstr(content,"PrincipalId"));
 assert(!strstr(content,"PasswordCache")&&!strstr(content,"AccountId")&&!strstr(content,"Uuid"));
 if(!strcmp(path,"creamcloud-account.json")){
    assert(strstr(content,"\"network\": \"offline\""));
    assert(strstr(content,"\"appearanceOnly\": true"));
    assert(strstr(content,"\"hasOtp\": false")&&strstr(content,"\"hasSeeprom\": false")&&strstr(content,"\"hasCerts\": false"));++manifests;
 }else{
    assert(strstr(path,"mlc01/usr/save/system/act/")&&strstr(path,"/account.dat"));
    assert(strstr(content,"AccountInstance_20120705\nPersistentId=")&&strstr(content,"\nMiiName=")&&strstr(content,"\nMiiData="));++profiles;
 }
 ++writes;return true;
}
static bool close_archive(Writer *w,const char **err){*err=w->error;return !w->error;}
"""+public+r"""
int main(void){
 assert(!account_online_valid(ACCOUNT_ONLINE_UNDECIDED));
 assert(account_online_valid(ACCOUNT_ONLINE_EXCLUDE)&&account_online_valid(ACCOUNT_ONLINE_INCLUDE));
 assert(!account_online_valid((AccountOnlineChoice)99));
 char record[ACCOUNT_PUBLIC_RECORD_MAX];size_t n=0;
 make_source(0x80000001);
 assert(account_public_record(synthetic,strlen(synthetic),0x80000001,record,&n));
 assert(n==strlen(record)&&!strstr(record,"SENSITIVE")&&!strstr(record,"PRIVATE"));
 assert(!account_public_record(synthetic,strlen(synthetic),0x80000002,record,&n)&&!n);
 assert(!account_public_record(synthetic,strlen(synthetic)+1,0x80000001,record,&n));
 strcat(synthetic,"PersistentId=80000001\n");
 assert(!account_public_record(synthetic,strlen(synthetic),0x80000001,record,&n));
 make_source(0x80000001);strcat(synthetic,"MiiData=a\n");
 assert(!account_public_record(synthetic,strlen(synthetic),0x80000001,record,&n));
 make_source(0x80000001);
 char *q=strstr(synthetic,"MiiData=")+8;memset(q,'0',192);
 assert(!account_public_record(synthetic,strlen(synthetic),0x80000001,record,&n));
 make_source(0x80000001);q=strstr(synthetic,"MiiName=")+8;memcpy(q,"0001",4);
 assert(!account_public_record(synthetic,strlen(synthetic),0x80000001,record,&n));
 const char *error=NULL; ArchiveProfile accounts[2]={{0x80000001,"Cuby"},{0x80000002,"Synthetic"}};
 assert(archive_public_account(NULL,"mock",accounts,2,run,true,&error)&&!error);
 assert(writes==3&&profiles==2&&manifests==1&&portraits==2&&fallback_reads==0);
 use_sd=true;assert(archive_public_account(NULL,"mock",accounts,2,run,false,&error));
 assert(writes==3&&profiles==2&&fallback_reads==2);
 bad=true;assert(!archive_public_account(NULL,"mock",accounts,2,run,true,&error)&&error);
 assert(!writes&&!portraits);
 bad=false;running=false;assert(!archive_public_account(NULL,"mock",accounts,2,run,true,&error)&&error&&!writes);
 puts("Explicit choice and sanitized multi-profile export: no online secrets, identity mismatch, duplicates, malformed data, cancel and SD fallback checked.");
}
"""
with tempfile.TemporaryDirectory() as d:
 p=Path(d);(p/'check.c').write_text(code,'utf8');cl=shutil.which('cl')
 cmd=['cl','/nologo','/std:c11','/utf-8','/I'+str(root),'check.c'] if cl else ['cc','-std=c11','-I'+str(root),'check.c','-o','check']
 subprocess.run(cmd,cwd=p,check=True)
 subprocess.run([str(p/('check.exe' if os.name=='nt' else 'check'))],cwd=p,check=True)
