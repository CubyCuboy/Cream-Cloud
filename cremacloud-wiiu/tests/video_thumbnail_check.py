"""Run the exact Wii U video-thumbnail reader against synthetic MP4s on Windows."""
from pathlib import Path
import os, re, shutil, subprocess, tempfile, wave
root=Path(__file__).resolve().parents[1]
headers=Path(os.environ["CREAM_FFMPEG_HOST_INCLUDE"])
dlls=Path(os.environ["CREAM_FFMPEG_HOST_BIN"])
src=r'''
#include <assert.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdatomic.h>
#include <sys/stat.h>
#ifndef S_ISREG
#define S_ISREG(mode) (((mode)&_S_IFMT)==_S_IFREG)
#endif
#define CREAM_VIDEO 1
#include "video_thumbnail.h"
static void emit(AVFormatContext *file,AVCodecContext *encoder,AVStream *stream,AVPacket *p)
{
  while(avcodec_receive_packet(encoder,p)>=0){
    av_packet_rescale_ts(p,encoder->time_base,stream->time_base);
    p->stream_index=stream->index;
    assert(av_interleaved_write_frame(file,p)>=0);
  }
}
static void make_video(const char *name,int frames,int width,int height,enum AVCodecID id)
{
  const AVCodec *type=avcodec_find_encoder(id);assert(type);
  AVFormatContext *file=NULL;
  assert(avformat_alloc_output_context2(&file,NULL,"mp4",name)>=0);
  AVStream *stream=avformat_new_stream(file,NULL);assert(stream);
  AVCodecContext *codec=avcodec_alloc_context3(type);assert(codec);
  codec->width=width;codec->height=height;codec->pix_fmt=AV_PIX_FMT_YUV420P;
  codec->time_base=(AVRational){1,10};codec->framerate=(AVRational){10,1};
  if(file->oformat->flags&AVFMT_GLOBALHEADER)codec->flags|=AV_CODEC_FLAG_GLOBAL_HEADER;
  assert(avcodec_open2(codec,type,NULL)>=0);
  assert(avcodec_parameters_from_context(stream->codecpar,codec)>=0);
  stream->time_base=codec->time_base;
  assert(avio_open(&file->pb,name,AVIO_FLAG_WRITE)>=0);
  assert(avformat_write_header(file,NULL)>=0);
  AVPacket *packet=av_packet_alloc(); AVFrame *frame=av_frame_alloc();assert(packet&&frame);
  frame->width=codec->width;frame->height=codec->height;frame->format=codec->pix_fmt;
  assert(av_frame_get_buffer(frame,0)>=0);
  for(int n=0;n<frames;++n) {
    assert(av_frame_make_writable(frame)>=0);
    frame->pts=n;
    for(int y=0;y<height;++y) memset(frame->data[0]+y*frame->linesize[0],n>=10?200:30,width);
    for(int y=0;y<height/2;++y){
      memset(frame->data[1]+y*frame->linesize[1],128,width/2);
      memset(frame->data[2]+y*frame->linesize[2],128,width/2);
    }
    assert(avcodec_send_frame(codec,frame)>=0);
    emit(file,codec,stream,packet);
  }
  assert(avcodec_send_frame(codec,NULL)>=0);
  emit(file,codec,stream,packet);
  assert(av_write_trailer(file)>=0);
  av_packet_free(&packet);av_frame_free(&frame);avcodec_free_context(&codec);
  avio_closep(&file->pb);avformat_free_context(file);
}
int main(void)
{
  make_video("full.mp4",22,32,24,AV_CODEC_ID_MPEG4);make_video("short.mp4",4,32,24,AV_CODEC_ID_MPEG4);
  make_video("real-h264.mp4",22,1280,720,AV_CODEC_ID_H264);
  uint32_t out[132*70];
  unsigned w=0,h=0;
  atomic_bool cancel=false;
  unsigned duration_ms,source_w,source_h;
  video_thumbnail_info("full.mp4",out,132,70,&w,&h,&cancel,&duration_ms,&source_w,&source_h);
  printf("metadata duration=%u source=%ux%u\n",duration_ms,source_w,source_h); fflush(stdout);
  assert(duration_ms>=1900&&duration_ms<=2300&&source_w==32&&source_h==24);
  assert(w==32 && h==24 && (out[100]>>24)>160);
  video_thumbnail("short.mp4",out,132,70,&w,&h,&cancel);
  assert(w==32 && h==24 && (out[100]>>24)<65);
  video_thumbnail("real-h264.mp4",out,132,70,&w,&h,&cancel);
  assert(w==124 && h==70 && (out[100]>>24)>160);
  video_thumbnail_info("tone.wav",out,132,70,&w,&h,&cancel,&duration_ms,&source_w,&source_h);
  assert(duration_ms>=990&&duration_ms<=1010&&!source_w&&!source_h&&!w&&!h);
  video_thumbnail("invalid.mp4",out,132,70,&w,&h,&cancel);
  assert(!w&&!h);
  atomic_store(&cancel,true);
  video_thumbnail("full.mp4",out,132,70,&w,&h,&cancel);
  assert(!w&&!h);
  puts("At-one-second/short fallback frame, malformed input and immediate cancellation passed.");
  return 0;
}
'''
with tempfile.TemporaryDirectory() as tmp:
    p=Path(tmp)
    local=p/"include"; shutil.copytree(headers,local)
    cfg=local/"libavutil"/"avconfig.h"
    c=re.sub(r"(#define AV_HAVE_BIGENDIAN\s+)\d+",r"\g<1>0",cfg.read_text())
    cfg.write_text(re.sub(r"(#define AV_HAVE_FAST_UNALIGNED\s+)\d+",r"\g<1>1",c))
    (local/"SDL2").mkdir(exist_ok=True)
    (local/"SDL2"/"SDL.h").write_text('#include <stdint.h>\n#include <windows.h>\nstatic uint32_t SDL_GetTicks(void){return (uint32_t)GetTickCount();}\n')
    shutil.copyfile(root/"video_thumbnail.h",p/"video_thumbnail.h")
    (p/"check.c").write_text(src,encoding="ascii")
    (p/"invalid.mp4").write_bytes(b"bad video file")
    with wave.open(str(p/"tone.wav"),"wb") as tone:
        tone.setnchannels(1);tone.setsampwidth(2);tone.setframerate(8000);tone.writeframes(bytes(16000))
    libs=("avformat-62","avcodec-62","avutil-60","swscale-9")
    for name in libs:
        exports=subprocess.run(["dumpbin","/EXPORTS",str(dlls/(name+".dll"))],capture_output=True,text=True,check=True)
        symbols=re.findall(r"^\s+\d+\s+[A-F0-9]+\s+[A-F0-9]+\s+([A-Za-z_]\w*)",exports.stdout,re.M)
        assert symbols,name
        (p/(name+".def")).write_text("LIBRARY "+name+".dll\nEXPORTS\n"+"\n".join(symbols),encoding="ascii")
        subprocess.run(["lib","/NOLOGO","/DEF:"+name+".def","/MACHINE:X64","/OUT:"+name+".lib"],cwd=p,check=True)
    subprocess.run(["cl","/nologo","/std:c11","/experimental:c11atomics","/Iinclude","check.c",*[n+".lib" for n in libs]],cwd=p,check=True)
    env=os.environ.copy();env["PATH"]=str(dlls)+os.pathsep+env["PATH"]
    subprocess.run([str(p/"check.exe")],cwd=p,env=env,check=True)

