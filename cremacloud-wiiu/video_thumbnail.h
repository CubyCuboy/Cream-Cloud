#ifndef CREAM_VIDEO_THUMBNAIL_H
#define CREAM_VIDEO_THUMBNAIL_H
#ifdef CREAM_VIDEO
#include <SDL2/SDL.h>
#include <limits.h>
#include <errno.h>
#include <libavformat/avformat.h>
#include <libavcodec/avcodec.h>
#include <libavutil/imgutils.h>
#include <libswscale/swscale.h>

/* Single local-file reader. The underlying container never gets a URL or a
 * second file descriptor, and a gallery page cannot decode an entire clip. */
enum { VTHUMB_IO_BUDGET = 12*1024*1024, VTHUMB_PACKETS = 512, VTHUMB_MS = 2500 };
typedef struct {
    FILE *file;
    long length;
    size_t budget;
    uint32_t start;
    const atomic_bool *cancel;
} ThumbInput;
static bool vthumb_interrupted(const ThumbInput *input)
{
    return atomic_load(input->cancel) || SDL_GetTicks()-input->start>=VTHUMB_MS;
}
static int vthumb_abort(void *opaque){return vthumb_interrupted(opaque);}
static int vthumb_read(void *opaque,uint8_t *buf,int size)
{
    ThumbInput *in=opaque;
    if(vthumb_interrupted(in) || !in->budget) return AVERROR_EXIT;
    if((size_t)size>in->budget)size=(int)in->budget;
    size_t n=fread(buf,1,(size_t)size,in->file);
    in->budget-=n;
    return n?(int)n:AVERROR_EOF;
}
static int64_t vthumb_seek(void *opaque,int64_t offset,int whence)
{
    ThumbInput *in=opaque;
    if(whence&AVSEEK_SIZE)return in->length;
    if(vthumb_interrupted(in))return AVERROR_EXIT;
    whence&=~AVSEEK_FORCE;
    long here=ftell(in->file);
    if(here<0 || (whence!=SEEK_SET && whence!=SEEK_CUR && whence!=SEEK_END))return AVERROR(EINVAL);
    const int64_t base=whence==SEEK_CUR?here:whence==SEEK_END?in->length:0;
    if(offset < -base || offset > in->length-base)return AVERROR(EINVAL);
    const long position=(long)(base+offset);
    return fseek(in->file,position,SEEK_SET)?AVERROR(EIO):position;
}
static int vthumb_deny_extra(AVFormatContext *s,AVIOContext **pb,const char *url,
                             int flags,AVDictionary **options)
{
    (void)s;(void)pb;(void)url;(void)flags;(void)options;
    return AVERROR(EPERM);
}

static bool vthumb_save(AVFrame *frame,uint32_t *out,unsigned max_w,unsigned max_h,
                       unsigned *out_w,unsigned *out_h,struct SwsContext **scale)
{
    if(frame->width<1 || frame->height<1 || frame->width>1280 || frame->height>1280 ||
       (int64_t)frame->width*frame->height>1280*720)return false;
    int w=frame->width,h=frame->height;
    if(w>(int)max_w){h=h*(int)max_w/w;w=(int)max_w;}
    if(h>(int)max_h){w=w*(int)max_h/h;h=(int)max_h;}
    if(w<1)w=1;
    if(h<1)h=1;
    *scale=sws_getCachedContext(*scale,frame->width,frame->height,frame->format,
                                w,h,AV_PIX_FMT_RGBA,SWS_FAST_BILINEAR,NULL,NULL,NULL);
    if(!*scale)return false;
    uint8_t *rgba[4]={0};
    int strides[4]={0};
    if(av_image_alloc(rgba,strides,w,h,AV_PIX_FMT_RGBA,32)<0)return false;
    const bool valid=sws_scale(*scale,(const uint8_t *const *)frame->data,frame->linesize,
                               0,frame->height,rgba,strides)==h;
    if(valid) {
        for(int y=0;y<h;++y)for(int x=0;x<w;++x) {
            const uint8_t *p=rgba[0]+y*strides[0]+x*4;
            out[y*w+x]=(uint32_t)p[0]<<24|(uint32_t)p[1]<<16|(uint32_t)p[2]<<8|255u;
        }
        *out_w=(unsigned)w;*out_h=(unsigned)h;
    }
    av_freep(&rgba[0]);
    return valid;
}

static void video_thumbnail_info(const char *path,uint32_t *out,unsigned max_w,unsigned max_h,
                            unsigned *out_w,unsigned *out_h,const atomic_bool *stop,
                            unsigned *duration,unsigned *source_w,unsigned *source_h)
{
    *out_w=*out_h=*duration=*source_w=*source_h=0;
    struct stat st;
    if(!max_w || !max_h || atomic_load(stop) || stat(path,&st) || !S_ISREG(st.st_mode) ||
       st.st_size<=0 || st.st_size>LONG_MAX)return;
    ThumbInput in={fopen(path,"rb"),(long)st.st_size,VTHUMB_IO_BUDGET,SDL_GetTicks(),stop};
    if(!in.file)return;
    AVFormatContext *file=avformat_alloc_context();
    AVIOContext *io=NULL;
    AVPacket *packet=NULL;
    AVFrame *frame=NULL;
    AVCodecContext *codec=NULL;
    struct SwsContext *scale=NULL;
    if(!file)goto finish;
    uint8_t *buf=av_malloc(16384);
    if(!buf)goto finish;
    io=avio_alloc_context(buf,16384,0,&in,vthumb_read,NULL,vthumb_seek);
    if(!io){av_free(buf);goto finish;}
    file->pb=io;
    file->flags|=AVFMT_FLAG_CUSTOM_IO;
    file->io_open=vthumb_deny_extra;
    file->interrupt_callback=(AVIOInterruptCB){vthumb_abort,&in};
    file->probesize=65536;
    file->format_probesize=65536;
    file->max_streams=16;
    file->protocol_whitelist=av_strdup("");
    file->format_whitelist=av_strdup("mov,matroska,webm,avi,mp3,wav,aac,flac,ogg");
    if(!file->protocol_whitelist || !file->format_whitelist || avformat_open_input(&file,NULL,NULL,NULL)<0)goto finish;
    /* Header-only MP4 / MKV durations may be reported on the stream, and
     * audio formats often need a small packet probe. Keep the same
     * interrupt callback/reader budget and do not consume a whole video. */
    file->max_analyze_duration=750000;
    if(file->duration<=0)avformat_find_stream_info(file,NULL);
    if(file->duration>0 && file->duration/1000<=UINT_MAX)*duration=(unsigned)(file->duration/1000);
    int track=-1;
    for(unsigned i=0;i<file->nb_streams;++i) {
        const AVStream *s=file->streams[i];
        if(s->codecpar->codec_type==AVMEDIA_TYPE_VIDEO && !(s->disposition&AV_DISPOSITION_ATTACHED_PIC)
           ){track=(int)i;break;}
    }
    if(track<0)goto finish;
    const AVStream *stream=file->streams[track];
    int w=stream->codecpar->width,h=stream->codecpar->height;
    if(w>0 && h>0){*source_w=(unsigned)w;*source_h=(unsigned)h;}
    if(stream->duration>0 && stream->time_base.num>0) {
        int64_t ms=av_rescale_q(stream->duration,stream->time_base,(AVRational){1,1000});
        if(ms>0 && ms<=UINT_MAX)*duration=(unsigned)ms;
    }
    if(w>1280||h>1280||(int64_t)w*h>1280*720)goto finish;
    const AVCodec *type=avcodec_find_decoder(stream->codecpar->codec_id);
    if(!type)goto finish;
    codec=avcodec_alloc_context3(type);
    frame=av_frame_alloc();
    packet=av_packet_alloc();
    if(!codec || !frame || !packet || avcodec_parameters_to_context(codec,stream->codecpar)<0)goto finish;
    codec->thread_count=1;
    codec->max_pixels=1280*736;
    codec->pkt_timebase=stream->time_base;
    codec->skip_loop_filter=AVDISCARD_NONKEY;
    if(avcodec_open2(codec,type,NULL)<0)goto finish;
    const int64_t desired=av_rescale_q(1,(AVRational){1,1},stream->time_base);
    /* Reuse first decoded picture for short files or when the work budget
     * expires before the one-second picture. No full-size frame copy. */
    int64_t origin=stream->start_time;
    for(unsigned n=0;n<VTHUMB_PACKETS&&!vthumb_interrupted(&in);++n) {
        const int status=av_read_frame(file,packet);
        if(status<0 && status!=AVERROR_EOF)break;
        if(status==0 && packet->stream_index!=track){av_packet_unref(packet);continue;}
        const int sent=avcodec_send_packet(codec,status==AVERROR_EOF?NULL:packet);
        av_packet_unref(packet);
        if(sent<0 && sent!=AVERROR(EAGAIN))break;
        while(!atomic_load(stop) && avcodec_receive_frame(codec,frame)>=0){
            const int64_t pts=frame->best_effort_timestamp;
            if(pts!=AV_NOPTS_VALUE && origin==AV_NOPTS_VALUE)origin=pts;
            const bool at_target=pts!=AV_NOPTS_VALUE && origin!=AV_NOPTS_VALUE &&
                desired>=0 && origin<=INT64_MAX-desired && pts>=origin+desired;
            if((!*out_w || at_target) &&
                vthumb_save(frame,out,max_w,max_h,out_w,out_h,&scale) && at_target)goto finish;
            if(vthumb_interrupted(&in))goto finish;
        }
        if(status==AVERROR_EOF)break;
    }
finish:
    sws_freeContext(scale);
    av_frame_free(&frame);
    av_packet_free(&packet);
    avcodec_free_context(&codec);
    avformat_close_input(&file);
    if(io){av_freep(&io->buffer);avio_context_free(&io);}
    fclose(in.file);
}
#else
static void video_thumbnail_info(const char *path,uint32_t *out,unsigned max_w,unsigned max_h,
                            unsigned *out_w,unsigned *out_h,const atomic_bool *stop,
                            unsigned *duration,unsigned *source_w,unsigned *source_h)
{
    (void)path;(void)out;(void)max_w;(void)max_h;(void)stop;
    *out_w=*out_h=*duration=*source_w=*source_h=0;
}
#endif
static void video_thumbnail(const char *path,uint32_t *out,unsigned max_w,unsigned max_h,
                            unsigned *out_w,unsigned *out_h,const atomic_bool *stop)
{
    unsigned d,sw,sh;
    video_thumbnail_info(path,out,max_w,max_h,out_w,out_h,stop,&d,&sw,&sh);
}
#endif

