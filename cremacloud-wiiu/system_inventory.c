#include "system_inventory.h"
#include <coreinit/filesystem.h>
#include <coreinit/thread.h>
#include <coreinit/time.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stdlib.h>

enum { SYSTEM_READ_BUDGET=600 };
typedef struct {
    SystemPane pane;
    bool sd, title_root, core;
    int group;  /* -1 denotes SD root. */
    unsigned depth;
    char part[SYS_TITLE_DEPTH][16];
} Request;
typedef struct {FSClient client;FSCmdBlock command;unsigned reads;FSStatus terminal;} InventoryFs;
static SystemInventory visible,pending;
static Request current,job,queued;
static pthread_t worker;
static atomic_bool cancel,done;
static bool active,restart,last_sd_stats;
static uint64_t sd_bytes;

const SystemInventory *system_inventory_view(void){return &visible;}

bool system_inventory_folder(const SystemInventoryEntry *entry)
{
    if(!entry)return false;
    return entry->kind==SYS_BACKUP_FOLDER||entry->kind==SYS_APP_FOLDER||
        entry->kind==SYS_NAND_USER_ROOT||entry->kind==SYS_NAND_CORE_ROOT||entry->kind==SYS_NAND_FOLDER;
}
static bool request_path(const Request *r,char out[SYS_PATH_CAP])
{
    if(r->pane==SYS_PANE_NAND)
        return r->title_root?sys_title_path(out,r->core,r->depth,r->part):
            snprintf(out,SYS_PATH_CAP,"/vol/storage_mlc01")>0;
    if(r->pane!=SYS_PANE_BACKUPS || !r->sd || r->group< -1 || r->group>=SYS_BACKUP_GROUP_COUNT)return false;
    const int n=snprintf(out,SYS_PATH_CAP,SYS_SD_VOLUME "%s",r->group<0?"":sys_backup_groups[r->group].path);
    return n>0&&n<SYS_PATH_CAP;
}
static void present_path(char out[SYS_PATH_CAP],const char *path)
{
    const size_t n=sizeof(SYS_SD_VOLUME)-1;
    if(!strncmp(path,SYS_SD_VOLUME,n)&&(!path[n]||path[n]=='/'))
        snprintf(out,SYS_PATH_CAP,"sd:%s",path[n]?path+n:"/");
    else snprintf(out,SYS_PATH_CAP,"%s",path);
}
static bool read_canceled(void){return atomic_load(&cancel);}

static SystemReadState response(FSStatus code)
{
    if(code==FS_STATUS_PERMISSION_ERROR||code==FS_STATUS_ACCESS_ERROR)return SYS_DENIED;
    if(code==FS_STATUS_NOT_FOUND||code==FS_STATUS_NOT_DIR||code==FS_STATUS_MEDIA_NOT_READY)return SYS_MISSING;
    return SYS_FAILED;
}
/* Even a previously listed child can change before it's visited. Ask the OS
 * again about every path component and do not descend into links or quotas
 * marked as links. Never fall back to a privileged/mounted-by-us backend. */
static SystemReadState open_scope(InventoryFs *fs,const char *path,FSDirectoryHandle *handle)
{
    char checked[SYS_PATH_CAP];
    const int n=snprintf(checked,sizeof(checked),"%s",path);
    if(n<0||n>=(int)sizeof(checked)||strncmp(checked,"/vol/",5))return SYS_FAILED;
    for(char *p=checked+5;;++p){
        if(*p && *p!='/')continue;
        const char separator=*p;*p=0;
        FSStat st={0};
        const FSStatus result=FSGetStat(&fs->client,&fs->command,checked,&st,FS_ERROR_FLAG_ALL);
        *p=separator;
        if(result!=FS_STATUS_OK)return response(result);
        if(!(st.flags&FS_STAT_DIRECTORY)||(st.flags&FS_STAT_LINK))return SYS_DENIED;
        if(read_canceled())return SYS_FAILED;
        if(!separator)break;
    }
    const FSStatus result=FSOpenDir(&fs->client,&fs->command,path,handle,FS_ERROR_FLAG_ALL);
    return result==FS_STATUS_OK?SYS_READY:response(result);
}

static bool read_next(InventoryFs *fs,FSDirectoryHandle dir,FSDirectoryEntry *entry,bool *complete)
{
    if(read_canceled())return false;
    if(fs->reads>=SYSTEM_READ_BUDGET){*complete=false;return false;}
    ++fs->reads;
    const FSStatus result=FSReadDir(&fs->client,&fs->command,dir,entry,FS_ERROR_FLAG_ALL);
    fs->terminal=result;
    if((fs->reads&15u)==0)OSSleepTicks(OSMillisecondsToTicks(1));
    if(result!=FS_STATUS_OK && result!=FS_STATUS_END)*complete=false;
    if(result!=FS_STATUS_OK)return false;
    return true;
}
static bool usable(const FSDirectoryEntry *entry)
{
    return !(entry->info.flags&(FS_STAT_LINK|FS_STAT_ENCRYPTED_FILE))&&
        memchr(entry->name,0,sizeof(entry->name))!=NULL;
}

static bool add_entry(const char *name,const char *path,SystemEntryKind kind,bool sized,uint64_t bytes,unsigned selector)
{
    if(pending.count>=SYSTEM_INVENTORY_MAX){pending.partial=true;return false;}
    SystemInventoryEntry *e=&pending.entries[pending.count++];
    *e=(SystemInventoryEntry){.kind=kind,.size_known=sized,.bytes=bytes,.selector=selector};
    snprintf(e->name,sizeof(e->name),"%s",name);
    present_path(e->path,path);
    return true;
}
static SystemReadState scan_sd_dir(InventoryFs *fs,const char *path,bool app,bool visible_rows,
                                   unsigned *found,uint64_t *total,bool *complete)
{
    FSDirectoryHandle dir;
    const SystemReadState status=open_scope(fs,path,&dir);
    if(status!=SYS_READY)return status;
    FSDirectoryEntry entry;
    fs->terminal=FS_STATUS_OK;
    while(read_next(fs,dir,&entry,complete)){
        if(!usable(&entry)||!(entry.info.flags&FS_STAT_FILE)||(entry.info.flags&FS_STAT_DIRECTORY))continue;
        if(!(app?sys_app_archive_name(entry.name):sys_backup_name(entry.name)))continue;
        char full[SYS_PATH_CAP];
        if(!sys_path_join(full,path,entry.name)){*complete=false;continue;}
        ++*found;*total+=entry.info.size;
        if(visible_rows&&!add_entry(entry.name,full,app?SYS_APP_ARCHIVE:SYS_BACKUP_FILE,true,entry.info.size,0)){
            *complete=false;break;
        }
    }
    FSCloseDir(&fs->client,&fs->command,dir,FS_ERROR_FLAG_ALL);
    if(!*found && fs->terminal!=FS_STATUS_OK && fs->terminal!=FS_STATUS_END)return response(fs->terminal);
    return SYS_READY;
}
static void scan_backups(InventoryFs *fs,const char *path)
{
    unsigned found=0;uint64_t total=0;bool complete=true;
    const bool group=job.group>=0;
    pending.state=scan_sd_dir(fs,path,group&&sys_backup_groups[job.group].app,true,&found,&total,&complete);
    if(pending.state!=SYS_READY)return;
    if(!group){
        for(unsigned i=0;i<SYS_BACKUP_GROUP_COUNT&&!read_canceled();++i){
            char child[SYS_PATH_CAP];
            const int n=snprintf(child,sizeof(child),SYS_SD_VOLUME "%s",sys_backup_groups[i].path);
            if(n<=0||n>=(int)sizeof(child)){complete=false;continue;}
            unsigned members=0;uint64_t bytes=0;bool entire=true;
            const SystemReadState s=scan_sd_dir(fs,child,sys_backup_groups[i].app,false,&members,&bytes,&entire);
            if((s!=SYS_READY&&s!=SYS_MISSING)||!entire)complete=false;
            if(s==SYS_READY&&(members||!entire)){
                const char *name=strrchr(child,'/');
                add_entry(name?name+1:child,child,sys_backup_groups[i].app?SYS_APP_FOLDER:SYS_BACKUP_FOLDER,
                          entire,bytes,i);
            }
        }
    }
    pending.partial|=!complete;
}
static void scan_titles(InventoryFs *fs,const char *path)
{
    if(!job.title_root){
        SystemReadState user=SYS_MISSING,core=SYS_MISSING;
        FSDirectoryHandle dir;
        if(!read_canceled() && (user=open_scope(fs,SYS_USER_TITLES,&dir))==SYS_READY){
            FSCloseDir(&fs->client,&fs->command,dir,FS_ERROR_FLAG_ALL);
            add_entry("",SYS_USER_TITLES,SYS_NAND_USER_ROOT,false,0,0);
        }
        if(!read_canceled() && (core=open_scope(fs,SYS_CORE_TITLES,&dir))==SYS_READY){
            FSCloseDir(&fs->client,&fs->command,dir,FS_ERROR_FLAG_ALL);
            add_entry("",SYS_CORE_TITLES,SYS_NAND_CORE_ROOT,false,0,0);
        }
        pending.state=pending.count?SYS_READY:user==SYS_DENIED||core==SYS_DENIED?SYS_DENIED:
            user==SYS_FAILED||core==SYS_FAILED?SYS_FAILED:SYS_MISSING;
        pending.partial=pending.count==1;
        return;
    }
    FSDirectoryHandle dir;
    pending.state=open_scope(fs,path,&dir);
    if(pending.state!=SYS_READY)return;
    FSDirectoryEntry entry;
    bool complete=true;
    fs->terminal=FS_STATUS_OK;
    while(read_next(fs,dir,&entry,&complete)){
        if(!usable(&entry))continue;
        const bool folder=(entry.info.flags&FS_STAT_DIRECTORY)!=0;
        if(job.depth<SYS_TITLE_DEPTH){
            if(!folder||!sys_title_component(job.depth,entry.name))continue;
        }else if(folder||!(entry.info.flags&FS_STAT_FILE)||!sys_title_metadata_file(entry.name))continue;
        char full[SYS_PATH_CAP];
        if(!sys_path_join(full,path,entry.name)){complete=false;continue;}
        if(!add_entry(entry.name,full,folder?SYS_NAND_FOLDER:SYS_NAND_FILE,!folder,
                      folder?0:entry.info.size,0)){complete=false;break;}
    }
    FSCloseDir(&fs->client,&fs->command,dir,FS_ERROR_FLAG_ALL);
    if(!pending.count && fs->terminal!=FS_STATUS_OK && fs->terminal!=FS_STATUS_END)
        pending.state=response(fs->terminal);
    pending.partial|=!complete;
}

static unsigned entry_rank(const SystemInventoryEntry *entry)
{
    const bool app=entry->kind==SYS_APP_ARCHIVE||entry->kind==SYS_APP_FOLDER;
    return (app?2u:0u)+(system_inventory_folder(entry)?0u:1u);
}
static int order_entries(const void *left,const void *right)
{
    const SystemInventoryEntry *a=left,*b=right;
    const unsigned ar=entry_rank(a),br=entry_rank(b);
    if(ar!=br)return ar<br?-1:1;
    const int result=strcmp(a->name,b->name);
    return result?result:strcmp(a->path,b->path);
}

static void *scan(void *unused)
{
    (void)unused;
    OSThread *self=OSGetCurrentThread();
    OSSetThreadAffinity(self,OS_THREAD_ATTRIB_AFFINITY_CPU0|OS_THREAD_ATTRIB_AFFINITY_CPU2);
    if(OSGetThreadPriority(self)<25)OSSetThreadPriority(self,25);
    InventoryFs *fs=calloc(1,sizeof(*fs));
    char path[SYS_PATH_CAP];
    pending.state=SYS_FAILED;
    if(fs && !read_canceled() && request_path(&job,path)){
        FSInit();
        if(FSAddClient(&fs->client,FS_ERROR_FLAG_ALL)>=FS_STATUS_OK){
            FSInitCmdBlock(&fs->command);
            if(job.pane==SYS_PANE_BACKUPS)scan_backups(fs,path);
            else scan_titles(fs,path);
            FSDelClient(&fs->client,FS_ERROR_FLAG_ALL);
        }
    }
    free(fs);
    if(!read_canceled()&&pending.count>1&&!(job.pane==SYS_PANE_NAND&&!job.title_root))
        qsort(pending.entries,pending.count,sizeof(pending.entries[0]),order_entries);
    atomic_store_explicit(&done,true,memory_order_release);
    return NULL;
}
static void prepare_visible(Request target)
{
    current=target;
    char path[SYS_PATH_CAP];
    memset(&visible,0,sizeof(visible));visible.pane=target.pane;visible.state=SYS_LOADING;
    if(request_path(&target,path))present_path(visible.path,path);
}
static void launch(Request target)
{
    prepare_visible(target);
    if(target.pane==SYS_PANE_BACKUPS&&!target.sd){visible.state=SYS_MISSING;return;}
    pending=visible;
    job=target;
    atomic_store(&cancel,false);
    atomic_store(&done,false);
    active=pthread_create(&worker,NULL,scan,NULL)==0;
    if(!active)visible.state=SYS_FAILED;
}
static void schedule(Request target)
{
    if(!active){launch(target);return;}
    prepare_visible(target);
    queued=target;restart=true;
    atomic_store(&cancel,true);
}
void system_inventory_open(SystemPane pane,const char *sd_mount)
{
    if(pane==SYS_PANE_BACKUPS)last_sd_stats=false;
    if(pane==SYS_PANE_BACKUPS||pane==SYS_PANE_NAND)
        schedule((Request){.pane=pane,.sd=sys_sd_mounted(sd_mount),.group=-1});
}
void system_inventory_close(void)
{
    if(active)atomic_store(&cancel,true);
    restart=false;
    visible.pane=SYS_PANE_CLOSED;
    current.pane=SYS_PANE_CLOSED;
}
void system_inventory_shutdown(void)
{
    system_inventory_close();
    if(active){pthread_join(worker,NULL);active=false;}
}
bool system_inventory_tick(void)
{
    if(!active||!atomic_load_explicit(&done,memory_order_acquire))return false;
    pthread_join(worker,NULL);
    active=false;
    if(!read_canceled()&&!restart&&visible.pane!=SYS_PANE_CLOSED) {
        visible=pending;
        if(job.pane==SYS_PANE_BACKUPS && job.group<0){
            last_sd_stats=visible.state==SYS_READY&&!visible.partial;
            sd_bytes=0;
            for(unsigned i=0;i<visible.count;++i){
                const SystemInventoryEntry *e=&visible.entries[i];
                if(e->kind!=SYS_BACKUP_FILE && e->kind!=SYS_BACKUP_FOLDER)continue;
                if(e->size_known)sd_bytes+=e->bytes;
                else last_sd_stats=false;
            }
        }
    }
    if(restart){restart=false;launch(queued);}
    return visible.pane!=SYS_PANE_CLOSED;
}
bool system_inventory_enter(unsigned index)
{
    if(visible.state!=SYS_READY||index>=visible.count)return false;
    const SystemInventoryEntry *e=&visible.entries[index];
    Request target=current;
    if((e->kind==SYS_BACKUP_FOLDER||e->kind==SYS_APP_FOLDER)&&current.pane==SYS_PANE_BACKUPS&&
       current.group<0&&e->selector<SYS_BACKUP_GROUP_COUNT)target.group=(int)e->selector;
    else if((e->kind==SYS_NAND_USER_ROOT||e->kind==SYS_NAND_CORE_ROOT)&&current.pane==SYS_PANE_NAND&&
            !current.title_root){target.title_root=true;target.core=e->kind==SYS_NAND_CORE_ROOT;target.depth=0;}
    else if(e->kind==SYS_NAND_FOLDER&&current.pane==SYS_PANE_NAND&&current.title_root&&
            target.depth<SYS_TITLE_DEPTH&&sys_title_component(target.depth,e->name)){
        const size_t n=strlen(e->name);
        memcpy(target.part[target.depth],e->name,n+1);++target.depth;
    }else return false;
    schedule(target);
    return true;
}
bool system_inventory_up(void)
{
    Request target=current;
    if(target.pane==SYS_PANE_BACKUPS&&target.group>=0)target.group=-1;
    else if(target.pane==SYS_PANE_NAND&&target.title_root){
        if(target.depth)--target.depth;
        else target.title_root=false;
    }else return false;
    schedule(target);
    return true;
}
bool system_inventory_reload(void)
{
    if(active||visible.pane==SYS_PANE_CLOSED)return false;
    launch(current);
    return true;
}
bool system_inventory_sd_stats(uint64_t *bytes)
{
    if(!bytes||!last_sd_stats)return false;
    *bytes=sd_bytes;return true;
}
