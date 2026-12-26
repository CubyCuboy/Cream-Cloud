"""Run the actual wizard ownership functions against a fake authorization engine; no account/network."""
from pathlib import Path
import shutil, tempfile, subprocess, os
root=Path(__file__).resolve().parent.parent
source=(root/'drive.c').read_text(encoding='utf8')
functions=source.split('bool drive_setup_begin(void)',1)[1].split('void drive_link_for_upload(void)',1)[0]
harness=r'''
#include <stdbool.h>
#include <assert.h>
enum{CODE,TOKEN};static int action;static unsigned opens,saves;
static char access_token[8],refresh_token[8],device[8],client[8],secret[8];
static int dp_next;static bool dp_wanted;static void dp_reset(void){}
static bool active,setup_auth_ready,setup_auth_owned,setup_auth_discard,fail,cancel;
static struct {bool linked,pending;char qr[2],url[2],code[2];}view;
#define atomic_store(a,v) (*(a)=v)
static bool start(int a){action=a;active=true;++opens;return true;}
static bool save_session(void){++saves;return !fail;}
'''
main=r'''
int main(void){
 assert(!drive_setup_begin());client[0]=secret[0]='x';view.linked=true;
 assert(drive_setup_ready()&&!drive_setup_begin()&&drive_setup_finish(false)&&view.linked&&!saves&&!opens);view.linked=false;
 assert(drive_setup_begin()&&setup_auth_owned&&opens==1);assert(drive_setup_finish(false)&&cancel&&setup_auth_discard&&!saves);
 active=cancel=false;assert(drive_setup_begin()&&!setup_auth_discard);active=false;setup_auth_ready=true;assert(drive_setup_ready()&&!view.linked);
 fail=true;assert(!drive_setup_finish(true)&&setup_auth_owned&&!view.linked);fail=false;
 assert(drive_setup_finish(true)&&view.linked&&!setup_auth_owned&&saves==2);
 assert(drive_setup_finish(false)&&view.linked);view.linked=false;assert(drive_setup_begin());active=false;
 setup_auth_ready=true;access_token[0]=refresh_token[0]='x';assert(drive_setup_finish(false)&&!access_token[0]&&!refresh_token[0]&&!drive_setup_ready());
 return 0;
}
'''
assert 'if(setup_auth_discard && (action==CODE || action==TOKEN))' in source
assert source.index('if(setup_auth_owned){setup_auth_ready=true;')<source.index('bool persisted = save_session();',source.index('if(setup_auth_owned){setup_auth_ready=true;'))
with tempfile.TemporaryDirectory() as t:
 p=Path(t);(p/'drive.c').write_text(harness+'bool drive_setup_begin(void)'+functions+main,encoding='utf8')
 cc=['cl','/nologo','/std:c11','drive.c'] if shutil.which('cl') else ['cc','-std=c11','drive.c','-o','drive']
 subprocess.run(cc,cwd=p,check=True);subprocess.run([str(p/('drive.exe' if os.name=='nt' else 'drive'))],cwd=p,check=True)
print('Setup/Drive: existing account untouched; optional explicit link, late-result fencing, staged grant, write failure/retry, cancel drops grant and no network tests passed.')
