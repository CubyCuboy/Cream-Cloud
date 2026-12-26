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
media=(root/"media.c").read_text(encoding="utf8")
thumb=media[media.index("static bool thumbnail_album_picture("):media.index("static bool thumbnail_matches(")]
ui=(root/"now_playing_ui.inc").read_text(encoding="utf8")
art=ui[ui.index("static void np_art("):ui.index("static void np_toast_card(")]
c=r"""
#include "music_art.h"
#include "music_metadata.h"
#include "album_raster.h"
#include <assert.h>
#include <sys/stat.h>
#include <errno.h>
#include <fcntl.h>
#ifdef _WIN32
#include <io.h>
#define open(p,m,a) _open(p,(m)|_O_BINARY,a)
#define close _close
#define fdopen _fdopen
#else
#include <unistd.h>
FILE *fdopen(int,const char *);
#endif
typedef unsigned atomic_uint;
typedef bool atomic_bool;
#define atomic_load(p) (*(p))
#define AUDIO_SPECTRUM_BARS 8
static const char *audio_current(void){return "test filename";} /* only metadata fallback in extracted entry */
"""+code("#define STB_IMAGE_STATIC","#include <SDL.h>")+code("typedef struct { uint32_t big[","void audio_music_spectrum(")+code("/* Conversion to WAV necessarily","static void spectrum_feed(")+r"""
#define THUMB_W 84
#define THUMB_H 84
typedef struct {char path[880];unsigned w,h;uint32_t pixels[THUMB_W*THUMB_H];} Thumbnail;
typedef struct {int x,y,w,h;} Rect;
static uint32_t beige=0xffffffff,accent=0x112233ff;
static unsigned real_blits;
static void pill(Rect r,int radius,uint32_t color){(void)r;(void)radius;(void)color;}
static void horizontal(int x,int y,int n,uint32_t color){(void)x;(void)y;(void)n;(void)color;}
static void album_blit(Rect r,const uint32_t *art,unsigned w,unsigned h){
 assert(w<=(unsigned)r.w&&h<=(unsigned)r.h&&w&&h&&art);
 assert(((art[8]>>16)&255)>170 && art[8]>>24<20);++real_blits;
}
"""+thumb+art+r"""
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
 p=audio_music_art_toast(&w,&h);assert(p&&w==ALBUM_TOAST&&h==ALBUM_TOAST);
 for(size_t i=0;i<w*h;++i)assert((p[i]>>24)>=120&&(p[i]>>24)<=135);
 p=audio_music_art(true,&w,&h);assert(p&&w==29&&h==29);
 for(size_t i=0;i<w*h;++i)assert((p[i]>>24)>=120&&(p[i]>>24)<=135);
 audio_update_preview_art("panorama.mp3");p=audio_preview_art(true,&w,&h);
 assert(p&&w==ALBUM_FULL&&h==ALBUM_FULL/2);assert(((p[33]>>16)&255)>170 && (p[33]>>24)<20 && (p[33]&255)==255);
 audio_update_preview_art("bad.mp3");assert(!audio_preview_art(true,&w,&h)&&!w&&!h);
 /* Explicit sibling custom artwork only, from local synthetic images. A
  * malformed embedded tag must not mask a valid supplied custom cover. */
 cover_set_path(&track_cover,"custom.mp3");
 p=audio_music_art_full(&w,&h);assert(p&&w==ALBUM_FULL&&h==ALBUM_FULL/2);
 p=audio_music_art_toast(&w,&h);assert(p&&w==ALBUM_TOAST&&h==ALBUM_TOAST/2);
 assert(((p[8]>>16)&255)>170 && (p[8]>>24)<20);
 assert(rename("custom.jpg","custom.moved")==0);
 assert(p==audio_music_art_toast(&w,&h)); /* cached tile survives source loss */
 cover_set_path(&track_cover,"bad.mp3");
 assert(!audio_music_art_toast(&w,&h)&&!w&&!h); /* never stale previous cover */
 /* A real OPUS tag with album image is imported to a bare WAV; the
  * real library helper copies that image without altering the source.
  * Then all view consumers decode actual persisted bytes. */
 atomic_bool cancel=false;
 assert(commit_track_with_cover("source.opus","imported.part","imported.wav",&cancel));
 assert(!fopen("imported.part","rb")&&!fopen("imported.part.cover","rb"));
 assert(!preserve_album_cover("source.opus","imported.wav",&cancel)); // never overwrite
 assert(rename("source.opus","source.removed")==0);
 cover_select_track("imported.wav");assert(audio_music_art_pending());
 assert(audio_music_art(false,&w,&h)&&w==94&&h==47); // settings
 assert(!audio_music_art_pending());
 assert(audio_music_art(true,&w,&h)&&w==41&&h==20); // rest + rockola
 p=audio_music_art_toast(&w,&h);np_art((Rect){0,0,68,68},p,w,h);
 p=audio_music_art_full(&w,&h);np_art((Rect){0,0,226,226},p,w,h);
 assert(real_blits==2);
 audio_update_preview_art_revision("imported.wav",1,2);
 assert(audio_preview_art(false,&w,&h)&&w==ALBUM_NORMAL&&h==ALBUM_NORMAL/2);
 assert(audio_preview_art(true,&w,&h)&&w==ALBUM_FULL&&h==ALBUM_FULL/2);
 Thumbnail t={0};strcpy(t.path,"imported.wav");thumbnail_music_art(&t);
 assert(t.w==THUMB_W&&t.h==THUMB_W/2&&((t.pixels[8]>>16)&255)>170);
 /* A malformed preferred .cover must not suppress a valid explicit
    track.jpg; the reader validates and advances to the next candidate. */
 cover_select_track("second.wav");assert(audio_music_art_full(&w,&h)&&w==226&&h==113);
 cancel=true;assert(!preserve_album_cover("second.wav","cancelled.wav",&cancel));
 assert(!fopen("cancelled.wav.cover","rb"));
 FILE *stage=fopen("cancelled.part","wb");assert(stage&&!fclose(stage));
 assert(!commit_track_with_cover("second.wav","cancelled.part","cancelled.wav",&cancel));
 assert(!fopen("cancelled.part","rb")&&!fopen("cancelled.wav","rb"));
 assert(!fopen("cancelled.part.cover","rb"));
 // Same-path revision replacement actually invalidates the decoded result.
 cover_select_track("imported.wav");assert(audio_music_art_pending());
 assert(audio_music_art_full(&w,&h));
 audio_update_preview_art_revision("second.wav",1,2);
 assert(audio_preview_art(true,&w,&h));
 assert(remove("second.jpg")==0);
 assert(audio_preview_art(true,&w,&h)); // cache retained for same revision
 audio_update_preview_art_revision("second.wav",1,3);
 assert(!audio_preview_art(true,&w,&h)); // never reuse stale same-path cache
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
 (d/'custom.mp3').write_bytes(tag(b'\x89PNG\r\n\x1a\ninvalid',b'image/png'))
 (d/'custom.jpg').write_bytes(jpeg)
 # One synthetic Opus metadata stream, with no audio packets at all.
 def page(data,flags,seq):
  lace=bytes([255]*(len(data)//255)+[len(data)%255])
  return b'OggS'+bytes([0,flags])+bytes(8)+struct.pack('<III',7,seq,0)+bytes([len(lace)])+lace+data
 field=b'COVERART='+base64.b64encode(jpeg)
 tags=b'OpusTags'+struct.pack('<I',0)+struct.pack('<I',1)+struct.pack('<I',len(field))+field
 (d/'source.opus').write_bytes(page(b'OpusHead'+bytes(11),2,0)+page(tags,0,1))
 (d/'imported.part').write_bytes(b'not embedded')
 (d/'second.wav').write_bytes(b'not embedded')
 (d/'second.wav.cover').write_bytes(b'\x89PNG\r\n\x1a\ninvalid')
 (d/'second.jpg').write_bytes(jpeg)
 (d/'check.c').write_text(c,encoding='utf8')
 exe='check.exe' if os.name=='nt' else 'check'
 cmd=(['cl','/nologo','/std:c11','/O2','/I'+str(root),'check.c'] if shutil.which('cl') else
      ['cc','-std=c11','-O2','-I',str(root),'check.c','-lm','-o',exe])
 subprocess.run(cmd,cwd=d,check=True);subprocess.run([str(d/exe)],cwd=d,check=True)
 assert (d/'imported.wav.cover').read_bytes()==jpeg
print('Native album pipeline: embedded Opus to imported cover, exact bytes, all player sizes, Gallery thumbnail, real notice/modal blits, cache revisions, bounds and cancellation passed.')
