"""Bounded real tag parsing and Root-reported Rockola rail/action geometry; no media playback."""
from pathlib import Path
import os, shutil, subprocess, tempfile, struct
root=Path(__file__).resolve().parents[1]
u=(root/'ui.c').read_text('utf8');m=(root/'main.c').read_text('utf8');sc=(root/'scroll_viewport.inc').read_text('utf8')
assert 'case SC_ROCKOLA:x=r->x+r->w+20' in sc
assert '||!sc_point(xx,yy))continue;' in u
assert 'UI_REST_ROCKOLA_FAVORITE_0-(int)(first+i)' in u and 'UI_REST_ROCKOLA_EXCLUDE_0-(int)(first+i)' in u
assert 'touched=(size_t)(UI_REST_ROCKOLA_FAVORITE_0-hit)' in m
assert 'p==UI_EFFECTS_PAGE' in u[u.index('static bool legacy_pane'):u.index('static bool drawer_available')]
# Resource-only synthetic metadata fixtures, containing tags but no playable audio.
def ss(n): return bytes([(n>>21)&127,(n>>14)&127,(n>>7)&127,n&127])
def id3frame(key,text): return key+struct.pack('>I',len(text))+b'\0\0'+text
def atom(key,body): return struct.pack('>I',8+len(body))+key+body
def comment(key,value): return struct.pack('<I',len(key+b'='+value))+key+b'='+value
with tempfile.TemporaryDirectory() as td:
 d=Path(td)
 tag=id3frame(b'TIT2',b'\x03Ma\xc3\xb1ana')+id3frame(b'TPE1',b'\x01\xff\xfe'+ 'Café Azul'.encode('utf-16-le'));(d/'id3.bin').write_bytes(b'ID3\x03\x00\x00'+ss(len(tag))+tag)
 bad=b'TIT2'+struct.pack('>I',0x40000000)+b'\0\0';(d/'bad.bin').write_bytes(b'ID3\x03\x00\x00'+ss(len(bad))+bad)
 comments=struct.pack('<I',0)+struct.pack('<I',2)+comment(b'TITLE',b'Real Title')+comment(b'artist',b'Real Artist')
 (d/'flac.bin').write_bytes(b'fLaC'+bytes([0x84])+len(comments).to_bytes(3,'big')+comments)
 def page(serial,seq,flags,data):
  assert len(data)<255
  return b'OggS'+bytes([0,flags])+b'\0'*8+struct.pack('<II',serial,seq)+b'\0'*4+bytes([1,len(data)])+data
 (d/'ogg.bin').write_bytes(page(123,0,2,b'OpusHead'+b'\0'*11)+page(123,1,0,b'OpusTags'+comments))
 def chunk(k,data):return k+struct.pack('<I',len(data))+data+(b'\0' if len(data)&1 else b'')
 info=b'INFO'+chunk(b'INAM',b'Real Title\0')+chunk(b'IART',b'Real Artist\0');riff=b'WAVE'+chunk(b'LIST',info)
 (d/'wav.bin').write_bytes(b'RIFF'+struct.pack('<I',len(riff))+riff)
 data=lambda value:atom(b'data',b'\0\0\0\1'+b'\0'*4+value)
 ilst=atom(b'ilst',atom(b'\xa9nam',data(b'Real Title'))+atom(b'\xa9ART',data(b'Real Artist')))
 (d/'m4a.bin').write_bytes(atom(b'ftyp',b'M4A '+b'\0'*4)+atom(b'moov',atom(b'udta',atom(b'meta',b'\0'*4+ilst))))
 c=r'''
#include "music_metadata.h"
#include <assert.h>
static MusicTags get(const char *path){FILE *f=fopen(path,"rb");assert(f);MusicTags t=music_tags_file(f);fclose(f);return t;}
int main(void){MusicTags t=get("id3.bin");assert(!strcmp(t.title,"Ma\xc3\xb1" "ana")&&!strcmp(t.artist,"Caf\xc3\xa9 Azul"));
 t=get("bad.bin");assert(!t.title[0]&&!t.artist[0]);
 const char *names[]={"flac.bin","ogg.bin","wav.bin","m4a.bin"};
 for(unsigned i=0;i<4;++i){t=get(names[i]);assert(!strcmp(t.title,"Real Title")&&!strcmp(t.artist,"Real Artist"));}
 return 0;}
'''
 geometry=u[u.index('static Rect rockola_row('):u.index('\n#include "rest_pour_frames.inc"')]
 c2=r'''
#include <assert.h>
#include <stdbool.h>
#include <string.h>
typedef struct {int x,y,w,h;} Rect;
enum {UI_ROCKOLA_ROWS=5,CC_TX_EXCLUDE_0455,CC_TX_INCLUDE_0509,CC_TX_ROCKOLA_MARK,CC_TX_ROCKOLA_FAVORITE};
typedef unsigned CcTextId;
static bool english;
static const char *cc_text(CcTextId id){const char *es[]={"Excluir","Incluir","Marcar favorita","Favorita"},*en[]={"Exclude","Include","Mark favorite","Favorite"};return (english?en:es)[id-UI_ROCKOLA_ROWS-1];}
static int cloud_measure(const char *t,int size){return (int)strlen(t)*8;}
'''+geometry+r'''
int main(void){int last=0;for(unsigned lang=0;lang<2;++lang){english=lang;for(unsigned i=0;i<5;++i){Rect row=rockola_row(i),fav=rockola_favorite(row),excl=rockola_exclude(row);
 assert(fav.x>=row.x&&fav.x+fav.w<excl.x&&excl.x+excl.w<=row.x+row.w);
 assert(fav.w-45>=cloud_measure(cc_text(CC_TX_ROCKOLA_MARK),1));
 assert(excl.w-42>=cloud_measure(cc_text(CC_TX_EXCLUDE_0455),1));
 assert(row.x+row.w==rockola_viewport.x+rockola_viewport.w);
 assert(excl.x+excl.w<rockola_viewport.x+rockola_viewport.w+20-12);
 if(!lang)last=fav.w;else assert(fav.w!=last);}}
 return 0;}
'''
 for name,src in [('metadata',c),('geometry',c2)]:
  (d/'check.c').write_text(src,encoding='utf8');exe='check.exe' if os.name=='nt' else 'check'
  cmd=['cl','/nologo','/std:c11','/utf-8',f'/I{root}','check.c'] if shutil.which('cl') else ['cc','-std=c11','-I'+str(root),'check.c','-o',exe]
  subprocess.run(cmd,cwd=d,check=True);subprocess.run([str(d/exe)],cwd=d,check=True)
print('Actual ID3/UTF16, FLAC, Ogg, WAV, M4A text metadata and malformed bounds; bilingual Rockola hit/rail separation and row clip passed.')
