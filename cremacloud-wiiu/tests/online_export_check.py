from pathlib import Path
import os,shutil,subprocess,tempfile
root=Path(__file__).resolve().parents[1]
main=(root/'main.c').read_text('utf8')
ui=(root/'ui.c').read_text('utf8')
a=main.index('static int online_stat(');b=main.index('extern uint32_t online_act_init(',a)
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
static atomic_uint online_bytes;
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
"""+main[a:b]+r"""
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
 puts("Bounded verified local copy, recent per-user Dumpling layout, cancellation and source preservation passed.");
}
"""
assert 'online_export_start(mount)' in main and 'online_export_shutdown();' in main
assert 'rename(part,final)==0' in main and 'online_clear_stage(part,0)' in main
assert 'audio_play(view.online_export_phase==ONLINE_OK?SOUND_SUCCESS' in main
modal=(root/'online_export_modal.inc').read_text('utf8')
assert 'if(view->online_exporting)return (' in ui and 'view->online_export_bytes' in modal
with tempfile.TemporaryDirectory() as td:
 p=Path(td);(p/'check.cpp').write_text(cpp,'utf8')
 cmd=['cl','/nologo','/std:c++17','/EHsc','/utf-8','check.cpp'] if shutil.which('cl') else ['c++','-std=c++17','check.cpp','-o','check']
 subprocess.run(cmd,cwd=p,check=True);subprocess.run([str(p/('check.exe' if os.name=='nt' else 'check')),str(p)],cwd=p,check=True)
