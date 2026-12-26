"""Exercise storage classification and the real inventory against a fake ACL-aware filesystem."""
from pathlib import Path
import os
import re
import shutil
import subprocess
import tempfile

root=Path(__file__).resolve().parents[1]
impl=(root/"system_inventory.c").read_text(encoding="utf-8")
fixture=re.sub(r"#include <(?:coreinit/[^>]+|pthread[.]h)>\n","",impl)
prefix=r"""
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <stdbool.h>
#include "system_inventory.h"
typedef int OSThread;
typedef int pthread_t;
typedef int FSStatus;
typedef int FSClient;
typedef int FSCmdBlock;
typedef unsigned FSDirectoryHandle;
typedef struct {unsigned flags,size;} FSStat;
typedef struct {FSStat info;char name[256];} FSDirectoryEntry;
enum {FS_STATUS_OK,FS_STATUS_END=-2,FS_STATUS_NOT_FOUND=-6,FS_STATUS_NOT_DIR=-8,FS_STATUS_ACCESS_ERROR=-9,
      FS_STATUS_PERMISSION_ERROR=-10,FS_STATUS_MEDIA_NOT_READY=-15,FS_ERROR_FLAG_ALL=0xff};
enum {FS_STAT_DIRECTORY=0x8000,FS_STAT_FILE=0x4000,FS_STAT_LINK=0x2000,FS_STAT_ENCRYPTED_FILE=0x1000,
      OS_THREAD_ATTRIB_AFFINITY_CPU0=1,OS_THREAD_ATTRIB_AFFINITY_CPU2=4};
typedef struct {const char *folder,*name;unsigned flags,size;} FakeEntry;
static const FakeEntry rows[]={
 {SYS_SD_VOLUME,"slc.bin",FS_STAT_FILE,100},
 {SYS_SD_VOLUME,"mlc.bin.part01",FS_STAT_FILE,200},
 {SYS_SD_VOLUME,"otp.bin",FS_STAT_FILE,500},
 {SYS_SD_VOLUME,"seeprom.bin",FS_STAT_FILE,500},
 {SYS_SD_VOLUME,"slccmpt.bin",FS_STAT_FILE|FS_STAT_LINK,500},
 {SYS_SD_VOLUME,"ordinary.zip",FS_STAT_FILE,500},
 {SYS_SD_VOLUME "/nandbackup","wiiu-nand.zip",FS_STAT_FILE,1},
 {SYS_SD_VOLUME CREAM_SD_DIR "/Recovery","Previous-1a3b.bak",FS_STAT_FILE,400},
 {SYS_SD_VOLUME CREAM_SD_DIR "/Recovery","Previous-1a3b.bak.receipt",FS_STAT_FILE,400},
};
static const char *paths[]={
 SYS_SD_VOLUME,SYS_SD_VOLUME "/nandbackup",SYS_SD_VOLUME CREAM_SD_DIR,SYS_SD_VOLUME CREAM_SD_DIR "/Recovery",
 NULL
};
static bool linked_group;
static unsigned pos,opens;
static void *(*jobfn)(void *);
static OSThread *OSGetCurrentThread(void){static OSThread t;return &t;}
static void OSSetThreadAffinity(OSThread *t,int a){(void)t;(void)a;}
static int OSGetThreadPriority(OSThread *t){(void)t;return 16;}
static void OSSetThreadPriority(OSThread *t,int pri){(void)t;assert(pri==25);}
static unsigned OSMillisecondsToTicks(unsigned ms){return ms;}
static void OSSleepTicks(unsigned ticks){(void)ticks;}
static void FSInit(void){}
static int FSAddClient(FSClient *c,unsigned f){(void)c;(void)f;return FS_STATUS_OK;}
static void FSInitCmdBlock(FSCmdBlock *c){(void)c;}
static void FSDelClient(FSClient *c,unsigned f){(void)c;(void)f;}
static int FSGetStat(FSClient *c,FSCmdBlock *b,const char *p,FSStat *st,unsigned flags)
{
    (void)c;(void)b;(void)flags;
    assert(sys_sd_path(p));
    for(unsigned i=0;paths[i];++i)if(!strcmp(p,paths[i])){
        *st=(FSStat){FS_STAT_DIRECTORY|((linked_group&&!strcmp(p,SYS_SD_VOLUME "/nandbackup"))?FS_STAT_LINK:0),0};
        return FS_STATUS_OK;
    }
    return FS_STATUS_NOT_FOUND;
}
static int FSOpenDir(FSClient *c,FSCmdBlock *b,const char *p,FSDirectoryHandle *h,unsigned f)
{
    FSStat s;
    assert(FSGetStat(c,b,p,&s,f)==FS_STATUS_OK && !(s.flags&FS_STAT_LINK));
    ++opens;pos=0;
    for(unsigned i=0;paths[i];++i)if(!strcmp(paths[i],p)){*h=i;return FS_STATUS_OK;}
    assert(false);return FS_STATUS_NOT_FOUND;
}
static int FSReadDir(FSClient *c,FSCmdBlock *b,FSDirectoryHandle h,FSDirectoryEntry *e,unsigned f)
{
    (void)c;(void)b;(void)f;
    while(pos<sizeof(rows)/sizeof(rows[0])){
        const FakeEntry r=rows[pos++];
        if(strcmp(r.folder,paths[h]))continue;
        *e=(FSDirectoryEntry){.info={r.flags,r.size}};
        snprintf(e->name,sizeof(e->name),"%s",r.name);
        return FS_STATUS_OK;
    }
    return FS_STATUS_END;
}
static void FSCloseDir(FSClient *c,FSCmdBlock *b,FSDirectoryHandle h,unsigned f){(void)c;(void)b;(void)h;(void)f;}
static int pthread_create(pthread_t *t,void *opts,void *(*fn)(void *),void *args)
{(void)t;(void)opts;(void)args;assert(!jobfn);jobfn=fn;return 0;}
static int pthread_join(pthread_t t,void *result){(void)t;(void)result;assert(!jobfn);return 0;}
"""
suffix=r"""
static const SystemInventory *finish(void)
{
    assert(jobfn);
    void *(*fn)(void *)=jobfn;jobfn=NULL;fn(NULL);
    assert(system_inventory_tick());
    return system_inventory_view();
}
static unsigned index_of(SystemEntryKind kind,const char *name)
{
    const SystemInventory *v=system_inventory_view();
    for(unsigned i=0;i<v->count;++i)
        if(v->entries[i].kind==kind&&(!name||!strcmp(name,v->entries[i].name)))return i;
    return SYSTEM_INVENTORY_MAX;
}
int main(void)
{
    assert(sys_backup_name("slc.bin")&&sys_backup_name("MLC.BIN.PART19"));
    assert(!sys_backup_name("mlc.bin.part")&&!sys_backup_name("mlc.bin.part1.exe"));
    assert(!sys_backup_name("../slc.bin")&&!sys_backup_name("otp.bin")&&!sys_backup_name("seeprom.bin"));
    assert(sys_app_archive_name("Previous-1a.bak")&&!sys_app_archive_name("Previous-1a.bak.receipt"));
    assert(sys_sd_mounted("fs:/vol/external01/")&&!sys_sd_mounted("/vol/storage_mlc01"));
    assert(sys_sd_path("/vol/external01")&&sys_sd_path("/vol/external01/folder/backups"));
    assert(!sys_sd_path("/vol/storage_mlc01/usr/title")&&!sys_sd_path("/vol/external010"));
    assert(!sys_sd_path("/vol/external01/../storage_mlc01")&&!sys_sd_path("/vol/external01/folder/../../sys"));
    assert(!sys_sd_relative("/folder//sys")&&!sys_sd_relative("/folder/./sys")&&!sys_sd_relative("/folder/fs:/vol"));
    assert(!sys_sd_relative("/folder/..")&&!sys_sd_relative("fs:/vol/storage_mlc01"));
    /* Even a stale NAND command id is denied at the actual open endpoint. */
    system_inventory_open((SystemPane)2,NULL);
    assert(system_inventory_view()->pane==SYS_PANE_CLOSED&&!opens&&!jobfn);
    system_inventory_open(SYS_PANE_BACKUPS,NULL);
    assert(system_inventory_view()->state==SYS_MISSING&&!opens&&!jobfn);
    system_inventory_open(SYS_PANE_BACKUPS,"fs:/vol/external01");
    assert(system_inventory_view()->state==SYS_LOADING&&!opens);
    const SystemInventory *v=finish();
    assert(v->state==SYS_READY&&v->count==4&&!v->partial&&!strcmp(v->path,"sd:/"));
    uint64_t size=0;
    assert(system_inventory_sd_stats(&size)&&size==301);
    unsigned group=index_of(SYS_BACKUP_FOLDER,"nandbackup");
    assert(group<v->count&&v->entries[group].size_known&&v->entries[group].bytes==1);
    assert(!system_inventory_enter(index_of(SYS_BACKUP_FILE,"slc.bin")));
    assert(system_inventory_enter(group));v=finish();
    assert(v->state==SYS_READY&&v->count==1&&v->entries[0].bytes==1);
    assert(!strcmp(v->entries[0].path,"sd:/nandbackup/wiiu-nand.zip"));
    linked_group=true;
    assert(system_inventory_up());v=finish();
    assert(v->partial&&index_of(SYS_BACKUP_FOLDER,"nandbackup")==SYSTEM_INVENTORY_MAX);
    assert(!system_inventory_sd_stats(&size));
    assert(system_inventory_enter(index_of(SYS_APP_FOLDER,NULL)));v=finish();
    assert(v->count==1&&v->entries[0].kind==SYS_APP_ARCHIVE&&!system_inventory_enter(0));

    const unsigned before=opens;
    system_inventory_open((SystemPane)2,"fs:/vol/external01");
    assert(system_inventory_view()->pane==SYS_PANE_CLOSED&&!system_inventory_view()->count);
    assert(!system_inventory_enter(0)&&!system_inventory_up()&&!system_inventory_reload());
    char rejected[SYS_PATH_CAP];FSDirectoryHandle handle;InventoryFs fs={0};
    assert(!request_path(&(Request){.pane=(SystemPane)2,.sd=true,.group=-1},rejected));
    assert(open_scope(&fs,"/vol/storage_mlc01/usr/title",&handle)==SYS_FAILED);
    assert(open_scope(&fs,"/vol/external01/../storage_mlc01",&handle)==SYS_FAILED);
    system_inventory_open(SYS_PANE_BACKUPS,"fs:/vol/external01");
    system_inventory_open((SystemPane)2,NULL); /* pending worker canceled */
    void *(*fn)(void *)=jobfn;jobfn=NULL;fn(NULL);
    assert(!system_inventory_tick()&&opens==before&&system_inventory_view()->pane==SYS_PANE_CLOSED);
    /* The valid SD inventory is still usable after rejecting legacy routes. */
    system_inventory_open(SYS_PANE_BACKUPS,"fs:/vol/external01");v=finish();
    assert(v->state==SYS_READY&&v->count&&opens>before);
    puts("SD backup recognition, link rejection, metadata, NAND exclusion, stale commands and async cancellation passed.");
    return 0;
}
"""
assert not re.search(r"\b(?:FSOpenFile|FSReadFile|FSAOpenFile|FSWrite|FSRemove|FSRename|FSAMount|Mocha)\b",impl)
ui=(root/"ui.c").read_text(encoding="utf-8")
main=(root/"main.c").read_text(encoding="utf-8")
assert 'if(contains(sd_proto_row(7),x,y))return UI_STORAGE_BACKUPS;' in ui
assert 'if(contains(system_inventory_row(i),x,y))return UI_STORAGE_INVENTORY_ROW0-(int)i;' in ui
assert 'if(activate&&system_inventory_enter(selected)){' in main
for source in (ui,main,impl,(root/"ui.h").read_text("utf8")):
    assert not re.search(r"\b(?:SYS_PANE_NAND|UI_STORAGE_NAND|SYS_NAND_[A-Z_]+|scan_titles|sd_proto_nand)\b",source)
assert "system_inventory_open(SYS_PANE_BACKUPS," in main
assert "if(view.storage_action>=6)view.storage_action=2;" in main
assert "left[]={4,1,1,2,4,5},right[]={0,2,3,3,0,5}" in main
assert 'view.settings_open=true;view.settings_page=UI_UPDATE_PAGE;view.cache_page=0;' in main
with tempfile.TemporaryDirectory(prefix="cream-system-inventory-") as path:
    tmp=Path(path)
    test=tmp/"test.c"
    test.write_text(prefix+fixture+suffix,encoding="utf-8")
    exe=tmp/("check.exe" if os.name=="nt" else "check")
    if os.name=="nt" and shutil.which("cl"):
        cmd=["cl","/nologo","/std:c11","/experimental:c11atomics","/utf-8","/I"+str(root),str(test),"/Fe:"+str(exe)]
    else:
        cmd=[os.environ.get("CC","cc"),"-std=c11","-Wall","-Wextra","-Werror","-I",str(root),str(test),"-o",str(exe)]
    subprocess.run(cmd,cwd=tmp,check=True)
    subprocess.run([str(exe)],cwd=tmp,check=True)
