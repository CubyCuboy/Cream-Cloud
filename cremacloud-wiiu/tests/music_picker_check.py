"""Native picker core: real host fixture folders, format validation and safe copying."""
from pathlib import Path
import os, shutil, subprocess, tempfile

root = Path(__file__).resolve().parents[1]
audio = (root / "audio.c").read_text(encoding="utf-8")
start = audio.index("enum { MUSIC_PICK_LIMIT")
end = audio.index("static bool picker_warm_rockola",start)
source = r'''
#include <assert.h>
#include <stdint.h>
#include <stdlib.h>
#include <sys/stat.h>
#include <errno.h>
#include "cream_paths.h"
#include "music_picker.h"
#include "music_wav.h"
#if defined(_WIN32)
#include <direct.h>
#include <io.h>
#define lstat stat
#define S_ISDIR(m) (((m) & _S_IFMT) == _S_IFDIR)
#define S_ISREG(m) (((m) & _S_IFMT) == _S_IFREG)
#define strcasecmp _stricmp
#ifndef ENOTSUP
#define ENOTSUP EINVAL
#endif
#define MAKE_DIR _mkdir
struct dirent {char d_name[256];};
typedef struct {intptr_t handle;struct _finddata_t data;struct dirent entry;bool first;} DIR;
static DIR *opendir(const char *path) {
    DIR *d=calloc(1,sizeof(*d));assert(d);
    char pattern[900];snprintf(pattern,sizeof(pattern),"%s/*",path);
    d->handle=_findfirst(pattern,&d->data);
    if(d->handle==-1){free(d);return NULL;}
    d->first=true;
    return d;
}
static struct dirent *readdir(DIR *d) {
    if(!d->first && _findnext(d->handle,&d->data))return NULL;
    d->first=false;snprintf(d->entry.d_name,sizeof(d->entry.d_name),"%s",d->data.name);
    return &d->entry;
}
static void closedir(DIR *d){_findclose(d->handle);free(d);}
#else
#define _POSIX_C_SOURCE 200809L
#include <dirent.h>
#include <strings.h>
#define MAKE_DIR(p) mkdir(p,0700)
int lstat(const char *,struct stat *);
#endif
typedef bool atomic_bool;
typedef int pthread_t;
#define atomic_load(p) (*(p))
static char mount_path[]="fixture";
typedef struct drmp3 drmp3;
typedef int16_t Sint16;
static void audio_path(char out[440],const char *name){snprintf(out,440,"%s" CREAM_CONFIG_DIR "/%s",mount_path,name);}
static bool music_valid(const char *path,bool wave){
    FILE *f=fopen(path,"rb");if(!f)return false;
    MusicWav m;bool ok=wave && music_wav_open(f,&m);fclose(f);return ok;
}
''' + audio[start:end] + r'''
static void mkdir_ok(const char *path){assert(!MAKE_DIR(path));}
static FILE *make(const char *path) {FILE *f=fopen(path,"wb");assert(f);return f;}
static void wav(FILE *f)
{
    const unsigned char data[]={'R','I','F','F',40,0,0,0,'W','A','V','E','f','m','t',' ',16,0,0,0,
        1,0,2,0,0xc0,0x5d,0,0,0,0x77,1,0,4,0,16,0,'d','a','t','a',4,0,0,0,1,2,3,4};
    assert(fwrite(data,1,sizeof(data),f)==sizeof(data));
    assert(!fclose(f));
}
int main(void)
{
    assert(!music_picker_component("..") && !music_picker_component("some/folder") &&
           !music_picker_component("sd:/escape") && !music_picker_component(".hidden"));
    mkdir_ok("fixture");mkdir_ok("fixture/CreamCloud SD");mkdir_ok("fixture/CreamCloud SD/Multimedia");
    mkdir_ok("fixture/Music");mkdir_ok("fixture/Music/Otra");
    mkdir_ok("fixture/wiiu");mkdir_ok("fixture/wiiu/apps");mkdir_ok("fixture/wiiu/apps/Cream_Cloud");
    mkdir_ok("fixture" CREAM_CONFIG_DIR);mkdir_ok("fixture" CREAM_CONFIG_DIR "/music");
    mkdir_ok("fixture/CreamCloud SD/Multimedia/Sub");
    wav(make("fixture/CreamCloud SD/Multimedia/1234567890abcdef_Taza.wav"));
    fclose(make("fixture/CreamCloud SD/Multimedia/imagen.png"));
    fclose(make("fixture/CreamCloud SD/Multimedia/no-disponible.opus"));
    wav(make("fixture/Music/Otra/Otra.wav"));
    assert(audio_picker_open()==2 && !strcmp(audio_picker_folder(),CREAM_MEDIA_DIR));
    assert(audio_picker_kind(0)==MUSIC_PICK_FOLDER && !strcmp(audio_picker_name(1),"Taza.wav"));
    assert(audio_picker_enter(0) && audio_picker_count()==0);
    assert(audio_picker_go_up() && audio_picker_go_up() && audio_picker_go_up());
    assert(!audio_picker_has_parent() && !audio_picker_go_up() && !strcmp(audio_picker_folder(),"/"));
    size_t i=0;for(;i<picker_count && strcmp(audio_picker_name(i),"Music");++i);
    assert(i<picker_count && audio_picker_enter(i) && audio_picker_enter(0));
    assert(!strcmp(audio_picker_folder(),"/Music/Otra") && !strcmp(audio_picker_name(0),"Otra.wav"));
    assert(audio_picker_open()==2);
    picker_import.kind=MUSIC_PICK_WAV;
    snprintf(picker_import.source,sizeof(picker_import.source),"fixture/CreamCloud SD/Multimedia/1234567890abcdef_Taza.wav");
    snprintf(picker_import.name,sizeof(picker_import.name),"Taza.wav");
    assert(picker_copy() && picker_copy());
    FILE *source=fopen(picker_import.source,"rb");assert(source);fclose(source);
    FILE *dest=fopen("fixture" CREAM_CONFIG_DIR "/music/Taza.wav","rb");assert(dest);
    MusicWav m;assert(music_wav_open(dest,&m));fclose(dest);
    dest=fopen("fixture" CREAM_CONFIG_DIR "/music/Taza (2).wav","rb");assert(dest);fclose(dest);
    picker_import.cancel=true;
    assert(!picker_copy());
    assert(!fopen("fixture" CREAM_CONFIG_DIR "/music/Taza (3).wav","rb"));
    assert(!fopen("fixture" CREAM_CONFIG_DIR "/music/Taza (3).wav.pick.part","rb"));
    free(picker_entries);
    return 0;
}
'''
with tempfile.TemporaryDirectory() as temp:
    p=Path(temp)
    (p/"check.c").write_text(source,encoding="utf-8")
    for header in ("cream_paths.h","music_picker.h","music_wav.h","localization.h","localization_catalog.inc"):
        shutil.copyfile(root/header,p/header)
    name="check.exe" if os.name=="nt" else "check"
    args=["cl","/nologo","/std:c11","check.c"] if shutil.which("cl") else ["cc","-std=c11","check.c","-o",name]
    subprocess.run(args,cwd=p,check=True)
    subprocess.run([str(p/name)],cwd=p,check=True)
print("Received default, SD navigation, compatible filtering, safe copy and cancellation passed.")
