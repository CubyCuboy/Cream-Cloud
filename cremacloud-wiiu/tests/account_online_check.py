from pathlib import Path
from tempfile import TemporaryDirectory
import subprocess
p=Path(__file__).resolve().parents[1]
a=(p/'archive.c').read_text(encoding='utf8')
m=(p/'third_party/libmocha/source/utils.cpp').read_text(encoding='utf8')
impl=m[m.index('MochaUtilsStatus Mocha_SEEPROMRead('):]
helpers=a[a.index('enum { SEEPROM_BYTES'):a.index('static bool verify_private_archive')]
helpers=helpers.replace('#include "online_cache.inc"', 'struct OnlineCache {}; static bool load_online(const char*,const WiiUConsoleOTP*,OnlineCache*) { return false; }')
code=r'''
#include <sys/stat.h>
#include <stdint.h>
#include <cassert>
#include <cstdio>
#include <cstring>
#ifndef S_ISREG
#define S_ISREG(m) (((m)&_S_IFMT)==_S_IFREG)
#define S_ISDIR(m) (((m)&_S_IFMT)==_S_IFDIR)
#endif
using MochaUtilsStatus=int;
enum {MOCHA_RESULT_SUCCESS=0,MOCHA_RESULT_LIB_UNINITIALIZED=-1,
MOCHA_RESULT_UNSUPPORTED_COMMAND=-2,MOCHA_RESULT_INVALID_ARGUMENT=-3,MOCHA_RESULT_UNKNOWN_ERROR=-4};
struct WiiUConsoleOTP{unsigned char data[1024];};
using FSClient=int;
int mochaInitDone=1,mochaApiVersion=1,failedWord=-1,otpStatus=0,mocha_lock=0;
void pthread_mutex_lock(int *lock){assert(!*lock);*lock=1;}
void pthread_mutex_unlock(int *lock){assert(*lock);*lock=0;}
int Mocha_InitLibrary(){return 0;}
void Mocha_DeInitLibrary(){}
void Mocha_UnlockFSClient(FSClient*){}
int Mocha_ReadOTP(WiiUConsoleOTP*){return otpStatus;}
int bspRead(const char*,int index,const char*,int,uint16_t *ptr){
    if(index==failedWord)return -1;
    *ptr=index;
    return 0;
}
''' +impl+helpers+r'''
int main(){
    WiiUConsoleOTP otp{};
    uint16_t data[256]={};
    auto readPair=[&](){return read_console_pair(nullptr,&otp,(uint8_t*)data,nullptr,nullptr);};
    assert(readPair() && data[255]==255);
    failedWord=254;
    assert(!readPair());
    failedWord=-1;otpStatus=-1;
    assert(!readPair() && !mocha_lock);
    char folder[360];
    assert(archive_dumpling_root(".",folder,true,true));
    assert(strstr(folder,"online_files"));
    assert(!archive_dumpling_root("incomplete",folder,true,false)&&!folder[0]);
    assert(archive_dumpling_root("pair",folder,true,false));
    assert(!archive_dumpling_root("pair",folder,true,true));
    puts("7 checks passed");
}'''
with TemporaryDirectory() as d:
    base=Path(d)
    for folder,size in [('Dumpling/Online Files',511),('dumpling/online_files',512),('incomplete/Dumpling/Online Files',513),('pair/Dumpling/Online Files',512)]:
        root=base/folder
        root.mkdir(parents=True)
        (root/'otp.bin').write_bytes(bytes(1024))
        (root/'seeprom.bin').write_bytes(bytes(size))
        if 'pair' not in folder: (root/'mlc01').mkdir()
    (base/'check.cpp').write_text(code,encoding='utf8')
    subprocess.run(['cl','/nologo','/std:c++17','/utf-8','/EHsc','/D_CRT_SECURE_NO_WARNINGS','check.cpp'],cwd=d,check=True)
    subprocess.run([str(base/'check.exe')],cwd=d,check=True)
