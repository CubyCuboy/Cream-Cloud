"""Encode synthetic tones and exercise the exact music converter with host FFmpeg 8 DLLs."""
from pathlib import Path
import os, re, shutil, struct, subprocess, tempfile, zlib

root = Path(__file__).resolve().parents[1]
headers = Path(os.environ["CREAM_FFMPEG_HOST_INCLUDE"])
dlls = Path(os.environ["CREAM_FFMPEG_HOST_BIN"])
source = r'''
#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include "music_picker.h"
#include "music_art.h"
#include "music_wav.h"
typedef bool atomic_bool;
static unsigned cancel_at, cancel_calls;
static bool fake_cancel(const bool *value){return *value || (cancel_at && ++cancel_calls>=cancel_at);}
#define atomic_load(p) fake_cancel(p)
#define CREAM_VIDEO_AUDIO 1
#include "music_opus.h"

static void receive(AVFormatContext *file,AVCodecContext *encoder,AVStream *stream,AVPacket *packet)
{
    int r;
    while((r=avcodec_receive_packet(encoder,packet))>=0){
        av_packet_rescale_ts(packet,encoder->time_base,stream->time_base);
        packet->stream_index=stream->index;
        assert(av_interleaved_write_frame(file,packet)>=0);
    }
    assert(r==AVERROR(EAGAIN) || r==AVERROR_EOF);
}

static void tone(const char *path,const char *format,enum AVCodecID id)
{
    const AVCodec *codec=avcodec_find_encoder(id);
    assert(codec);
    AVFormatContext *file=NULL;
    assert(avformat_alloc_output_context2(&file,NULL,format,path)>=0);
    AVStream *stream=avformat_new_stream(file,NULL);
    AVCodecContext *encoder=avcodec_alloc_context3(codec);
    av_channel_layout_default(&encoder->ch_layout,2);
    encoder->sample_rate=48000;
    encoder->time_base=(AVRational){1,48000};
    encoder->bit_rate=64000;
    encoder->strict_std_compliance=FF_COMPLIANCE_EXPERIMENTAL;
    if(file->oformat->flags&AVFMT_GLOBALHEADER)encoder->flags|=AV_CODEC_FLAG_GLOBAL_HEADER;
    const void *config=NULL;
    int count=0;
    assert(avcodec_get_supported_config(encoder,codec,AV_CODEC_CONFIG_SAMPLE_FORMAT,0,&config,&count)>=0);
    encoder->sample_fmt=((const enum AVSampleFormat *)config)[0];
    assert(avcodec_open2(encoder,codec,NULL)>=0);
    assert(avcodec_parameters_from_context(stream->codecpar,encoder)>=0);
    stream->time_base=encoder->time_base;
    assert(avio_open(&file->pb,path,AVIO_FLAG_WRITE)>=0);
    assert(avformat_write_header(file,NULL)>=0);
    AVFrame *frame=av_frame_alloc(); AVPacket *packet=av_packet_alloc();
    frame->nb_samples=encoder->frame_size?encoder->frame_size:1024;
    frame->sample_rate=encoder->sample_rate;
    frame->format=encoder->sample_fmt;
    av_channel_layout_copy(&frame->ch_layout,&encoder->ch_layout);
    assert(av_frame_get_buffer(frame,0)>=0);
    for(unsigned n=0;n<18;++n){
        assert(av_frame_make_writable(frame)>=0);
        for(int sample=0;sample<frame->nb_samples;++sample){
            int v=((n*frame->nb_samples+sample)/28)%2?6000:-6000;
            for(int channel=0;channel<2;++channel){
                const bool planar=av_sample_fmt_is_planar(frame->format)!=0;
                uint8_t *dst=frame->extended_data[planar?channel:0];
                int i=planar?sample:sample*2+channel;
                switch(av_get_packed_sample_fmt(frame->format)){
                case AV_SAMPLE_FMT_S16:((int16_t *)dst)[i]=(int16_t)v;break;
                case AV_SAMPLE_FMT_S32:((int32_t *)dst)[i]=v*65536;break;
                case AV_SAMPLE_FMT_FLT:((float *)dst)[i]=(float)v/32768;break;
                default:assert(!"unsupported host encoder input");
                }
            }
        }
        frame->pts=(int64_t)n*frame->nb_samples;
        assert(avcodec_send_frame(encoder,frame)>=0);
        receive(file,encoder,stream,packet);
    }
    assert(avcodec_send_frame(encoder,NULL)>=0);
    receive(file,encoder,stream,packet);
    assert(av_write_trailer(file)>=0);
    av_packet_free(&packet);av_frame_free(&frame);avcodec_free_context(&encoder);
    avio_closep(&file->pb);avformat_free_context(file);
}

static void converted(const char *path,MusicPickerKind kind)
{
    bool flag=false;
    FILE *in=fopen(path,"rb"),*out=tmpfile();assert(in&&out);
    assert(music_convert_supported(kind));
    assert(music_convert_output(in,out,kind,&flag));
    MusicWav w;
    assert(music_wav_open(out,&w) && w.rate==24000 && w.channels==2 && w.end>w.start+400);
    assert(music_convert_matches(in,out,kind,&flag)); // full actual PCM identity
    assert(!fseek(out,w.start+20,SEEK_SET));int byte=fgetc(out);assert(byte!=EOF);
    assert(!fseek(out,w.start+20,SEEK_SET)&&fputc(byte^1,out)!=EOF&&!fflush(out));
    assert(!music_convert_matches(in,out,kind,&flag));
    assert(!fseek(out,w.start+20,SEEK_SET)&&fputc(byte,out)!=EOF&&!fflush(out));
    assert(music_wav_open(out,&w));
    short max=0;
    unsigned char bytes[2];
    while(fread(bytes,1,2,out)==2){
        short v=(short)wav_le16(bytes);
        if(v>max)max=v;
    }
    assert(max>100);
    fclose(in);fclose(out);
}
int main(void)
{
    setvbuf(stdout,NULL,_IONBF,0);
    printf("FLAC\n");tone("test.flac","flac",AV_CODEC_ID_FLAC);converted("test.flac",MUSIC_PICK_FLAC);
    printf("AAC\n");tone("test.aac","adts",AV_CODEC_ID_AAC);converted("test.aac",MUSIC_PICK_AAC);
    printf("M4A\n");tone("test.m4a","ipod",AV_CODEC_ID_AAC);converted("test.m4a",MUSIC_PICK_M4A);
    printf("Ogg Vorbis\n");tone("test.ogg","ogg",AV_CODEC_ID_VORBIS);converted("test.ogg",MUSIC_PICK_OGG);
    printf("Ogg Opus\n");tone("test.opus","opus",AV_CODEC_ID_OPUS);
    converted("test.opus",MUSIC_PICK_OPUS);converted("test.opus",MUSIC_PICK_OGG);
    bool flag=false;
    FILE *in=fopen("test.ogg","rb"),*out=tmpfile();assert(in&&out);
    assert(!music_convert_output(in,out,MUSIC_PICK_OPUS,&flag)); /* Renamed Vorbis isn't Opus. */
    fclose(in);fclose(out);
    in=fopen("test.flac","rb");out=tmpfile();assert(in&&out);
    cancel_at=4;cancel_calls=0;
    assert(!music_convert_output(in,out,MUSIC_PICK_FLAC,&flag));
    fclose(in);fclose(out);
    return 0;
}
'''
def png_chunk(kind, data):
    return struct.pack(">I",len(data))+kind+data+struct.pack(">I",zlib.crc32(kind+data))
png = bytes.fromhex("89504e470d0a1a0a") + png_chunk(b"IHDR",struct.pack(">IIBBBBB",1,1,8,6,0,0,0)) + \
    png_chunk(b"IDAT",zlib.compress(bytes([0,130,45,55,255]))) + png_chunk(b"IEND",b"")
mime=b"image/png"
cover = struct.pack(">II",3,len(mime))+mime+struct.pack(">6I",0,1,1,32,0,len(png))+png
source = source.replace("static void converted(",
    "static const uint8_t flac_picture[] = {"+",".join(map(str,cover))+"};\n"+
    "static const uint8_t png_fixture[] = {"+",".join(map(str,png))+"};\n"+
    r"""static void flac_with_art(void)
{
    FILE *in=fopen("test.flac","rb"),*out=fopen("cover.flac","wb");
    uint8_t head[42],block[2048];
    assert(in&&out && fread(head,1,42,in)==42 && !memcmp(head,"fLaC",4));
    assert((head[4]&127)==0 && head[5]==0 && head[6]==0 && head[7]==34);
    const uint8_t picture[]={6|(head[4]&128),0,0,sizeof(flac_picture)};
    head[4]&=127;
    assert(fwrite(head,1,42,out)==42 && fwrite(picture,1,4,out)==4 &&
           fwrite(flac_picture,1,sizeof(flac_picture),out)==sizeof(flac_picture));
    size_t n;while((n=fread(block,1,sizeof(block),in)))assert(fwrite(block,1,n,out)==n);
    fclose(in);fclose(out);
    in=fopen("cover.flac","rb");out=tmpfile();
    bool flag=false;assert(in&&out && music_convert_output(in,out,MUSIC_PICK_FLAC,&flag));
    rewind(out);unsigned char *storage=NULL;
    MusicPicture pic=music_picture_file(out,&storage);
    assert(pic.size==sizeof(png_fixture) && !memcmp(pic.bytes,png_fixture,sizeof(png_fixture)));
    free(storage);storage=NULL;
    /* Temporary Rockola playback skips only redundant art serialization;
       PCM stays byte-identical and the normal import remains authentic. */
    FILE *preview=tmpfile();assert(preview&&music_convert_preview_output(in,preview,MUSIC_PICK_FLAC,&flag));
    assert(music_convert_matches(in,preview,MUSIC_PICK_FLAC,&flag));
    rewind(preview);pic=music_picture_file(preview,&storage);assert(!pic.bytes&&!pic.size);
    free(storage);fclose(preview);fclose(in);fclose(out);
}
static void converted(""")
source = source.replace('converted("test.flac",MUSIC_PICK_FLAC);','converted("test.flac",MUSIC_PICK_FLAC);flac_with_art();',1)
audio=(root/"audio.c").read_text("utf8")
def part(a,b):
 i=audio.index(a);return audio[i:audio.index(b,i)]
picker=(root/"tests/music_picker_check.py").read_text("utf8")
a=picker.index("#if defined(_WIN32)");b=picker.index("#endif\ntypedef bool atomic_bool;",a)+len("#endif")
dirs=picker[a:b]
source=source.replace("static void receive(",r"""
#include "cream_paths.h"
#include "music_metadata.h"
#include "album_raster.h"
#include <sys/stat.h>
#include <fcntl.h>
#include <string.h>
"""+dirs+r"""
#ifdef _WIN32
#define open(p,m,a) _open(p,(m)|_O_BINARY,a)
#define close _close
#define fdopen _fdopen
#define strncasecmp _strnicmp
#ifndef strcasecmp
#define strcasecmp _stricmp
#endif
#endif
#include "album_recovery.h"
#define TD_MAGIC_FOR(path) "CCALBM04"
#include "thumb_disk.h"
#define CREAM_ALBUM_RECOVERY 1
typedef unsigned atomic_uint;
#define AUDIO_SPECTRUM_BARS 8
static const char *audio_current(void){return "fixture";}
"""+part("#define STB_IMAGE_STATIC",'#include "drive_profile_decode.inc"')+part("typedef struct { uint32_t big[","void audio_music_spectrum(")+part("/* Conversion to WAV necessarily","static void spectrum_feed(")+r"""
static void gallery_to_library(void)
{
    /* This is the same original received file whose embedded picture Gallery
       paints. Simulate a legacy converted library WAV from before cover
       persistence existed, with a different path and no appended artwork. */
    const char *inbox="fixture" CREAM_MEDIA_DIR;
    const char *library="fixture" CREAM_CONFIG_DIR "/music/cover.wav";
    assert(!MAKE_DIR("fixture"));assert(!MAKE_DIR("fixture" CREAM_SD_DIR));
    assert(!MAKE_DIR(inbox));assert(!MAKE_DIR("fixture/wiiu"));assert(!MAKE_DIR("fixture/wiiu/apps"));
    assert(!MAKE_DIR("fixture" CREAM_APP_DIR));assert(!MAKE_DIR("fixture" CREAM_CONFIG_DIR));
    assert(!MAKE_DIR("fixture" CREAM_CONFIG_DIR "/music"));
    const char *original="fixture" CREAM_MEDIA_DIR "/0123456789abcdef_cover.flac";
    assert(!rename("cover.flac",original));
    FILE *in=fopen(original,"rb"),*converted_file=tmpfile();bool flag=false;
    assert(in&&converted_file&&music_convert_output(in,converted_file,MUSIC_PICK_FLAC,&flag));fclose(in);
    MusicWav wav;assert(music_wav_open(converted_file,&wav)&&wav.start==44);
    FILE *legacy=fopen(library,"wb");assert(legacy);
    uint8_t header[44],buf[4096];assert(!fseek(converted_file,0,SEEK_SET)&&fread(header,1,44,converted_file)==44);
    music_convert_le32(header+4,(uint32_t)(wav.end-8));assert(fwrite(header,1,44,legacy)==44);
    long left=wav.end-wav.start;
    while(left){size_t n=left<(long)sizeof(buf)?(size_t)left:sizeof(buf);
        assert(fread(buf,1,n,converted_file)==n&&fwrite(buf,1,n,legacy)==n);left-=(long)n;}
    fclose(legacy);fclose(converted_file);
    strcpy(album_root,"fixture");
    struct stat st;assert(album_regular(original,&st));
    audio_update_preview_art_revision(original,st.st_size,st.st_mtime);
    unsigned w,h;const uint32_t *art=audio_preview_art(true,&w,&h);
    assert(art&&art[0]==0x822d37ff&&w==226&&h==226);
    audio_update_preview_art_revision(NULL,0,0); // leave Gallery
    cover_select_track(original); // Rockola's exact pre-conversion source
    assert(audio_music_art_full(&w,&h)&&w==226&&audio_music_art_toast(&w,&h)&&w==68);
    cover_select_track(library);
    art=audio_music_art_toast(&w,&h);assert(art&&art[0]==0x822d37ff&&w==68&&h==68);
    art=audio_music_art_full(&w,&h);assert(art&&art[0]==0x822d37ff&&w==226);
    art=audio_music_art(true,&w,&h);assert(art&&art[0]==0x822d37ff&&w==29);
    art=audio_music_art(false,&w,&h);assert(art&&art[0]==0x822d37ff&&w==91);
    char sidecar[600];snprintf(sidecar,sizeof(sidecar),"%s.cover",library);
    FILE *saved=fopen(sidecar,"rb");assert(saved);unsigned char *bytes=NULL;
    assert(fseek(saved,0,SEEK_END)==0);long length=ftell(saved);assert(length>8);
    rewind(saved);bytes=malloc((size_t)length);assert(bytes&&fread(bytes,1,length,saved)==(size_t)length);
    fclose(saved);unsigned char *expected=NULL;in=fopen(original,"rb");assert(in);
    MusicPicture pic=music_picture_file(in,&expected);fclose(in);
    assert(pic.size==(size_t)length&&!memcmp(pic.bytes,bytes,(size_t)length));free(bytes);free(expected);
    /* A similarly named but different track must not receive the verified
       source's picture. Reject even a one-byte PCM difference. */
    const char *other="fixture" CREAM_CONFIG_DIR "/music/cover (2).wav";
    in=fopen(library,"rb");legacy=fopen(other,"wb");assert(in&&legacy);
    size_t n;while((n=fread(buf,1,sizeof(buf),in)))assert(fwrite(buf,1,n,legacy)==n);
    fclose(in);fclose(legacy);legacy=fopen(other,"r+b");assert(legacy&&!fseek(legacy,44,SEEK_SET));
    int byte=fgetc(legacy);assert(byte!=EOF&&!fseek(legacy,44,SEEK_SET)&&fputc(byte^1,legacy)!=EOF);fclose(legacy);
    cover_select_track(other);assert(!audio_music_art_full(&w,&h)&&!w&&!h);
    assert(!audio_music_art_toast(&w,&h)&&!w&&!h);
    // Gallery's authenticated disk thumbnail can be the only remaining art
    // (e.g. sidecar removed after browsing); same-track copied WAV still
    // must reuse that genuine image, not mistakenly show a different cover.
    const char *cached_source="fixture" CREAM_MEDIA_DIR "/0123456789abcdef_cached.wav";
    const char *cached_track="fixture" CREAM_CONFIG_DIR "/music/cached.wav";
    in=fopen(library,"rb");FILE *a=fopen(cached_source,"wb"),*b=fopen(cached_track,"wb");assert(in&&a&&b);
    while((n=fread(buf,1,sizeof(buf),in)))assert(fwrite(buf,1,n,a)==n&&fwrite(buf,1,n,b)==n);
    fclose(in);fclose(a);fclose(b);
    assert(!MAKE_DIR("fixture" CREAM_CONFIG_DIR "/cache"));
    const char *cache="fixture" CREAM_CONFIG_DIR "/cache/media";assert(!MAKE_DIR(cache));
    assert(album_regular(cached_source,&st));
    /* Same real fixture image, reduced exactly as the Gallery backend would
       persist; no fabricated icon or arbitrary previous item's artwork. */
    assert(td_encode_info(cache,cached_source,st.st_size,st.st_mtime,last_album_source.pixels,20,20,500,0,0));
    memset(&last_album_source,0,sizeof(last_album_source));
    audio_update_preview_art_revision(cached_source,st.st_size,st.st_mtime);
    assert(audio_preview_art(true,&w,&h)&&w==226);
    audio_update_preview_art_revision(NULL,0,0);
    cover_select_track(cached_track);art=audio_music_art_toast(&w,&h);
    assert(art&&art[0]==0x822d37ff&&w==68&&h==68);
}
static void receive(""",1)
source=source.replace("flac_with_art();","flac_with_art();gallery_to_library();",1)



with tempfile.TemporaryDirectory() as temp:
    p = Path(temp)
    for h in ("music_picker.h","music_art.h","music_opus.h","music_wav.h","localization.h","localization_catalog.inc","album_recovery.h","cream_paths.h","music_metadata.h","album_raster.h","thumb_disk.h"):
        shutil.copyfile(root/h,p/h)
    local = p/"include"
    shutil.copytree(headers,local)
    config = local/"libavutil"/"avconfig.h"
    conf = config.read_text()
    conf = re.sub(r"(#define AV_HAVE_BIGENDIAN\s+)\d+", r"\g<1>0", conf)
    conf = re.sub(r"(#define AV_HAVE_FAST_UNALIGNED\s+)\d+", r"\g<1>1", conf)
    config.write_text(conf)
    (p/"check.c").write_text(source,encoding="utf-8")
    for name in ("avformat-62","avcodec-62","avutil-60","swresample-6"):
        exports = subprocess.run(["dumpbin","/EXPORTS",str(dlls/(name+".dll"))],capture_output=True,text=True,check=True)
        symbols = re.findall(r"^\s+\d+\s+[A-F0-9]+\s+[A-F0-9]+\s+([A-Za-z_]\w*)",exports.stdout,re.M)
        assert symbols,name
        (p/(name+".def")).write_text("LIBRARY "+name+".dll\nEXPORTS\n"+"\n".join(symbols),encoding="ascii")
        subprocess.run(["lib","/NOLOGO","/DEF:"+name+".def","/MACHINE:X64","/OUT:"+name+".lib"],cwd=p,check=True)
    subprocess.run(["cl","/nologo","/std:c11","/O2","/Iinclude","/I"+str(root),"check.c",
                    "avformat-62.lib","avcodec-62.lib","avutil-60.lib","swresample-6.lib"],cwd=p,check=True)
    env=os.environ.copy();env["PATH"]=str(dlls)+os.pathsep+env["PATH"]
    subprocess.run([str(p/"check.exe")],cwd=p,env=env,check=True)
print("Native converter/album identity: all formats, exact PCM comparison, Gallery-to-legacy-library recovery, authentic cached artwork, rejection and cancellation passed.")
