"""Exercise the adaptive work reduction and actual FFmpeg decode+convert on Windows."""
from pathlib import Path
import os,re,shutil,subprocess,tempfile
root=Path(__file__).resolve().parents[1]
headers=Path(os.environ["CREAM_FFMPEG_HOST_INCLUDE"])
dlls=Path(os.environ["CREAM_FFMPEG_HOST_BIN"])
src=r"""
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <libavcodec/avcodec.h>
#include <libswscale/swscale.h>
#include "video_clock.h"
#include "video_fast.h"
static void assert_close(unsigned a,unsigned b){assert(abs((int)a-(int)b)<=5);}
int main(void)
{
    ClipQuality q=clip_quality_initial(1280,720);
    assert(q.tier==1);
    for(unsigned i=0;i<2;++i)clip_quality_observe(&q,100,350,true,false);
    assert(q.tier==1);
    clip_quality_observe(&q,100,350,true,false);
    assert(q.tier==2);
    clip_quality_observe(&q,100,100,true,true);
    assert(q.good==0 && q.tier==2); /* seeks cannot restore/reduce by themselves */
    for(unsigned i=0;i<45;++i)clip_quality_observe(&q,100,125,true,false);
    assert(q.tier==1);
    for(unsigned i=0;i<45;++i)clip_quality_observe(&q,100,125,true,false);
    assert(q.tier==0);
    unsigned w,h;
    clip_output_dimensions(1280,720,2,&w,&h);assert(w==288 && h==162);
    clip_output_dimensions(720,1280,2,&w,&h);assert(w==91 && h==162);
    clip_output_dimensions(64,48,0,&w,&h);assert(w==64 && h==48); /* no CPU upscale */
    clip_output_dimensions(0,42,1,&w,&h);assert(w==0 && h==0);
    clip_hw_output_dimensions(1280,720,0,&w,&h);assert(w==640 && h==360);
    clip_hw_output_dimensions(720,1280,0,&w,&h);assert(w==202 && h==360);
    clip_hw_output_dimensions(1280,720,2,&w,&h);assert(w==433 && h==244);
    /* Verify visible channel identity and padding with an independent NV12
     * red/green/blue/black/white test pattern, including poisoned padding. */
    uint8_t ly[16*2],uv[16];uint32_t rgb[10],planar[10];
    memset(ly,0x34,sizeof(ly));memset(uv,0xee,sizeof(uv));
    const uint8_t ys[]={81,145,41,16,235},us[]={90,54,240,128,128},vs[]={240,34,110,128,128};
    uint8_t u[8],v[8];
    for(unsigned i=0;i<5;++i) {
        ly[i*2]=ly[i*2+1]=ly[16+i*2]=ly[17+i*2]=ys[i];
        uv[i*2]=u[i]=us[i];uv[i*2+1]=v[i]=vs[i];
    }
    AVFrame pattern={0};pattern.width=10;pattern.height=2;
    pattern.format=AV_PIX_FMT_NV12;pattern.colorspace=AVCOL_SPC_SMPTE170M;pattern.color_range=AVCOL_RANGE_MPEG;
    pattern.data[0]=ly;pattern.data[1]=uv;pattern.linesize[0]=pattern.linesize[1]=16;
    assert(clip_fast_rgba(&pattern,rgb,10,1));
    assert((rgb[0]>>24)>245 && ((rgb[0]>>16)&255)<8 && ((rgb[0]>>8)&255)<8);
    assert((rgb[2]>>24)<8 && ((rgb[2]>>16)&255)>245 && ((rgb[2]>>8)&255)<8);
    assert((rgb[4]>>24)<8 && ((rgb[4]>>16)&255)<8 && ((rgb[4]>>8)&255)>245);
    assert(rgb[6]==0x000000ff && rgb[8]==0xffffffff);
    pattern.format=AV_PIX_FMT_YUV420P;pattern.data[1]=u;pattern.data[2]=v;
    pattern.linesize[1]=pattern.linesize[2]=8;
    assert(clip_fast_rgba(&pattern,planar,10,1));
    assert(!memcmp(rgb,planar,sizeof(rgb)));
    uint32_t padded[64*2+2];memset(padded,0,sizeof(padded));padded[0]=0x11223344;padded[129]=0x55667788;
    assert(clip_fast_rgba_stride(&pattern,padded+1,10,2,64));
    for(unsigned y=0;y<2;++y) {
        assert(!memcmp(padded+1+y*64,planar,sizeof(planar)));
        for(unsigned x=10;x<64;++x)assert(padded[1+y*64+x]==planar[9]);
    }
    assert(padded[0]==0x11223344 && padded[129]==0x55667788);
    assert(!clip_fast_rgba_stride(&pattern,padded,10,2,9));

    pattern.format=AV_PIX_FMT_NV12;pattern.data[1]=uv;pattern.linesize[1]=9;
    assert(!clip_fast_rgba(&pattern,rgb,10,1));
    /* Encode an actual FFmpeg frame and decode it using H.264 if available
     * (MPEG4 is a conservative fallback for hosts without a H.264 encoder).
     * The converter receives an actual decoder-owned YUV420 frame. */
    const AVCodec *enc=avcodec_find_encoder_by_name("libx264");
    if(!enc)enc=avcodec_find_encoder(AV_CODEC_ID_MPEG4);
    assert(enc);
    AVCodecContext *encoder=avcodec_alloc_context3(enc);assert(encoder);
    encoder->width=640;encoder->height=480;encoder->time_base=(AVRational){1,30};
    encoder->framerate=(AVRational){30,1};encoder->pix_fmt=AV_PIX_FMT_YUV420P;
    encoder->thread_count=1;encoder->max_b_frames=0;
    assert(avcodec_open2(encoder,enc,NULL)>=0);
    AVFrame *input=av_frame_alloc(),*frame=av_frame_alloc();assert(input && frame);
    input->width=640;input->height=480;input->format=AV_PIX_FMT_YUV420P;
    assert(av_frame_get_buffer(input,32)>=0);
    assert(av_frame_make_writable(input)>=0);
    for(int y=0;y<480;++y)memset(input->data[0]+y*input->linesize[0],90,640);
    for(int y=0;y<240;++y) {
       memset(input->data[1]+y*input->linesize[1],100,320);
       memset(input->data[2]+y*input->linesize[2],180,320);
    }
    input->pts=0;
    assert(avcodec_send_frame(encoder,input)>=0);
    assert(avcodec_send_frame(encoder,NULL)>=0);
    AVPacket *pkt=av_packet_alloc();assert(pkt && avcodec_receive_packet(encoder,pkt)>=0);
    const AVCodec *dec=avcodec_find_decoder(enc->id);assert(dec);
    AVCodecContext *decoder=avcodec_alloc_context3(dec);assert(decoder);
    decoder->thread_count=1;
    assert(avcodec_open2(decoder,dec,NULL)>=0);
    assert(avcodec_send_packet(decoder,pkt)>=0);
    if(avcodec_receive_frame(decoder,frame)<0) {
        assert(avcodec_send_packet(decoder,NULL)>=0);
        assert(avcodec_receive_frame(decoder,frame)>=0);
    }
    assert(frame->width==640 && frame->height==480 && frame->format==AV_PIX_FMT_YUV420P);
    frame->colorspace=AVCOL_SPC_SMPTE170M;
    frame->color_range=AVCOL_RANGE_MPEG;
    clip_output_dimensions(640,480,2,&w,&h);
    uint32_t fast[288*162+2];uint8_t ref[288*162*4];
    fast[0]=0xabcdef01;fast[w*h+1]=0x12345678;
    assert(clip_fast_rgba(frame,fast+1,w,h));
    assert(fast[0]==0xabcdef01 && fast[w*h+1]==0x12345678);
    struct SwsContext *sws=sws_getContext(frame->width,frame->height,frame->format,w,h,AV_PIX_FMT_RGBA,
                                         SWS_FAST_BILINEAR,NULL,NULL,NULL);
    assert(sws);
    uint8_t *planes[]={ref,NULL,NULL,NULL};int strides[]={4*(int)w,0,0,0};
    assert(sws_scale(sws,(const uint8_t*const*)frame->data,frame->linesize,0,frame->height,planes,strides)==(int)h);
    for(unsigned i=0;i<w*h;++i){
        uint32_t word=fast[1+i];
        assert_close(word>>24,ref[4*i]);assert_close((word>>16)&255,ref[4*i+1]);
        assert_close((word>>8)&255,ref[4*i+2]);assert((word&255)==255);
    }
    uint16_t native[288*162+2];
    native[0]=0x1122;native[w*h+1]=0x3344;
    assert(clip_fast_argb1555(frame,native+1,w,h));
    assert(native[0]==0x1122 && native[w*h+1]==0x3344);
    for(unsigned i=0;i<w*h;++i){
        const uint32_t old=fast[1+i],expanded=clip_argb1555_rgba(native[1+i]);
        assert(native[1+i]&0x8000);
        assert(native[1+i]==clip_argb1555_pack(old>>24,(old>>16)&255,(old>>8)&255));
        assert(abs((int)(expanded>>24)-(int)(old>>24))<=7);
        assert(abs((int)((expanded>>16)&255)-(int)((old>>16)&255))<=7);
        assert(abs((int)((expanded>>8)&255)-(int)((old>>8)&255))<=7);
    }
    assert(clip_argb1555_rgba(0xfc00)==0xff0000ff);
    assert(clip_argb1555_rgba(0x83e0)==0x00ff00ff);
    assert(clip_argb1555_rgba(0x801f)==0x0000ffff);
    int save=frame->linesize[0];frame->linesize[0]=1;
    assert(!clip_fast_rgba(frame,fast+1,w,h));assert(!clip_fast_argb1555(frame,native+1,w,h));frame->linesize[0]=save;
    frame->colorspace=AVCOL_SPC_BT2020_CL;
    assert(!clip_fast_rgba(frame,fast+1,w,h));assert(!clip_fast_argb1555(frame,native+1,w,h));
    sws_freeContext(sws);av_frame_free(&input);av_frame_free(&frame);av_packet_free(&pkt);
    avcodec_free_context(&decoder);avcodec_free_context(&encoder);
    puts("Adaptive tiers, hysteresis, aspect/no-upscale and real FFmpeg decoded-frame RGB sanity passed.");
    return 0;
}
"""
with tempfile.TemporaryDirectory() as tmp:
    p=Path(tmp)
    local=p/"include";shutil.copytree(headers,local)
    cfg=local/"libavutil"/"avconfig.h"
    c=re.sub(r"(#define AV_HAVE_BIGENDIAN\s+)\d+",r"\g<1>0",cfg.read_text())
    cfg.write_text(re.sub(r"(#define AV_HAVE_FAST_UNALIGNED\s+)\d+",r"\g<1>1",c))
    for f in ("video_fast.h","video_clock.h"):shutil.copyfile(root/f,p/f)
    (p/"check.c").write_text(src,encoding="ascii")
    libs=("avcodec-62","avutil-60","swscale-9")
    for name in libs:
        output=subprocess.run(["dumpbin","/EXPORTS",str(dlls/(name+".dll"))],capture_output=True,text=True,check=True)
        symbols=re.findall(r"^\s+\d+\s+[A-F0-9]+\s+[A-F0-9]+\s+([A-Za-z_]\w*)",output.stdout,re.M);assert symbols
        (p/(name+".def")).write_text("LIBRARY "+name+".dll\nEXPORTS\n"+"\n".join(symbols),encoding="ascii")
        subprocess.run(["lib","/NOLOGO","/DEF:"+name+".def","/MACHINE:X64","/OUT:"+name+".lib"],cwd=p,check=True)
    subprocess.run(["cl","/nologo","/std:c11","/Iinclude","check.c",*[n+".lib" for n in libs]],cwd=p,check=True)
    env=os.environ.copy();env["PATH"]=str(dlls)+os.pathsep+env["PATH"]
    subprocess.run([str(p/"check.exe")],cwd=p,env=env,check=True)
