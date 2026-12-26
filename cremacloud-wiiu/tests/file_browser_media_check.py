"""Native file admission and Gallery reuse without opening real user media."""
from pathlib import Path
import tempfile,os,shutil,subprocess
root=Path(__file__).resolve().parents[1]
f=(root/'file_browser.c').read_text('utf8')
main=(root/'main.c').read_text('utf8')
ui=(root/'ui.c').read_text('utf8')
assert 'file_browser_entry_openable(entry)&&(confirm' in main
assert 'view.gallery=view.received_images=view.media_detail=true;' in main
assert 'view.files_open=true;view.files_origin=false;' in main
assert 'file_browser_entry_openable(item)' in ui
assert 'const Rect back=files_back_rect()' in ui
assert 'contains(files_row_rect(i),x,y)' in ui and 'Rect row = sc_box(files_row_rect(i));' in ui
assert 'if(compact_drawer)r.x=48;r.w=70' in ui
assert 'const int left_x=compact_drawer?48:36' in ui
assert 'if(files->loading)return UI_NONE;' in ui
assert 'cc_text(CC_TX_FILES_EMPTY)' in ui
assert 'view.file_storage_focus && confirm' not in main
code=r"""
#include <assert.h>
#include <string.h>
#include <stdio.h>
#include <stdbool.h>
typedef struct{char name[256];unsigned kind;bool folder;}BrowserEntry;
enum{FILE_ONLINE=4};
static const char *media_mime(const char*n){
 const char *dot=strrchr(n,'.');if(!dot)return "unknown";
 if(!strcmp(dot,".mp3"))return "audio/mpeg";if(!strcmp(dot,".mp4"))return "video/mp4";
 if(!strcmp(dot,".jpg"))return "image/jpeg";if(!strcmp(dot,".zip"))return "application/zip";
 return "unknown";
}
static bool media_playable(const char*n){const char*m=media_mime(n);return !strncmp(m,"audio/",6)||!strncmp(m,"video/",6);}
"""+f[f.index('bool file_browser_entry_openable('):]+r"""
int main(void){
 BrowserEntry e={0};
 assert(!file_browser_entry_openable(NULL));assert(!file_browser_entry_openable(&e));
 e.folder=true;assert(file_browser_entry_openable(&e));e.folder=false;
 strcpy(e.name,"example.mp4");assert(file_browser_entry_openable(&e));
 strcpy(e.name,"example.mp3");assert(file_browser_entry_openable(&e));
 strcpy(e.name,"example.jpg");assert(file_browser_entry_openable(&e));
 strcpy(e.name,"example.zip");assert(file_browser_entry_openable(&e));e.kind=FILE_ONLINE;
 assert(!file_browser_entry_openable(&e));strcpy(e.name,"example.mp3");assert(!file_browser_entry_openable(&e));
 e.folder=true;assert(file_browser_entry_openable(&e));
 puts("Shared native file open admission: supported media, local private backups fenced, empty state inert.");
}
"""
with tempfile.TemporaryDirectory() as td:
 p=Path(td);(p/'check.c').write_text(code,'utf8')
 cmd=['cl','/nologo','/std:c11','/utf-8','/I'+str(root),'check.c'] if shutil.which('cl') else ['cc','-std=c11','-I',str(root),'check.c','-o','check']
 subprocess.run(cmd,cwd=p,check=True);subprocess.run([str(p/('check.exe' if os.name=='nt' else 'check'))],cwd=p,check=True)
