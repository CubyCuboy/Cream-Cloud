"""Received image regression: decode and fit a full-HD preview into the SD viewer."""
from pathlib import Path
import os
import shutil
import struct
import subprocess
import tempfile
import zlib

root=Path(__file__).resolve().parents[1]
ui=(root/"ui.c").read_text(encoding="utf-8")
media=(root/"media.c").read_text(encoding="utf-8")
def take(s,a,b):
    start=s.index(a)
    return s[start:s.index(b,start)]

files=take(ui,"static void draw_files(", "    static const uint32_t colors[]")
assert "gallery_picture(" in files and "memcpy(" not in files
scale=take(ui,"static Rect gallery_fit(","static void gallery_expand_icon(")
code=r"""
#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#ifndef S_ISREG
#define S_ISREG(mode) (((mode)&_S_IFMT)==_S_IFREG)
#endif
#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_PNG
#define STBI_MAX_DIMENSIONS 4096
#include "third_party/stb_image.h"
enum { WIDTH=854,HEIGHT=480 };
typedef struct { int x,y,w,h; } Rect;
#include "material_clip.h"
static CcContentClip content_clip;
#define CC_SC_CONTENT_CLIP 1
typedef struct {int k;}UiView;
void audio_scroll_step(bool horizontal,int direction){(void)horizontal;(void)direction;}
#include "scroll_viewport.inc"
static int sc_scope(const UiView *v){return v->k;}
static int sc_context(const UiView *v){return v->k;}
enum {CAPTURE_STRIDE=WIDTH*3};
static uint32_t storage[16+WIDTH*HEIGHT+16],*canvas=storage+16;
static uint32_t pixels[1920*1080];
static uint8_t *capture;
""" + take(ui,"static void horizontal(int x, int y, int width, uint32_t color)\n{","static uint32_t icon_mix(") + r"""
static bool has_preview(const char *path){return !!path;}
""" + take(media,"static void decode_image(","static bool thumbnail_album_picture(") + scale + r"""
int main(void){
    const Rect well={44,126,766,254};
    unsigned w=0,h=0;
    decode_image("valid.png",pixels,1920,1080,&w,&h);
    assert(w==1920 && h==1080);
    assert(pixels[0]==0xABCDEFFF && pixels[w*h-1]==pixels[0]);
    for(unsigned i=0;i<sizeof(storage)/sizeof(storage[0]);++i)storage[i]=0xDEADBEEF;
    gallery_picture(well,pixels,w,h);
    assert(canvas[(well.y+well.h/2)*WIDTH+well.x+well.w/2]==0xABCDEFFF);
    for(int y=0;y<HEIGHT;++y)for(int x=0;x<WIDTH;++x)
        if(x<well.x||x>=well.x+well.w||y<well.y||y>=well.y+well.h)
            assert(canvas[y*WIDTH+x]==0xDEADBEEF);
    for(int i=0;i<16;++i)assert(storage[i]==0xDEADBEEF && storage[16+WIDTH*HEIGHT+i]==0xDEADBEEF);
    /* A partly visible gallery thumbnail must not paint adjoining controls. */
    const Rect rail={240,180,84,45};UiView v={SC_RECEIVED};
    sc_open(v.k,rail,45,1,1,0,3,0);sc_close();
    assert(ui_scroll_begin(&v,1,250,185,100));
    sc_open(v.k,rail,45,1,1,0,3,0);
    for(unsigned i=0;i<sizeof(storage)/sizeof(storage[0]);++i)storage[i]=0xDEADBEEF;
    gallery_picture(well,pixels,w,h);
    for(int y=0;y<HEIGHT;++y)for(int x=0;x<WIDTH;++x)
        assert(canvas[y*WIDTH+x]==(sc_point(x,y)?0xABCDEFFF:0xDEADBEEF));
    for(int i=0;i<16;++i)assert(storage[i]==0xDEADBEEF && storage[16+WIDTH*HEIGHT+i]==0xDEADBEEF);
    /* The picker uses a rounded inner mask in addition to sc_clip. A
       partly visible raster must never cover the material bezel. */
    for(unsigned i=0;i<sizeof(storage)/sizeof(storage[0]);++i)storage[i]=0xDEADBEEF;
    const unsigned scope=cc_content_begin(&content_clip,cc_content_mask(rail,12,3,1,false));
    gallery_picture(well,pixels,w,h);
    for(int y=0;y<HEIGHT;++y)for(int x=0;x<WIDTH;++x)
        assert(canvas[y*WIDTH+x]==(sc_point(x,y)?0xABCDEFFF:0xDEADBEEF));
    assert(canvas[(rail.y+rail.h/2)*WIDTH+rail.x+rail.w/2]==0xABCDEFFF);
    assert(canvas[rail.y*WIDTH+rail.x]==0xDEADBEEF);
    for(int i=0;i<16;++i)assert(storage[i]==0xDEADBEEF && storage[16+WIDTH*HEIGHT+i]==0xDEADBEEF);
    cc_content_end(&content_clip,scope);
    sc_close();
    decode_image("large.png",pixels,1920,1080,&w,&h);
    assert(w==0 && h==0);
    decode_image("invalid.png",pixels,1920,1080,&w,&h);
    assert(w==0 && h==0);
    return 0;
}
"""
def chunk(kind,data):
    return struct.pack(">I",len(data))+kind+data+struct.pack(">I",zlib.crc32(kind+data)&0xffffffff)
def png(w,h,raw):
    return (b"\x89PNG\r\n\x1a\n"+chunk(b"IHDR",struct.pack(">IIBBBBB",w,h,8,2,0,0,0))+
            chunk(b"IDAT",zlib.compress(raw))+chunk(b"IEND",b""))
with tempfile.TemporaryDirectory() as d:
    temp=Path(d)
    (temp/"check.c").write_text(code,encoding="ascii")
    (temp/"valid.png").write_bytes(png(1920,1080,(b"\0"+b"\xab\xcd\xef"*1920)*1080))
    (temp/"large.png").write_bytes(png(4096,4096,b""))
    (temp/"invalid.png").write_bytes(b"\x89PNG\r\n\x1a\n\x00")
    exe=temp/("check.exe" if os.name=="nt" else "check")
    args=["cl","/nologo","/std:c11","/I"+str(root),"check.c"] if shutil.which("cl") else \
         ["cc","-std=c11","-I"+str(root),"check.c","-lm","-o",str(exe)]
    subprocess.run(args,check=True,cwd=temp)
    subprocess.run([str(exe)],check=True,cwd=temp)
print("Full-HD received preview fits safely; oversized and invalid images are rejected.")
