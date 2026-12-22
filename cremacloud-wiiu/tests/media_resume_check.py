"""Check bounded bookmark identity, atomic storage and explicit resume choices."""
from pathlib import Path
from locale_fixture import tx, spanish_c, EN
import os, shutil, subprocess, tempfile
root=Path(__file__).resolve().parents[1]
src=r"""
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/stat.h>
#ifdef _WIN32
#include <direct.h>
#define S_ISREG(mode) (((mode)&_S_IFMT)==_S_IFREG)
#endif
#include "media_resume.h"
int main(int argc,char **argv){
    assert(argc==2);
    MediaItem file={0};strcpy(file.path,"/sd/CreamCloud SD/Multimedia/video.mp4");
    file.bytes=1024;file.date=1234;
    const char *dir=argv[1];
    assert(!resume_read(dir,&file));
    assert(resume_write(dir,&file,12345,90000));
    assert(resume_read(dir,&file)==12345);
    file.bytes++;assert(!resume_read(dir,&file));file.bytes--;
    file.date++;assert(!resume_read(dir,&file));file.date--;
    char path[768];assert(resume_file_path(dir,file.path,path));
    FILE *f=fopen(path,"r+b");assert(f);assert(!fseek(f,28,SEEK_SET));fputc(99,f);fclose(f);
    assert(!resume_read(dir,&file));
    assert(resume_write(dir,&file,89900,90000));assert(!resume_read(dir,&file));
    assert(resume_write(dir,&file,1000,90000));assert(!resume_read(dir,&file));
    assert(resume_write(dir,&file,100000,90000));assert(!resume_read(dir,&file));
    assert(resume_write(dir,&file,30000,90000));assert(resume_read(dir,&file)==30000);
    MediaItem other=file;char other_path[768];
    for(unsigned i=0;;++i){
        snprintf(other.path,sizeof(other.path),"/sd/collision/%u.mp4",i);
        assert(resume_file_path(dir,other.path,other_path));
        if(!strcmp(path,other_path))break;
    }
    assert(!resume_read(dir,&other));
    assert(resume_write(dir,&other,5000,90000));
    assert(!resume_read(dir,&file)&&resume_read(dir,&other)==5000);
    for(unsigned i=0;i<256;++i){
        snprintf(other.path,sizeof(other.path),"/sd/clip/%u",i);
        assert(resume_write(dir,&other,5000,90000));
    }
    return 0;
}
"""
with tempfile.TemporaryDirectory() as temp:
    temp=Path(temp);folder=temp/"resume";folder.mkdir()
    for file in ("media_resume.h","media.h","thumb_disk.h"):
        shutil.copyfile(root/file,temp/file)
    (temp/"check.c").write_text(src,encoding="ascii")
    exe="check.exe" if os.name=="nt" else "check"
    cmd=["cl","/nologo","/std:c11","check.c"] if shutil.which("cl") else ["cc","-std=c11","check.c","-o",exe]
    subprocess.run(cmd,cwd=temp,check=True)
    subprocess.run([str(temp/exe),str(folder)],cwd=temp,check=True)
    assert len(list(folder.iterdir()))<=128
main=(root/"main.c").read_text(encoding="utf8")
ui=(root/"ui.c").read_text(encoding="utf8")
media=(root/"media.c").read_text(encoding="utf8")
assert "video_play_from(restart?0:media_resume_position());" in main
vid=(root/"video.c").read_text(encoding="utf8")
assert "request_seek(resume,true)" in vid
assert "if(!only_idle || atomic_load(&jump)<0)" in vid
assert "video_seek_absolute(milliseconds);\n    atomic_store(&paused,false);" in vid
assert "media_resume_busy()" in main and "media_resume_lookup(clip)" in main
assert tx("X  Desde el inicio") in ui and tx("A  Continuar %d:%02d") in ui
assert "pthread_create(&bookmark_worker" in media
print("Bookmark source identity, collision, recovery, bounded storage and explicit resume controls passed.")
