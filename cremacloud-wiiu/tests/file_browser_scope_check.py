"""Native Files entrypoint/SD boundary using fake, never live, directories."""
from pathlib import Path
import os,shutil,subprocess,tempfile
root=Path(__file__).resolve().parents[1]
browser=(root/'file_browser.c').read_text('utf8')
def extract(name):
    start=browser.index(name)
    return browser[start:browser.index('\n}',start)+2]
src=r"""
#include <assert.h>
#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include "file_browser.h"
#include "system_inventory_policy.h"
#define ONLINE_DIR CREAM_CONFIG_DIR "/Online"
#define CAPTURE_DIR "/wiiu/screenshots"
#ifndef S_ISREG
#define S_ISREG(x) (((x)&_S_IFMT)==_S_IFREG)
#define S_ISDIR(x) (((x)&_S_IFMT)==_S_IFDIR)
#endif
static const char *const categories[] = {[FILE_ONLINE]=ONLINE_DIR,[FILE_CAPTURE]=CAPTURE_DIR};
static BrowserEntry entries[3];
static BrowserView view={.count=3,.entries=entries};
static char mount_path[128];
static bool active,available,reopen,shortcut_root;
static atomic_int work_state;
static unsigned starts,stats;
static void open_root(void){++starts;}
static bool start(const char *path,bool measure,bool snapshot){
    (void)measure;(void)snapshot;
    assert(available&&sys_sd_relative(path));++starts;
    snprintf(view.path,sizeof(view.path),"%s",path);return true;
}
static int read_stat(const char *path,struct stat *s){
    ++stats;assert(!strncmp(path,"fs:",3)&&sys_sd_path(path+3));
    memset(s,0,sizeof(*s));
    if(strstr(path,"/link"))s->st_mode=0120000; /* linked component */
    else if(strstr(path,".zip"))s->st_mode=0100000;
    else s->st_mode=0040000;
    return 0;
}
"""
for name in ('static const char *shortcut_path(', 'static bool child_path(', 'static bool full_path(', 'static bool sd_directory(', 'void file_browser_close(', 'void file_browser_open(', 'static bool entry_path(', 'static bool listed_path(', 'static bool listed_parent(', 'bool file_browser_get_path(', 'bool file_browser_enter(', 'bool file_browser_up('):
    src+='\n'+extract(name)
src+=r"""
int main(void){
    char path[900];
    bool result=false;
    file_browser_open("fs:/vol/external01/");
    assert(available&&starts==1);
    strcpy(view.path,"/");
    entries[0]=(BrowserEntry){.folder=true,.shortcut=true,.kind=FILE_APP};
    assert(file_browser_enter(0)&&!strcmp(view.path,CREAM_SD_DIR));
    assert(file_browser_up()&&!strcmp(view.path,"/"));
    entries[0].kind=FILE_KIND_COUNT;
    assert(!file_browser_enter(0));
    strcpy(view.path,CREAM_SD_DIR "/Respaldos");
    strcpy(entries[1].name,"ordinary-save.zip");
    assert(file_browser_get_path(1,path,sizeof(path))&&!strcmp(path,"fs:" SYS_SD_VOLUME CREAM_SD_DIR "/Respaldos/ordinary-save.zip"));
    unsigned before=stats;
    strcpy(view.path,"/../storage_mlc01/usr/title");
    assert(!file_browser_enter(0)&&!file_browser_up()&&!file_browser_get_path(1,path,sizeof(path))&&stats==before);
    strcpy(view.path,"fs:/vol/storage_mlc01");
    assert(!file_browser_get_path(1,path,sizeof(path))&&stats==before);
    strcpy(view.path,"/vol/storage_mlc01"); /* always SD-local, not a live volume */
    assert(listed_path(1,path,sizeof(path))&&!strcmp(path,"fs:" SYS_SD_VOLUME "/vol/storage_mlc01/ordinary-save.zip"));
    strcpy(view.path,CREAM_SD_DIR "/link/metadata");
    assert(!file_browser_get_path(1,path,sizeof(path)));
    strcpy(view.path,CREAM_SD_DIR);
    strcpy(entries[1].name,"link.zip");
    assert(!file_browser_get_path(1,path,sizeof(path)));
    strcpy(entries[1].name,"ordinary-save.zip");
    assert(file_browser_get_path(1,path,sizeof(path)));
    file_browser_close();
    assert(!file_browser_get_path(1,path,sizeof(path)));
    file_browser_open("fs:/vol/external01");
    active=true;atomic_store(&work_state,SD_WORK_RUNNING);
    file_browser_open("fs:/vol/storage_mlc01"); /* queued legacy mount cannot reopen */
    assert(!reopen&&!available&&!view.count&&!view.path[0]&&atomic_load(&work_state)==SD_WORK_CANCELLED);
    active=false;
    file_browser_open("/vol/storage_usb01");
    assert(!available);
    file_browser_open("fs:/vol/external01");
    assert(available);
    puts("Files entrypoint: SD shortcut/back, ordinary backups, stale traversal/mount/link rejection and explicit reopening passed.");
    return 0;
}
"""
with tempfile.TemporaryDirectory(prefix="cream-file-scope-") as td:
    d=Path(td);(d/'scope.c').write_text(src,'utf8')
    exe='scope.exe' if os.name=='nt' else 'scope'
    cmd=['cl','/nologo','/std:c11','/experimental:c11atomics','/utf-8','/I'+str(root),'scope.c'] if shutil.which('cl') else ['cc','-std=c11','-I',str(root),'scope.c','-o',exe]
    subprocess.run(cmd,cwd=d,check=True);subprocess.run([str(d/exe)],cwd=d,check=True)
