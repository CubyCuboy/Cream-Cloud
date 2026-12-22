"""Synthetic MP3/WAV artwork and PCM visualization tests; no real media read."""
from pathlib import Path
import base64, os, shutil, subprocess, tempfile

root = Path(__file__).resolve().parents[1]
audio = (root / "audio.c").read_text(encoding="utf-8")
spectrum = audio[audio.index("static void spectrum_feed("):audio.index("\nstatic char mount_path")]
def safe(n):
    return bytes((n >> shift) & 0x7f for shift in (21, 14, 7, 0))
def frame(body, version, label=b"APIC", flags=b"\0\0"):
    return label + (safe(len(body)) if version == 4 else len(body).to_bytes(4,"big")) + flags + body
def tag(p, version=3, flags=0):
    return b"ID3" + bytes([version, 0, flags]) + safe(len(p)) + p
def array(name, data):
    return "static const unsigned char " + name + "[]={" + ",".join(map(str,data)) + "};\n"
generic = b"\0image/jpeg\0\x00description\0\xff\xd8\xff\x11"
front = b"\x01image/png\0\x03\xff\xfe\x44\x00\x00\x00\x89PNG\r\n\x1a\n\x22"
url = b"\0-->\0\x03\0\xff\xd8\xff\x33"
mp3 = tag(frame(generic,3) + frame(front,3))
mp3v4 = tag(frame(url,4) + frame(front,4),4)
tiny_body = b"\x00JPG" + generic[12:]
mp3tiny = tag(b"PIC" + len(tiny_body).to_bytes(3,"big") + tiny_body, 2)
malformed = tag(frame(generic, 4, flags=b"\0\x08"),4)
extended = tag((6).to_bytes(4,"big") + b"\0"*6 + frame(generic,3),3,0x40)
chunk = b"id3 " + len(mp3).to_bytes(4,"little") + mp3 + b"\0"*(len(mp3)%2)
wave = b"RIFF" + (len(chunk)+4).to_bytes(4,"little") + b"WAVE" + chunk
def be(n):
    return n.to_bytes(4,"big")
def box(kind,body):
    return be(len(body)+8) + kind + body
def picture(kind, img):
    mime=b"image/jpeg"
    payload = b"".join((be(kind),be(len(mime)),mime,be(0),be(80),be(80),be(24),be(0),be(len(img)),img))
    return b"\x06" + be(len(payload))[1:] + payload
img=b"\xff\xd8\xff\x55"
flac=b"fLaC"+picture(0,b"\xff\xd8\xff\x11")+picture(3,img)
cover=box(b"covr",box(b"data",bytes(8)+img))
moov=box(b"moov",box(b"udta",box(b"meta",bytes(4)+box(b"ilst",cover))))
mp4=box(b"ftyp",b"M4A ") + box(b"mdat",bytes(60)) + moov
def le(n):
    return n.to_bytes(4,"little")
def ogg_page(lacing,payload,flag,sequence):
    assert sum(lacing)==len(payload)
    return b"OggS" + bytes((0,flag)) + bytes(8) + le(7) + le(sequence) + bytes(4) + bytes((len(lacing),)) + bytes(lacing) + payload
def comments(prefix,*fields):
    return prefix+le(4)+b"test"+le(len(fields))+b"".join(le(len(f))+f for f in fields)
ogg_block=b"METADATA_BLOCK_PICTURE="+base64.b64encode(picture(3,img)[4:])
opus_ident=b"OpusHead"+bytes(11)
opus_comment=comments(b"OpusTags",b"TITLE="+b"T"*220,ogg_block)
assert 255<len(opus_comment)<510
opus=ogg_page([len(opus_ident)],opus_ident,2,0)+ogg_page([255],opus_comment[:255],0,1)+ogg_page([len(opus_comment)-255],opus_comment[255:],1,2)
vorbis_ident=b"\x01vorbis"+bytes(23)
vorbis_comment=comments(b"\x03vorbis",b"coverart="+base64.b64encode(img))
vorbis=ogg_page([len(vorbis_ident),len(vorbis_comment)],vorbis_ident+vorbis_comment,2,0)
bad_comment=comments(b"OpusTags",b"METADATA_BLOCK_PICTURE=AA@=")
bad_ogg=ogg_page([len(opus_ident),len(bad_comment)],opus_ident+bad_comment,2,0)
c = r'''
#include "music_art.h"
#include <assert.h>
#define AUDIO_SPECTRUM_BARS 8
static unsigned spectrum[8];
static int band_filter[7];
#define atomic_load_explicit(p,m) (*(p))
#define atomic_store_explicit(p,v,m) (*(p)=(v))
''' + spectrum + '\n' + ''.join(array(k,v) for k,v in
    dict(mp3=mp3,mp3v4=mp3v4,tiny=mp3tiny,malformed=malformed,extended=extended,wave=wave,flac=flac,mp4=mp4,opus=opus,vorbis=vorbis,bad_ogg=bad_ogg).items()) + r'''
static void wrapped(const unsigned char *data,size_t size,unsigned expected)
{
    unsigned char *storage;
    FILE *f=tmpfile();assert(f);
    assert(fwrite(data,1,size,f)==size);
    rewind(f);
    MusicPicture pic=music_picture_file(f,&storage);
    if(expected)assert(pic.bytes && pic.size && pic.bytes[pic.size-1]==expected);
    else assert(!pic.bytes && !storage);
    free(storage);fclose(f);
}
int main(void)
{
    wrapped(mp3,sizeof(mp3),0x22);
    wrapped(mp3v4,sizeof(mp3v4),0x22);
    wrapped(tiny,sizeof(tiny),0x11);
    wrapped(extended,sizeof(extended),0x11);
    wrapped(wave,sizeof(wave),0x22);
    wrapped(flac,sizeof(flac),0x55);
    wrapped(mp4,sizeof(mp4),0x55);
    wrapped(mp4,sizeof(mp4)-1,0);
    wrapped(opus,sizeof(opus),0x55);
    wrapped(vorbis,sizeof(vorbis),0x55);
    wrapped(opus,sizeof(opus)-10,0);
    wrapped(bad_ogg,sizeof(bad_ogg),0);
    wrapped(malformed,sizeof(malformed),0);
    wrapped(mp3,sizeof(mp3)-1,0);
    wrapped(wave,sizeof(wave)-7,0);
    unsigned acc[8]={0};
    spectrum_update(acc,0);
    for(unsigned i=0;i<8;++i)assert(spectrum[i]==0);
    for(unsigned i=0;i<256;++i)spectrum_feed(acc,i%2?-10000:10000);
    spectrum_update(acc,256);
    assert(spectrum[7]>90 && spectrum[0]<10);
    for(unsigned j=0;j<35;++j)spectrum_update(acc,0);
    for(unsigned i=0;i<8;++i)assert(spectrum[i]==0);
    return 0;
}
'''
with tempfile.TemporaryDirectory() as work:
    p=Path(work)
    (p / "check.c").write_text(c,encoding="utf-8")
    shutil.copyfile(root/"music_art.h",p/"music_art.h")
    name="check.exe" if os.name=="nt" else "check"
    args=["cl","/nologo","/std:c11","check.c"] if shutil.which("cl") else ["cc","-std=c11","check.c","-o",name]
    subprocess.run(args,cwd=p,check=True)
    subprocess.run([str(p/name)],cwd=p,check=True)
print("Embedded art (MP3/WAV/FLAC/M4A/Ogg/Opus, bounds and ignored URLs) and reactive spectrum passed.")
