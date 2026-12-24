"""Exercise actual APIC decoder and both native view-size caches on synthetic JPEG/PNG."""
from pathlib import Path
import base64,os,shutil,struct,subprocess,tempfile,zlib
root=Path(__file__).resolve().parents[1]
src=(root/'audio.c').read_text(encoding='utf8')
def code(a,b):
 s=src.index(a);return src[s:src.index(b,s)]
def tag(image,mime):
 body=b'\0'+mime+b'\0\3\0'+image
 frames=b'APIC'+len(body).to_bytes(4,'big')+b'\0\0'+body
 n=len(frames);return b'ID3\3\0\0'+bytes((n>>s)&127 for s in (21,14,7,0))+frames
def chunk(typ,data):
 return struct.pack('>I',len(data))+typ+data+struct.pack('>I',zlib.crc32(typ+data))
def checker(n):
 row0=b'\0'+(b'\0\xff'*(n//2));row1=b'\0'+(b'\xff\0'*(n//2))
 return b'\x89PNG\r\n\x1a\n'+chunk(b'IHDR',struct.pack('>IIBBBBB',n,n,8,0,0,0,0))+chunk(b'IDAT',zlib.compress((row0+row1)*(n//2)))+chunk(b'IEND',b'')
jpeg=base64.b64decode('/9j/4AAQSkZJRgABAQAAAQABAAD/2wBDAAMCAgMCAgMDAwMEAwMEBQgFBQQEBQoHBwYIDAoMDAsKCwsNDhIQDQ4RDgsLEBYQERMUFRUVDA8XGBYUGBIUFRT/2wBDAQMEBAUEBQkFBQkUDQsNFBQUFBQUFBQUFBQUFBQUFBQUFBQUFBQUFBQUFBQUFBQUFBQUFBQUFBQUFBQUFBQUFBT/wAARCAAIABADASIAAhEBAxEB/8QAFQABAQAAAAAAAAAAAAAAAAAAAAb/xAAUEAEAAAAAAAAAAAAAAAAAAAAA/8QAFQEBAQAAAAAAAAAAAAAAAAAABwj/xAAUEQEAAAAAAAAAAAAAAAAAAAAA/9oADAMBAAIRAxEAPwCfAF6PH//Z')
c=r"""
#include "music_art.h"
#include "music_metadata.h"
#include "album_raster.h"
#include <assert.h>
typedef unsigned atomic_uint; /* only unused spectrum declaration is included; no atomics on this synchronous host entry */
#define AUDIO_SPECTRUM_BARS 8
static const char *audio_current(void){return "test filename";} /* only metadata fallback in extracted entry */
"""+code("#define STB_IMAGE_STATIC","#include <SDL.h>")+code("typedef struct { uint32_t big[","void audio_music_spectrum(")+r"""
int main(void){
 unsigned w,h; const uint32_t *p;
 audio_update_preview_art("hi.mp3");
 p=audio_preview_art(true,&w,&h);assert(p && w==ALBUM_FULL && h==ALBUM_FULL);
 for(size_t i=0;i<w*h;++i)assert((p[i]>>24)>=120&&(p[i]>>24)<=135);
 assert(audio_preview_art(false,&w,&h) && w==ALBUM_NORMAL && h==ALBUM_NORMAL);
 /* Already loaded: the same cached image remains available after file goes away. */
 assert(rename("hi.mp3","hi.moved")==0);
 assert(p==audio_preview_art(true,&w,&h));cover_set_path(&track_cover,"hi.moved");
 assert(audio_music_art(false,&w,&h)&&w==91&&h==91);
 p=audio_music_art(true,&w,&h);assert(p&&w==29&&h==29);
 for(size_t i=0;i<w*h;++i)assert((p[i]>>24)>=120&&(p[i]>>24)<=135);
 audio_update_preview_art("panorama.mp3");p=audio_preview_art(true,&w,&h);
 assert(p&&w==ALBUM_FULL&&h==ALBUM_FULL/2);assert(((p[33]>>16)&255)>170 && (p[33]>>24)<20 && (p[33]&255)==255);
 audio_update_preview_art("bad.mp3");assert(!audio_preview_art(true,&w,&h)&&!w&&!h);
 assert(!music_image_dimensions(2048,2048)&&!music_image_dimensions(9000,1)&&music_image_dimensions(1500,1500));
 unsigned char rgba[]={255,0,0,0,0,0,255,255};uint32_t out[16];
 album_raster(rgba,2,1,1,1,out,&w,&h);assert(w==1&&h==1&&out[0]==0x0000ff80u);
 assert(album_on(out[0],0xffffffffu)==0x7f7fffffu);
 album_raster(rgba,2,1,4,2,out,&w,&h);assert(w==4&&h==2);
 assert(out[0]==0 && out[1]==0x0000ff40u && out[2]==0x0000ffbfu && out[3]==0x0000ffffu);
 return 0;
}
"""
with tempfile.TemporaryDirectory() as t:
 d=Path(t)
 (d/'hi.mp3').write_bytes(tag(checker(1232),b'image/png'))
 (d/'panorama.mp3').write_bytes(tag(jpeg,b'image/jpeg'))
 (d/'bad.mp3').write_bytes(tag(b'\x89PNG\r\n\x1a\ninvalid',b'image/png'))
 (d/'check.c').write_text(c,encoding='utf8')
 exe='check.exe' if os.name=='nt' else 'check'
 cmd=(['cl','/nologo','/std:c11','/O2','/I'+str(root),'check.c'] if shutil.which('cl') else
      ['cc','-std=c11','-O2','-I',str(root),'check.c','-lm','-o',exe])
 subprocess.run(cmd,cwd=d,check=True);subprocess.run([str(d/exe)],cwd=d,check=True)
print('Actual album decoder: 1232px PNG detail to both views, JPEG aspect, cache reuse, limits, alpha and malformed fallback passed.')
