"""Use synthetic folder listings to verify the actual browser carousel admission."""
from pathlib import Path
import os, shutil, subprocess, tempfile
root=Path(__file__).resolve().parents[1]
f=(root/'file_browser.c').read_text('utf8');media=(root/'media.c').read_text('utf8')
main=(root/'main.c').read_text('utf8');ui=(root/'ui.c').read_text('utf8')
begin=f.index('bool file_browser_open_media(')
folder=f[begin:f.index('bool file_browser_entry_openable(',begin)]
assert 'file_browser_entry_openable(entry)&&(confirm || (hit >= 0 && (size_t)hit<files->count))' in main
a=ui.index('    if (view->files_open && !view->queue_open && !view->settings_open) {')
b=ui.index('    if (view->sent_open',a)
assert 'contains(drive_extra,x,y)' not in ui[a:b]
assert 'shortcut_id(drive_extra,CC_TX_L_REFRESH_0525)' not in ui
assert 'view.file_storage=false;view.file_preview=false;ui_files_return(&view)' in main
assert 'if(folder_entries)return 0;' in media and '!media_folder_view()&&contains(viewer_delete' in ui
assert 'requested=SIZE_MAX' in media and 'single_received=true' in media
assert 'if(viewing_browser_file){media_close_folder();file_browser_close();' in main
assert '&&files->count==files_bookmark.count' in ui
source=r"""
#include <assert.h>
#include <stdbool.h>
#include <stdlib.h>
#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include <sys/stat.h>
#include "media.h"
typedef struct {char name[256];uint64_t size;int64_t date;unsigned kind;bool folder;} BrowserEntry;
typedef struct {size_t count;BrowserEntry *entries;} BrowserView;
enum{FILE_ONLINE=4};
static BrowserView view;
static bool active,stale;static bool available=true;
static bool listed_parent(void){return true;}
const char *media_mime(const char *n){
    const char *dot=strrchr(n,'.');if(!dot)return "";
    if(!strcmp(dot,".mp3"))return "audio/mpeg";
    if(!strcmp(dot,".mp4"))return "video/mp4";
    if(!strcmp(dot,".jpg"))return "image/jpeg";
    if(!strcmp(dot,".zip"))return "application/zip";
    return "";
}
bool media_playable(const char *name){const char *m=media_mime(name);return !strncmp(m,"audio/",6)||!strncmp(m,"video/",6);}
static bool listed_path(size_t i,char *path,size_t cap){
    if(i==3)return false;int n=snprintf(path,cap,"sd:/folder/%s",view.entries[i].name);return n>=0&&(size_t)n<cap;
}
#ifdef _WIN32
#define TEST_REG _S_IFREG
#else
#define TEST_REG 0100000
#endif
#ifndef S_ISREG
#define S_ISREG(x) (((x)&_S_IFMT)==_S_IFREG)
#endif
static int read_stat(const char *path,struct stat *s){
    if(stale)return -1;
    memset(s,0,sizeof(*s));s->st_size=9876;s->st_mtime=77;
    s->st_mode=TEST_REG;
    return 0;
}
static MediaItem *opened;static size_t opened_count,opened_selected;
bool media_open_folder(MediaItem *items,size_t count,size_t index){
    if(!items||index>=count)return false;opened=items;opened_count=count;opened_selected=index;return true;
}
"""+folder+r"""
int main(void){
    enum{N=730};
    BrowserEntry entries[N]={0};
    view=(BrowserView){N,entries};
    for(size_t i=0;i<N;i++){
        snprintf(entries[i].name,sizeof(entries[i].name),"file%04zu.%s",i,i%3==0?"jpg":i%3==1?"mp4":"mp3");
        entries[i].size=i;entries[i].date=10+i;
    }
    entries[0].folder=true;
    entries[1].kind=FILE_ONLINE;
    strcpy(entries[2].name,"backup.zip");
    /* Index 3's full path is invalid, so it isn't handed to the player. */
    assert(!file_browser_open_media(0)&&!file_browser_open_media(1)&&!file_browser_open_media(2)&&!file_browser_open_media(3));
    assert(file_browser_open_media(600));
    assert(opened_count==N-4&&opened_selected==596&&opened_count>512);
    assert(!strcmp(opened[0].name,"file0004.mp4")&&!strcmp(opened[596].name,"file0600.jpg"));
    assert(opened[596].date==77&&opened[596].bytes==9876);
    assert(opened[597].date==611&&opened[597].bytes==601);
    for(size_t i=0;i<opened_count;i++)assert(strstr(opened[i].path,"sd:/folder/")&&strstr(opened[i].origin,"SD"));
    free(opened);opened=NULL;stale=true;
    assert(!file_browser_open_media(600)&&!opened);
    stale=false;active=true;assert(!file_browser_open_media(600));
    puts("Files: full same-folder ordered media snapshot (>512), selected identity, private and stale files excluded.");
}
"""
with tempfile.TemporaryDirectory() as td:
    d=Path(td);(d/'check.c').write_text(source,'utf8')
    exe='check.exe' if os.name=='nt' else 'check'
    cmd=['cl','/nologo','/std:c11','/utf-8','/I'+str(root),'check.c'] if shutil.which('cl') else ['cc','-std=gnu11','-I',str(root),'check.c','-o',exe]
    subprocess.run(cmd,cwd=d,check=True);subprocess.run([str(d/exe)],cwd=d,check=True)
