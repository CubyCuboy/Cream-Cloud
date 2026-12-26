from pathlib import Path
import os,shutil,subprocess,tempfile
src=Path(__file__).resolve().parents[1]
drive=(src/'drive.c').read_text(encoding='utf8')
r=(src/'restore.c').read_text(encoding='utf8')
assert r.index('if (!published_profiles(ctx))', r.index('bool restore_apply(')) < r.index('if (!keep_previous_backup(', r.index('bool restore_apply('))
assert 'run_restore_preflight();' in drive[drive.index('else if(action==RESTORE_PREFLIGHT)'):drive.index('else if(action==VERSION_COMPARE)')]
f=drive[drive.index('static void run_restore_preflight(void)\n{'):drive.index('static void start_restore_preview(void)')]
code='''#include <cassert>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include "restore.h"
enum {CC_TX_RESTORE_PROBE_FAILED=1,CC_TX_RESTORE_MISSING,CC_TX_RESTORE_SHARED_MISSING,CC_TX_RESTORE_NO_ROOM};
struct P {uint64_t title, free_bytes;bool usb, automatic,history;uint32_t missing;int error;}preflight;
RestoreMap maps[3];size_t map_count=2;bool cancel=false;bool atomic_load(bool *p){return *p;}
unsigned mask[3];bool unknown=false,probe_failure=false;int calls;
bool restore_probe(uint64_t t,uint32_t target,RestoreStorage vols[2]){
 ++calls;for(unsigned i=0;i<2;i++){auto &v=vols[i];v.base=true;v.target_dir=1;v.installed=i==0;
 v.target_data=(mask[target] & (1u<<i))!=0;v.space_known=!unknown;v.free_bytes=12345+i;}
 return !probe_failure;
}
'''+f+'''
int main(){
 maps[0]={1,1};maps[1]={2,2};
 for(unsigned a=0;a<4;++a)for(unsigned b=0;b<4;++b)for(bool usb:{false,true})for(bool automatic:{false,true}){
 mask[1]=a;mask[2]=b;preflight={};preflight.usb=usb;preflight.automatic=automatic;calls=0;
 run_restore_preflight();unsigned all=a&b,selected=automatic?(all==2?1:0):usb;
 bool valid=all&(1u<<selected);
 assert(calls==2 && preflight.usb==selected && (preflight.error==0)==valid);
 if(valid)assert(preflight.free_bytes==12345+selected);else assert(preflight.error==CC_TX_RESTORE_MISSING);
 }
 cancel=true;preflight={};calls=0;run_restore_preflight();assert(!calls && preflight.error);
 cancel=false;maps[0]={0,0};map_count=1;mask[0]=0;preflight={};run_restore_preflight();assert(preflight.error==CC_TX_RESTORE_SHARED_MISSING);
 mask[0]=3;unknown=true;preflight={};run_restore_preflight();assert(preflight.error==CC_TX_RESTORE_NO_ROOM);
 unknown=false;probe_failure=true;preflight={};run_restore_preflight();assert(preflight.error==CC_TX_RESTORE_PROBE_FAILED);
 puts("64 storage/profile combinations plus missing, cancelled, unavailable and low-information preflight cases passed.");
}
'''
with tempfile.TemporaryDirectory() as t:
 p=Path(t);(p/'main.cpp').write_text('#include <initializer_list>\n'+code,encoding='utf8')
 cmd=['cl','/nologo','/std:c++17','/EHsc','/utf-8','/I'+str(src),'main.cpp'] if shutil.which('cl') else ['c++','-std=c++17','-I',str(src),'main.cpp','-o','main']
 subprocess.run(cmd,cwd=t,check=True);subprocess.run([str(p/('main.exe' if os.name=='nt' else 'main'))],cwd=t,check=True)
