from pathlib import Path
import tempfile,subprocess
p=Path(__file__).resolve().parents[1]
a=(p/'archive.c').read_text(encoding='utf8')
r=(p/'restore.c').read_text(encoding='utf8')
src=r'''
#include <stdint.h>
#include <cassert>
#include <string>
#include <cstring>
#include <cstdio>
#ifdef _WIN32
#define strncasecmp _strnicmp
#endif
enum { MAX_PATH=1024, COPY_BUFFER=128, FS_ERROR_FLAG_ALL=0, FS_STATUS_OK=0 };
struct Writer { const char *error; };
struct Context {
 struct { bool usb=true; uint64_t title=0x00050000101c9400ULL; } plan;
 int fs,cmd;
 uint8_t input[COPY_BUFFER],output[COPY_BUFFER];
};
using FSFileHandle=int;
std::string xml;
int FSOpenFile(int*,int*,const char *path,const char *mode,int *file,int){
 assert(!strcmp(path,"/vol/storage_usb01/usr/save/00050000/101c9400/meta/saveinfo.xml"));
 assert(!strcmp(mode,"r"));*file=0;return xml.empty()?-6:0;
}

int cursor;
int FSReadFile(int*,int*,void *b,int,int n,int,int,int){
 int len=std::min(n,(int)xml.size()-cursor);
 memcpy(b,xml.data()+cursor,len);cursor+=len;return len;
}
void FSCloseFile(int*,int*,int,int){}
''' + a[a.index('static bool zip_folder'):a.index('static bool add_dir(')] + r[r.index('static bool registered_usb_profile'):r.index('bool restore_probe(')] + r'''
int main(){
 Writer w{}; char dst[MAX_PATH];
 for(auto name:{"act/80000001","act/80000001/"}) {
  assert(zip_folder(&w,dst,name));
  assert(std::string(dst)+"account.dat"=="act/80000001/account.dat");
 }
 Context ctx{};
 assert(!registered_usb_profile(&ctx,0x8000000a));
 for(int i=0;i<225;i++){
  xml=std::string(i,' ')+R"(<account persistentId="8000000A"/>)";
  cursor=0;assert(registered_usb_profile(&ctx,0x8000000a));
  cursor=0;assert(!registered_usb_profile(&ctx,0x8000000b));
 }
 puts("ZIP paths and 451 profile checks passed");
}
'''
with tempfile.TemporaryDirectory() as d:
    (Path(d)/'test.cpp').write_text(src,encoding='utf8')
    subprocess.run(['cl','/nologo','/utf-8','/std:c++17','/EHsc','test.cpp'],cwd=d,check=True)
    subprocess.run([str(Path(d)/'test.exe')],cwd=d,check=True)
