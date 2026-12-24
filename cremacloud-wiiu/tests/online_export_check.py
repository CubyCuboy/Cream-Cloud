from pathlib import Path
import os,shutil,subprocess,tempfile
root=Path(__file__).resolve().parents[1]
main=(root/'main.c').read_text('utf8')
ui=(root/'ui.c').read_text('utf8')
a=main.index('static int online_stat(');b=main.index('extern uint32_t online_act_init(',a)
c=main.index('static bool prepare_online_export(');d=main.index('static void *online_export_run(',c)
# Real copy/verification/cleanup code compiled against a disposable local
# fixture. No console credentials or actual user files are involved.
cpp=r"""
#include <cassert>
#include <cstdio>
#include <cstring>
#include <cstdint>
#include <cerrno>
#include <sys/stat.h>
#include <atomic>
#include <filesystem>
#include <fstream>
#include <vector>
#include <string>
#include "online_export_state.h"
#ifdef _WIN32
#include <direct.h>
#define mkdir(a,b) _mkdir(a)
#define lstat stat
#ifndef S_ISREG
#define S_ISREG(x) (((x)&_S_IFMT)==_S_IFREG)
#define S_ISDIR(x) (((x)&_S_IFMT)==_S_IFDIR)
#endif
#define rmdir _rmdir
#else
#include <unistd.h>
#endif
using namespace std;
static atomic_bool online_stop;
static atomic_uint online_bytes,online_phase;
static uint64_t mock_time=0x123;
static uint64_t OSGetTime(){return mock_time;}
enum {CC_TX_COULD_NOT_MOUNT_THE_SD_CARD_0693,CC_TX_ONLINE_RESULT_SAVED,
 CC_TX_ONLINE_EXPORT_CANCELLED,CC_TX_COPY_INCOMPLETE_CHECK_FREE_SPACE_ON_SD_0317,
 CC_TX_ONLINE_ACTIVE_UNAVAILABLE,CC_TX_ONLINE_DUMP_MISSING,CC_TX_ONLINE_START_FAILED};
static const char *cc_text(int id){return "synthetic result";}
static unsigned active_calls;static uint32_t last_profile;
static bool prepare_active_account_export(const char *,const char *,uint32_t profile){++active_calls;last_profile=profile;return false;} // no live account access
struct dirent {char d_name[512];};
struct DIR {vector<string> names;size_t pos=0;dirent entry;};
DIR *opendir(const char *p){
 if(!filesystem::is_directory(p))return nullptr;
 DIR *d=new DIR;
 for(auto &x:filesystem::directory_iterator(p))d->names.push_back(x.path().filename().string());
 return d;
}
dirent *readdir(DIR*d){
 if(d->pos>=d->names.size())return nullptr;
 strcpy(d->entry.d_name,d->names[d->pos++].c_str());return &d->entry;
}
void closedir(DIR*d){delete d;}
"""+main[a:b]+main[c:d]+r"""
static void put(const string&p,const string&s){ofstream f(p,ios::binary);f<<s;}
static string read(const string&p){ifstream f(p,ios::binary);return string((istreambuf_iterator<char>(f)),{});}
int main(int argc,char**argv){
 assert(argc==2);
 string dir=filesystem::absolute(argv[1]).generic_string();
 string src=dir+"/synthetic",out=dir+"/stage";
 filesystem::create_directories(src+"/nested");
 put(src+"/file","abcdef");
 put(src+"/nested/other","1234");
 put(src+"/.hidden","ignored");
 size_t rem=64;unsigned entries=8;
 assert(copy_online_entry(src.c_str(),out.c_str(),0,&rem,&entries));
 assert(rem==54&&entries==4&&atomic_load(&online_bytes)==10);
 assert(read(out+"/file")=="abcdef"&&read(out+"/nested/other")=="1234"&&!filesystem::exists(out+"/.hidden"));
 assert(online_verify_copy((src+"/file").c_str(),(out+"/file").c_str()));
 assert(online_verify_tree(src.c_str(),out.c_str(),0));
 put(out+"/file","wrong!");
 assert(!online_verify_copy((src+"/file").c_str(),(out+"/file").c_str()));
 assert(!online_verify_tree(src.c_str(),out.c_str(),0));
 online_clear_stage(out.c_str(),0);
 assert(!filesystem::exists(out)&&read(src+"/file")=="abcdef");
 rem=1;entries=8;
 assert(!copy_online_entry(src.c_str(),out.c_str(),0,&rem,&entries));
 online_clear_stage(out.c_str(),0);assert(!filesystem::exists(out));
 online_stop=true;rem=64;entries=8;
 assert(!copy_online_entry(src.c_str(),out.c_str(),0,&rem,&entries));
 assert(!filesystem::exists(out)&&read(src+"/nested/other")=="1234");
 online_stop=false;entries=0;
 assert(!copy_online_entry(src.c_str(),out.c_str(),0,&rem,&entries));
 string root=dir+"/dumpling/Online Files";
 filesystem::create_directories(root+"/Synthetic user/mlc01/usr");
 put(root+"/otp.bin",string(1024,'x'));put(root+"/seeprom.bin",string(512,'y'));
 char dump[768]={};
 assert(online_find_dump(dir.c_str(),dump,sizeof(dump)));
 put(root+"/seeprom.bin","invalid");
 assert(!online_find_dump(dir.c_str(),dump,sizeof(dump)));
 // Exercise the actual local publish entry point and real output byte count.
 put(root+"/seeprom.bin",string(512,'y'));
 put(root+"/Synthetic user/mlc01/usr/synthetic.txt","abcde");
 filesystem::create_directories(dir+CREAM_CONFIG_DIR);
 OnlineExportReceipt receipt={};
 OnlineExportPlan plan={ONLINE_SCOPE_DUMPLING,0,false,true};
 assert(online_plan_can_start(&plan,false));
 plan.confirmed=false;assert(!online_plan_can_start(&plan,true));plan.confirmed=true;
 plan.manual=true;assert(!online_plan_can_start(&plan,false)&&online_plan_can_start(&plan,true));
 plan.manual=false;
 OnlineExportPlan active={ONLINE_SCOPE_ACTIVE,0x80000001,false,true};
 assert(online_plan_can_start(&active,false));active.profile=0;assert(!online_plan_can_start(&active,true));
 active.profile=0x80000001;
 char notice[256]={};
 atomic_store(&online_bytes,0);
 assert(prepare_online_export(dir.c_str(),&plan,notice,sizeof(notice),&receipt));
 assert(receipt.valid&&!receipt.active_account&&!receipt.manual_export&&receipt.verified_bytes==1541);
 assert(!strcmp(receipt.name,"Online-123"));
 string result=dir+CREAM_CONFIG_DIR+"/Online/"+receipt.name;
 assert(read(result+"/Synthetic user/mlc01/usr/synthetic.txt")=="abcde");
 assert(read(root+"/Synthetic user/mlc01/usr/synthetic.txt")=="abcde");
 // Collision does not replace an existing verified copy.
 atomic_store(&online_bytes,0);
 assert(!prepare_online_export(dir.c_str(),&plan,notice,sizeof(notice),&receipt));
 assert(!receipt.valid&&receipt.verified_bytes==0&&read(result+"/otp.bin")==string(1024,'x'));
 // Cancel cannot publish a new directory or modify either source/previous copy.
 mock_time=0x124;online_stop=true;atomic_store(&online_bytes,0);
 assert(!prepare_online_export(dir.c_str(),&plan,notice,sizeof(notice),&receipt));
 assert(!receipt.valid&&!filesystem::exists(dir+CREAM_CONFIG_DIR+"/Online/Online-124"));
 assert(!filesystem::exists(dir+CREAM_CONFIG_DIR+"/Online/.preparando-124"));
 assert(read(root+"/otp.bin")==string(1024,'x')&&read(result+"/otp.bin")==string(1024,'x'));
 online_stop=false;mock_time=0x125;atomic_store(&online_bytes,0);
 // Even when a valid Dumpling exists, choosing active does not copy it.
 assert(!prepare_online_export(dir.c_str(),&active,notice,sizeof(notice),&receipt));
 assert(active_calls==1&&last_profile==0x80000001&&!receipt.valid);
 assert(!filesystem::exists(dir+CREAM_CONFIG_DIR+"/Online/Online-125"));
 // Missing explicit dump never silently exports active profile.
 put(root+"/seeprom.bin","invalid");mock_time=0x126;
 assert(!prepare_online_export(dir.c_str(),&plan,notice,sizeof(notice),&receipt));
 assert(active_calls==1&&!receipt.valid);
 put(root+"/seeprom.bin",string(512,'y'));mock_time=0x127;plan.manual=true;
 assert(prepare_online_export(dir.c_str(),&plan,notice,sizeof(notice),&receipt)&&receipt.valid&&receipt.manual_export);
 puts("Explicit scope, manual receipt, bounded verified local copy, cancellation and source preservation passed.");
}
"""
assert 'online_export_start(mount,view.online_plan,view.online_sharing)' in main and 'online_export_shutdown();' in main
assert 'rename(part,final)==0' in main and 'online_clear_stage(part,0)' in main
assert 'audio_play(view.online_export_phase==ONLINE_OK?SOUND_SUCCESS' in main
modal=(root/'online_export_modal.inc').read_text('utf8')
assert 'if(view->online_exporting)return (' in ui and 'view->online_export_bytes' in modal
with tempfile.TemporaryDirectory() as td:
 p=Path(td);(p/'check.cpp').write_text(cpp,'utf8')
 cmd=['cl','/nologo','/std:c++17','/EHsc','/utf-8','/I'+str(root),'check.cpp'] if shutil.which('cl') else ['c++','-std=c++17','-I'+str(root),'check.cpp','-o','check']
 subprocess.run(cmd,cwd=p,check=True);subprocess.run([str(p/('check.exe' if os.name=='nt' else 'check')),str(p)],cwd=p,check=True)
