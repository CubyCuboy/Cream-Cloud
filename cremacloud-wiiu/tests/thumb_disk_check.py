"""Test exact SD thumbnail codec in a private temporary directory; no real SD."""
from pathlib import Path
import os
import shutil
import subprocess
import tempfile

base=Path(__file__).resolve().parents[1]
src=r"""
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <stdbool.h>
#include <sys/stat.h>
#ifdef _WIN32
#include <direct.h>
#define S_ISREG(mode) (((mode)&_S_IFMT)==_S_IFREG)
#define MKDIR(path) _mkdir(path)
#else
#define MKDIR(path) mkdir(path,0777)
#endif
#include "thumb_disk.h"
int main(int argc,char **argv) {
    assert(argc==2); const char *dir=argv[1];
    const char *path="/sd/wiiu/screenshots/Capture 01.png";
    uint32_t pixels[TD_MAX_W*TD_MAX_H],out[TD_MAX_W*TD_MAX_H];
    char file[768],tmp[768],same[600];unsigned w,h;
    for(size_t i=0;i<sizeof(pixels)/4;++i)pixels[i]=(uint32_t)(i*269u)^0xaabbccffu;
    assert(td_key_path(dir,path,file)&&td_part_path(dir,tmp));
    assert(td_encode(dir,path,123456789,1700000000,pixels,TD_MAX_W,TD_MAX_H));
    assert(td_decode(dir,path,123456789,1700000000,out,&w,&h));
    assert(w==TD_MAX_W && h==TD_MAX_H && !memcmp(pixels,out,sizeof(pixels)));
    assert(!td_decode(dir,path,123456790,1700000000,out,&w,&h) && !w && !h);
    assert(!td_decode(dir,path,123456789,1700000001,out,&w,&h));
    /* Find another exact path mapped to same slot; full source identity
     * must reject collision even when size and mtime are identical. */
    for(unsigned i=0;;++i){
        snprintf(same,sizeof(same),"/sd/collision/%u.mp4",i);
        if(td_hash(path,strlen(path))%TD_SLOTS==td_hash(same,strlen(same))%TD_SLOTS)break;
    }
    assert(!td_decode(dir,same,123456789,1700000000,out,&w,&h));
    assert(td_encode(dir,same,123456789,1700000000,pixels,3,2));
    assert(!td_decode(dir,path,123456789,1700000000,out,&w,&h));
    assert(td_decode(dir,same,123456789,1700000000,out,&w,&h)&&w==3&&h==2);
    FILE *f=fopen(file,"r+b");assert(f);assert(!fseek(f,-1,SEEK_END));fputc(0,f);fclose(f);
    assert(!td_decode(dir,same,123456789,1700000000,out,&w,&h));
    assert(td_encode(dir,same,123456789,1700000000,pixels,3,2));
    f=fopen(tmp,"wb");assert(f);fputs("incomplete",f);fclose(f);
    assert(td_decode(dir,same,123456789,1700000000,out,&w,&h));
    assert(td_encode(dir,same,123456789,1700000000,pixels,4,2));
    assert(!fopen(tmp,"rb"));
    assert(!td_encode(dir,same,123456789,1700000000,pixels,TD_MAX_W+1,1));
    unsigned d,sw,sh;
    assert(td_encode_info(dir,same,42,11,pixels,0,0,154000,0,0));
    assert(td_decode_info(dir,same,42,11,out,&w,&h,&d,&sw,&sh));
    assert(!w&&!h&&d==154000&&!sw&&!sh);
    assert(td_encode_info(dir,same,42,11,pixels,4,2,154000,1920,1080));
    assert(td_decode_info(dir,same,42,11,out,&w,&h,&d,&sw,&sh));
    assert(w==4&&h==2&&d==154000&&sw==1920&&sh==1080);
    f=fopen(file,"r+b");assert(f);assert(!fseek(f,48,SEEK_SET));fputc(1,f);fclose(f);
    assert(!td_decode_info(dir,same,42,11,out,&w,&h,&d,&sw,&sh));
    assert(td_known_name("000.bin")&&td_known_name("255.bin")&&td_known_name("pending.tmp"));
    assert(!td_known_name("256.bin")&&!td_known_name("../000")&&!td_known_name("game-001.bin"));
    /* Fill every slot via independent path names. Directory remains bounded
     * by fixed filenames regardless of how many distinct files are seen. */
    for(unsigned i=0;i<384;++i) {
        snprintf(same,sizeof(same),"/sd/gallery/%u.jpg",i);
        assert(td_encode(dir,same,987654,1700000000,pixels,2,2));
    }
    return 0;
}
"""
with tempfile.TemporaryDirectory() as tmp:
    root=Path(tmp)
    (root/"check.c").write_text(src,encoding="ascii")
    shutil.copyfile(base/"thumb_disk.h",root/"thumb_disk.h")
    cache=root/"cache"
    cache.mkdir()
    exe="check.exe" if os.name=="nt" else "check"
    cmd=["cl","/nologo","/std:c11","check.c"] if shutil.which("cl") else ["cc","-std=c11","check.c","-o",exe]
    subprocess.run(cmd,cwd=root,check=True)
    subprocess.run([str(root/exe),str(cache)],cwd=root,check=True)
    files=list(cache.iterdir())
    assert len(files)<=256 and sum(p.stat().st_size for p in files)<=256*(56+599+132*70*4)
    assert all(p.name.endswith(".bin") for p in files)
print("SD thumbnail round-trip, stale source, hash collision, corruption, interrupted write and bounded files passed.")

