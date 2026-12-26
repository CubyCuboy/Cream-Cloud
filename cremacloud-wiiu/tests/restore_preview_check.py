from pathlib import Path
import os,shutil,subprocess,tempfile
src=Path(__file__).resolve().parents[1]
restore=(src/'restore.c').read_text('utf8')
drive=(src/'drive.c').read_text('utf8')
main=(src/'main.c').read_text('utf8')
ui=(src/'ui.c').read_text('utf8')
def part(s,a,b):
 i=s.index(a);return s[i:s.index(b,i)]
# Exercise real preview source aggregation, read-only target tree traversal
# and the SD entry point using in-memory FS stubs and disposable files.
cpp=r"""
#include <cassert>
#include <cstdio>
#include <cstring>
#include <cstdlib>
#include <cstdint>
#include <vector>
#include <string>
#include <map>
#include <filesystem>
#include <sys/stat.h>
#include "restore.h"
#ifndef S_ISREG
#define S_ISREG(x) (((x)&_S_IFMT)==_S_IFREG)
#endif
#ifdef _WIN32
#define strncasecmp _strnicmp
#define strcasecmp _stricmp
#endif
using namespace std;
using FSTime=uint64_t;
enum {FS_STATUS_OK=0, FS_STATUS_END=-2, FS_ERROR_FLAG_ALL=0, FS_STAT_LINK=1, FS_STAT_DIRECTORY=2, RESTORE_PATH=680};
struct Context {int fs,cmd;};
struct FSInfo{uint32_t flags;uint32_t size;FSTime modified;};
struct FSDirectoryEntry{char name[256];FSInfo info;};
struct FSDirectoryHandle{size_t index;vector<pair<string,FSInfo>> rows;};
map<string,vector<pair<string,FSInfo>>> dirs;
bool cancel=false;
bool running(){return !cancel;}
int FSOpenDir(int*,int*,const char *p,FSDirectoryHandle *h,int){
 if(!dirs.count(p))return -1;
 h->index=0;h->rows=dirs[p];return 0;
}
int FSReadDir(int*,int*,FSDirectoryHandle& h,FSDirectoryEntry *e,int){
 if(h.index>=h.rows.size())return FS_STATUS_END;
 const auto& row=h.rows[h.index++];
 strcpy(e->name,row.first.c_str());e->info=row.second;return FS_STATUS_OK;
}
void FSCloseDir(int*,int*,FSDirectoryHandle&,int){}
enum {DRIVE_RECEIVED,OPEN_BACKUP,CC_TX_RESTORE_OPEN_SD};
struct {bool pending=false,detail=false,sd_source=false;int page=DRIVE_RECEIVED;char files[2][160];char status[150];} view;
bool active=false,allow_start=true;
char mount_path[512],opened_path[600];uint64_t inspect_game=1;
int starts=0;
bool start(int job){assert(job==OPEN_BACKUP);++starts;return allow_start;}
const char* cc_text(int){return "Inspecting ZIP";}
"""
cpp+=part(restore,'typedef struct {\n    const RestoreMap *maps;','bool restore_describe(')
cpp+=part(drive,'static bool zip_name(','static struct curl_slist *authorization(')
cpp+=part(drive,'bool drive_open_sd_backup(','bool drive_open_received_identity(')
cpp+=r"""
int main(int argc,char**argv){
 RestoreMap maps[3]={{1,10},{2,11},{1,12}};
 RestorePreview meta[BACKUP_PROFILES]{};
 PreviewSource p={maps,3,0x0005000012345678ULL,meta};
 assert(preview_source_entry(&p,p.title,1,"dir",true,nullptr,0,0,0,0)&&!meta[0].source_known);
 assert(preview_source_entry(&p,p.title,1,"a",false,nullptr,0,4,4,0));
 assert(preview_source_entry(&p,p.title,1,"b",false,nullptr,0,6,6,0));
 assert(preview_source_entry(&p,p.title,2,"x",false,nullptr,0,7,7,0));
 assert(preview_source_entry(&p,p.title+1,1,"y",false,nullptr,0,90,90,0));
 assert(meta[0].source_bytes==10&&meta[1].source_bytes==7&&meta[2].source_bytes==10);
 assert(meta[0].source_known&&meta[1].source_known&&meta[2].source_known);
 cancel=true;assert(!preview_source_entry(&p,p.title,1,"z",false,nullptr,0,3,3,0));cancel=false;
 Context c{};uint64_t bytes=0;FSTime latest=0;unsigned rem=10;
 dirs["root"]={{".",{FS_STAT_DIRECTORY,0,0}},{"file",{0,7,8}},{"nested",{FS_STAT_DIRECTORY,0,0}},{".cream-pending",{FS_STAT_DIRECTORY,0,99}}};
 dirs["root/nested"]={{"other",{0,5,9}}};
 assert(preview_target_tree(&c,"root",0,&rem,&bytes,&latest));
 assert(bytes==12&&latest==9&&rem==7);
 dirs["root/nested"].push_back({"bad",{FS_STAT_LINK,99,999}});
 bytes=0;latest=0;rem=10;assert(!preview_target_tree(&c,"root",0,&rem,&bytes,&latest));
 dirs["root/nested"].pop_back();rem=1;assert(!preview_target_tree(&c,"root",0,&rem,&bytes,&latest));
 rem=10;assert(!preview_target_tree(&c,"root",24,&rem,&bytes,&latest));
 assert(argc==2);string path=filesystem::absolute(argv[1]).generic_string();strcpy(mount_path,path.c_str());
 string zip=path+"/portable.zip";FILE *f=fopen(zip.c_str(),"wb");assert(f);fputs("x",f);fclose(f);
 assert(drive_open_sd_backup(zip.c_str())&&view.sd_source&&!strcmp(opened_path,zip.c_str())&&starts==1);
 const char* invalid[]={"/../portable.zip","/.hidden.zip","/x/../../portable.zip","//portable.zip","/a:b.zip","/foo.txt"};
 for(const char* rel:invalid)assert(!drive_open_sd_backup((path+rel).c_str()));
 assert(!drive_open_sd_backup((path+"-outside/portable.zip").c_str()));
 allow_start=false;assert(!drive_open_sd_backup(zip.c_str())&&!view.sd_source);
 assert(filesystem::exists(zip)&&filesystem::file_size(zip)==1);
 puts("Restore preview aggregation, target bounds, SD path validation and original preservation passed.");
}
"""
assert "restore_describe(opened_path,preflight.title" in drive
assert "restore_apply(mount_path,opened_path" in drive and "if(unchanged)restore_ok=restore_apply" in drive
assert "view.sd_source) return;" in drive
assert "drive_open_sd_backup(selected_zip)" in main
assert "backup_verify_game(zip,title,running)" in restore
assert "keep_previous_backup(mount,ctx,&archive,incident)" in restore
assert "FSTimeToCalendarTime" in restore
assert "CC_TX_RESTORE_PATH_HINT" in ui
assert "CC_TX_RESTORE_NOT_PORTABLE" in drive
with tempfile.TemporaryDirectory() as tmp:
 p=Path(tmp);(p/'check.cpp').write_text(cpp,encoding='utf8')
 cmd=['cl','/nologo','/std:c++17','/EHsc','/utf-8','/I'+str(src),'check.cpp'] if shutil.which('cl') else ['c++','-std=c++17','-I',str(src),'check.cpp','-o','check']
 subprocess.run(cmd,cwd=p,check=True);subprocess.run([str(p/('check.exe' if os.name=='nt' else 'check')),str(p)],cwd=p,check=True)
