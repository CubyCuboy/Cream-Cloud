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
    free(storage);fclose(in);fclose(out);
}
static void converted(""")
source = source.replace('converted("test.flac",MUSIC_PICK_FLAC);','converted("test.flac",MUSIC_PICK_FLAC);flac_with_art();',1)

with tempfile.TemporaryDirectory() as temp:
    p = Path(temp)
    for h in ("music_picker.h","music_art.h","music_opus.h","music_wav.h","localization.h","localization_catalog.inc"):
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
    subprocess.run(["cl","/nologo","/std:c11","/Iinclude","check.c",
                    "avformat-62.lib","avcodec-62.lib","avutil-60.lib","swresample-6.lib"],cwd=p,check=True)
    env=os.environ.copy();env["PATH"]=str(dlls)+os.pathsep+env["PATH"]
    subprocess.run([str(p/"check.exe")],cwd=p,env=env,check=True)
print("Generated FLAC/AAC/M4A/Ogg Vorbis/Opus conversion, retained embedded artwork, mislabeled rejection and cancellation passed.")
