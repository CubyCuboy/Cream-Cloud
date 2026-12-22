from pathlib import Path
src=Path(__file__).resolve().parents[1]
r=(src/'restore.c').read_text(encoding='utf8')
u=(src/'ui.c').read_text(encoding='utf8')
def part(s,a,b):
 i=s.index(a)
 return s[i:s.index(b,i)]
cpp=r'''
#include <string>
#include <map>
#include <cassert>
#include <cstdio>
#include <cstring>
#include <vector>
#include <cstdint>
using std::string;
enum {FS_STATUS_OK=0,FS_STATUS_END=-2,FS_STATUS_NOT_FOUND=-6,FS_STATUS_ACCESS_ERROR=-9,FS_STATUS_EXISTS=-5,FS_ERROR_FLAG_ALL=0,FS_STAT_LINK=4,FS_STAT_DIRECTORY=2,RESTORE_PATH=680,JOURNAL_MAGIC=123};
struct Context{int fs,cmd,flush_client;struct{unsigned magic=123,job=100,count=1;struct{struct{unsigned target=0x8000000a;}map;bool existed;unsigned created,modified;}profiles[1];}plan;char base[180]="usb/user";};
struct FSStat{int flags;unsigned created,modified;};
struct FSDirectoryEntry{char name[256];FSStat info;};
struct FSDirectoryHandle{std::vector<string> items;size_t i=0;};
std::map<string,string> files;
int countdown=-1;
bool fail(){return countdown--==0;}
int FSGetStat(int*,int*,const char *p,FSStat *out,int){
 if(!files.count(p))return -6;
 *out={files[p]=="dir"?2:0,1,2};return 0;
}
int FSOpenDir(int*,int*,const char*p,FSDirectoryHandle *h,int){
 if(!files.count(p)||files[p]!="dir")return -6;
 string prefix=string(p)+"/";
 for(auto& it:files) if(it.first.find(prefix)==0&&it.first.find('/',prefix.size())==string::npos)
   h->items.push_back(it.first.substr(prefix.size()));
 return 0;
}
int FSReadDir(int*,int*,FSDirectoryHandle& h,FSDirectoryEntry *e,int){
 if(h.i>=h.items.size())return -2;
 strcpy(e->name,h.items[h.i++].c_str());e->info.flags=0;return 0;}
void FSCloseDir(int*,int*,FSDirectoryHandle&,int){}
int FSAMakeDir(int,const char*p,int){if(fail()||files.count(p))return -9;files[p]="dir";return 0;}
int FSRemove(int*,int*,const char*p,int){
 if(fail())return -9;
 for(auto& it:files) if(it.first.find(string(p)+"/")==0)return -9;
 return files.erase(p)?0:-6;}
int FSRename(int*,int*,const char*a,const char*b,int){
 if(fail()||files.count(b)||!files.count(a))return -9;
 auto copy=files;
 for(auto& it:copy)if(it.first==a||it.first.find(string(a)+"/")==0){
 files[string(b)+it.first.substr(strlen(a))]=it.second;files.erase(it.first);}
 return 0;}
'''
cpp+=part(r,'static void destination(','static bool make_directory(')
cpp+=part(r,'static bool rename_directory(','static bool persist(')
cpp+=part(r,'static int move_children(','static bool return_to_previous(')
cpp+='''
int publish(Context* ctx){
 size_t i=0;auto profiles=&ctx->plan.profiles[0].map;unsigned failed_id;const char *step;int code;
''' +part(r[r.index('atomic_store(&progress, 85'):],'        char root[180]', '        ok = code == 0;')+'''
 return code;}
struct Rect{int x,y,w,h;};
int border=0,MOTION_BAR=0;
bool add_motion(Rect,uint32_t,int){return false;}
int OSGetSystemTime(){return 451;}
int OSTicksToMilliseconds(int n){return n;}
int width;
void pill(Rect r,int radius,uint32_t color){
 assert(r.x>=0&&r.w>=0&&2*radius<=r.w&&2*radius<=r.h);
 if(color)width=r.w;
}
'''+part(u,'static void progress_segment(','static void activity_line(')
cpp+=r'''
int main(){
 int tests=0;
 for(bool existing:{false,true})for(int stop=0;stop<8;stop++)for(int retry=0;retry<12;retry++)for(bool commit:{false,true}){
 Context c{};c.plan.profiles[0].existed=existing;
 string root="usb/user/8000000a";files={{"usb/user","dir"},{"usb/user/80000002","dir"},{"usb/user/80000002/data","other"}};
 if(existing){files[root]="dir";files[root+"/0"]="dir";files[root+"/0/game_data.sav"]="old";files[root+"/old"]="old";}
 auto original=files;
 files[root]="dir";
 auto expected=files;
 expected.erase(root+"/old");
 expected[root+"/0"]="dir";expected[root+"/0/game_data.sav"]="new";expected[root+"/option.sav"]="new";
 char n[180];temporary(&c,0,'n',n,sizeof(n));
 files[n]="dir";files[string(n)+"/0"]="dir";files[string(n)+"/0/game_data.sav"]="new";files[string(n)+"/option.sav"]="new";
 countdown=stop;bool success=publish(&c)==0&&commit;
 countdown=retry;bool finished=finish_profiles(&c,success);
 countdown=-1;if(!finished)assert(finish_profiles(&c,success));
 assert(files==(success?expected:original));tests++;}
 printf("%d transaction cases passed\n",tests);
 for(int w:{154,335,720})for(int p=-1;p<=101;p++){width=0;progress_bar({0,0,w,6},p,1);assert(width<=w);if(p==0)assert(!width);if(p>=100)assert(width==w);}
 for(int i=0;i<=3600;i++){int x=0,w=156;progress_segment(&x,&w,i);assert(x>=0&&x+w<=156);}
 puts("Bar checks passed");}
'''
# Run in a Visual Studio developer shell or with a C++17 compiler on PATH.
import os, shutil, subprocess, tempfile
with tempfile.TemporaryDirectory() as tmp:
    Path(tmp,'check.cpp').write_text(cpp, encoding='utf8')
    if shutil.which('cl'):
        command=['cl','/nologo','/std:c++17','/utf-8','/EHsc','/D_CRT_SECURE_NO_WARNINGS','check.cpp']
    else:
        command=['c++','-std=c++17','check.cpp','-o','check']
    subprocess.run(command,cwd=tmp,check=True)
    subprocess.run([str(Path(tmp,'check.exe' if os.name=='nt' else 'check'))],cwd=tmp,check=True)
