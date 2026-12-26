#ifndef CREAM_MUSIC_OPUS_H
#define CREAM_MUSIC_OPUS_H
#ifdef CREAM_VIDEO_AUDIO
#include <errno.h>
#include <limits.h>
#include <libavformat/avformat.h>
#include <libavcodec/avcodec.h>
#include <libswresample/swresample.h>
#include <libavutil/mem.h>

enum {
    MUSIC_CONVERT_RATE=24000,
    MUSIC_CONVERT_MAX_FRAMES=1200*MUSIC_CONVERT_RATE,
    MUSIC_CONVERT_MAX_FILE=128*1024*1024,
    MUSIC_CONVERT_FRAME_CAP=65536,
    MUSIC_CONVERT_BUFFER_FRAMES=200000
};
typedef struct { FILE *file; long length; const atomic_bool *cancel; } MusicConvertInput;
typedef struct { const char *format; enum AVCodecID first, second; } MusicConvertFormat;

static MusicConvertFormat music_convert_format(MusicPickerKind kind)
{
    switch(kind){
    case MUSIC_PICK_OPUS:return (MusicConvertFormat){"ogg",AV_CODEC_ID_OPUS,AV_CODEC_ID_NONE};
    case MUSIC_PICK_OGG:return (MusicConvertFormat){"ogg",AV_CODEC_ID_VORBIS,AV_CODEC_ID_OPUS};
    case MUSIC_PICK_AAC:return (MusicConvertFormat){"aac",AV_CODEC_ID_AAC,AV_CODEC_ID_NONE};
    case MUSIC_PICK_M4A:return (MusicConvertFormat){"mov",AV_CODEC_ID_AAC,AV_CODEC_ID_NONE};
    case MUSIC_PICK_FLAC:return (MusicConvertFormat){"flac",AV_CODEC_ID_FLAC,AV_CODEC_ID_NONE};
    default:return (MusicConvertFormat){0};
    }
}
static bool music_convert_supported(MusicPickerKind kind)
{
    const MusicConvertFormat format=music_convert_format(kind);
    return format.format && av_find_input_format(format.format) &&
        (avcodec_find_decoder(format.first) ||
        (format.second!=AV_CODEC_ID_NONE && avcodec_find_decoder(format.second)));
}
static int music_convert_read(void *opaque,uint8_t *buf,int length)
{
    MusicConvertInput *in=opaque;
    if(atomic_load(in->cancel))return AVERROR_EXIT;
    long offset=ftell(in->file);
    if(offset<0 || offset>in->length)return AVERROR(EIO);
    long remaining=in->length-offset;
    if(remaining<length)length=(int)remaining;
    if(length<=0)return AVERROR_EOF;
    const size_t n=fread(buf,1,(size_t)length,in->file);
    return n?(int)n:feof(in->file)?AVERROR_EOF:AVERROR(EIO);
}
static int64_t music_convert_seek(void *opaque,int64_t offset,int whence)
{
    MusicConvertInput *in=opaque;
    if(atomic_load(in->cancel))return AVERROR_EXIT;
    if(whence&AVSEEK_SIZE)return in->length;
    whence&=~AVSEEK_FORCE;
    long start=whence==SEEK_SET?0:whence==SEEK_END?in->length:whence==SEEK_CUR?ftell(in->file):-1;
    if(start<0 || offset < -start || offset > in->length-start)return AVERROR(EINVAL);
    const long position=start+(long)offset;
    return fseek(in->file,position,SEEK_SET)?AVERROR(EIO):position;
}
static int music_convert_no_open(AVFormatContext *format,AVIOContext **io,const char *url,int flags,AVDictionary **options)
{
    (void)format;(void)io;(void)url;(void)flags;(void)options;
    return AVERROR(EACCES); /* Do not follow references or open other files/protocols. */
}
static void music_convert_le32(unsigned char bytes[4],uint32_t value)
{
    for(unsigned i=0;i<4;++i)bytes[i]=(unsigned char)(value>>(i*8));
}
static void music_convert_be32(unsigned char bytes[4],uint32_t value)
{
    for(unsigned i=0;i<4;++i)bytes[i]=(unsigned char)(value>>((3-i)*8));
}
static bool music_convert_write(FILE *out,FILE *compare,long compare_end,SwrContext *resampler,const AVFrame *frame,uint8_t *buffer,
                                uint32_t *frames)
{
    uint8_t *planes[]={buffer};
    if(frame && (frame->nb_samples<=0 || frame->nb_samples>MUSIC_CONVERT_FRAME_CAP))return false;
    if(swr_get_out_samples(resampler,frame?frame->nb_samples:0)>MUSIC_CONVERT_BUFFER_FRAMES)return false;
    int n=swr_convert(resampler,planes,MUSIC_CONVERT_BUFFER_FRAMES,
                      frame?(const uint8_t **)frame->extended_data:NULL,frame?frame->nb_samples:0);
    if(n<0 || (uint32_t)n>MUSIC_CONVERT_MAX_FRAMES-*frames)return false;
#if defined(__BYTE_ORDER__) && __BYTE_ORDER__ == __ORDER_BIG_ENDIAN__
    for(int i=0;i<n*4;i+=2){uint8_t byte=buffer[i];buffer[i]=buffer[i+1];buffer[i+1]=byte;}
#endif
    if(compare&&n){
        const long offset=ftell(compare);const size_t bytes=(size_t)n*4;
        if(offset<0||offset>compare_end||bytes>(uint64_t)(compare_end-offset))return false;
        uint8_t actual[4096];
        for(size_t i=0;i<bytes;){
            size_t step=bytes-i<sizeof(actual)?bytes-i:sizeof(actual);
            if(fread(actual,1,step,compare)!=step||memcmp(actual,buffer+i,step))return false;
            i+=step;
        }
    }else if(out&&n&&fwrite(buffer,4,(size_t)n,out)!=(size_t)n)return false;
    *frames+=(uint32_t)n;
    return true;
}
static bool music_convert_art(FILE *in,FILE *out,uint32_t *added)
{
    *added=0;
    if(fseek(in,0,SEEK_SET))return true;
    unsigned char *storage=NULL;
    MusicPicture pic=music_picture_file(in,&storage);
    if(!pic.bytes){free(storage);return true;}
    const char *mime=pic.bytes[0]==0x89?"image/png":"image/jpeg";
    const uint32_t mime_size=(uint32_t)strlen(mime)+1;
    const uint32_t frame_bytes=1+mime_size+2+(uint32_t)pic.size;
    const uint32_t id3_size=10+frame_bytes;
    const uint32_t chunk_size=10+id3_size;
    unsigned char header[28]={'i','d','3',' ',0,0,0,0,'I','D','3',3,0,0,0,0,0,0,'A','P','I','C',0,0,0,0,0,0};
    music_convert_le32(header+4,chunk_size);
    for(unsigned i=0;i<4;++i)header[14+i]=(unsigned char)((id3_size>>((3-i)*7))&127u);
    music_convert_be32(header+22,frame_bytes);
    const unsigned char pic_type[]={3,0}; /* Front cover, empty description. */
    bool ok=fwrite(header,1,sizeof(header),out)==sizeof(header) &&
        fputc(0,out)!=EOF && fwrite(mime,1,mime_size,out)==mime_size &&
        fwrite(pic_type,1,2,out)==2 && fwrite(pic.bytes,1,pic.size,out)==pic.size &&
        (!(chunk_size&1u) || fputc(0,out)!=EOF);
    if(ok)*added=8+chunk_size+(chunk_size&1u);
    free(storage);
    return ok;
}
static int music_convert_stream(const AVFormatContext *input,MusicConvertFormat type)
{
    int match=-1;
    for(unsigned i=0;i<input->nb_streams;++i){
        const AVStream *stream=input->streams[i];
        if(stream->codecpar->codec_type==AVMEDIA_TYPE_VIDEO &&
           !(stream->disposition&AV_DISPOSITION_ATTACHED_PIC))return -1;
        if(stream->codecpar->codec_type!=AVMEDIA_TYPE_AUDIO)continue;
        const enum AVCodecID codec=stream->codecpar->codec_id;
        if(match>=0 || (codec!=type.first && (type.second==AV_CODEC_ID_NONE || codec!=type.second)))return -1;
        match=(int)i;
    }
    return match;
}
/* Local-only demux/decode to a temporary PCM WAV. The caller closes and
 * renames only on success, keeps the original input, and may cancel at any time. */
static bool music_convert_run(FILE *source,FILE *out,FILE *compare,long compare_end,MusicPickerKind kind,const atomic_bool *cancel,bool include_art)
{
    if(fseek(source,0,SEEK_END))return false;
    const long length=ftell(source);
    if(length<1 || length>MUSIC_CONVERT_MAX_FILE || fseek(source,0,SEEK_SET))return false;
    const MusicConvertFormat type=music_convert_format(kind);
    const AVInputFormat *demuxer=type.format?av_find_input_format(type.format):NULL;
    if(!demuxer)return false;
    bool good=false;
    MusicConvertInput input={source,length,cancel};
    unsigned char wave[44]={
        'R','I','F','F',0,0,0,0,'W','A','V','E','f','m','t',' ',
        16,0,0,0,1,0,2,0,0xc0,0x5d,0,0,0x00,0x77,1,0,4,0,16,0,
        'd','a','t','a',0,0,0,0
    };
    AVFormatContext *format=avformat_alloc_context();
    AVPacket *packet=av_packet_alloc();
    AVFrame *frame=av_frame_alloc();
    AVCodecContext *codec=NULL;
    SwrContext *resampler=NULL;
    uint8_t *read=av_malloc(32768),*pcm=NULL;
    AVIOContext *io=read?avio_alloc_context(read,32768,0,&input,music_convert_read,NULL,music_convert_seek):NULL;
    uint32_t frames=0;
    int rate=0, sample_format=AV_SAMPLE_FMT_NONE,stream=-1;
    AVChannelLayout channels={0};
    if(!format || !packet || !frame || !io)goto cleanup;
    format->pb=io;
    format->flags|=AVFMT_FLAG_CUSTOM_IO;
    format->io_open=music_convert_no_open;
    format->probesize=256*1024;
    format->max_analyze_duration=2000000;
    format->max_streams=16;
    format->max_probe_packets=128;
    format->max_index_size=1024*1024;
    if(avformat_open_input(&format,NULL,demuxer,NULL)<0 ||
       music_convert_stream(format,type)<0 || avformat_find_stream_info(format,NULL)<0)goto cleanup;
    stream=music_convert_stream(format,type);
    if(stream<0)goto cleanup;
    const AVCodec *decoder=avcodec_find_decoder(format->streams[stream]->codecpar->codec_id);
    if(!decoder)goto cleanup;
    codec=avcodec_alloc_context3(decoder);
    if(!codec || avcodec_parameters_to_context(codec,format->streams[stream]->codecpar)<0)goto cleanup;
    codec->max_samples=MUSIC_CONVERT_FRAME_CAP*8;
    codec->thread_count=1;
    if(avcodec_open2(codec,decoder,NULL)<0 ||
       (out&&fwrite(wave,1,sizeof(wave),out)!=sizeof(wave)))goto cleanup;
    pcm=av_malloc(MUSIC_CONVERT_BUFFER_FRAMES*4u);
    if(!pcm)goto cleanup;
#ifdef __WIIU__
    unsigned comparison_packets=0;
#endif
    while(!atomic_load(cancel)){
#ifdef __WIIU__
        /* Legacy cover identification is a background comparison, not
           playback. Give the separate live music ring regular time slices. */
        if(compare&&++comparison_packets%24u==0)SDL_Delay(1);
#endif
        int status=av_read_frame(format,packet);
        const bool last=status==AVERROR_EOF;
        if(status<0 && !last)goto cleanup;
        if(!last && packet->stream_index!=stream){av_packet_unref(packet);continue;}
        if(avcodec_send_packet(codec,last?NULL:packet)<0)goto cleanup;
        av_packet_unref(packet);
        while((status=avcodec_receive_frame(codec,frame))==0 && !atomic_load(cancel)){
            if(!resampler || frame->sample_rate!=rate || frame->format!=sample_format ||
               av_channel_layout_compare(&channels,&frame->ch_layout)){
                if(frame->sample_rate<8000 || frame->sample_rate>192000 ||
                   frame->ch_layout.nb_channels<1 || frame->ch_layout.nb_channels>8)goto cleanup;
                if(resampler && !music_convert_write(out,compare,compare_end,resampler,NULL,pcm,&frames))goto cleanup;
                swr_free(&resampler);
                av_channel_layout_uninit(&channels);
                rate=frame->sample_rate;
                sample_format=frame->format;
                const AVChannelLayout stereo=AV_CHANNEL_LAYOUT_STEREO;
                if(av_channel_layout_copy(&channels,&frame->ch_layout)<0 ||
                   swr_alloc_set_opts2(&resampler,&stereo,AV_SAMPLE_FMT_S16,MUSIC_CONVERT_RATE,
                                       &channels,sample_format,rate,0,NULL)<0 ||
                   swr_init(resampler)<0)goto cleanup;
            }
            if(!music_convert_write(out,compare,compare_end,resampler,frame,pcm,&frames))goto cleanup;
            av_frame_unref(frame);
        }
        if(status!=AVERROR(EAGAIN) && status!=AVERROR_EOF)goto cleanup;
        if(last){
            uint32_t art_bytes=0;
            if(!resampler || !music_convert_write(out,compare,compare_end,resampler,NULL,pcm,&frames) ||
               !frames || atomic_load(cancel))goto cleanup;
            if(compare){good=ftell(compare)==compare_end;break;}
            if(!out||(include_art&&!music_convert_art(source,out,&art_bytes)))goto cleanup;
            const uint32_t bytes=frames*4;
            music_convert_le32(wave+4,36+bytes+art_bytes);
            music_convert_le32(wave+40,bytes);
            good=!fseek(out,0,SEEK_SET) && fwrite(wave,1,sizeof(wave),out)==sizeof(wave);
            break;
        }
    }
cleanup:
    av_free(pcm);
    av_channel_layout_uninit(&channels);
    swr_free(&resampler);
    avcodec_free_context(&codec);
    av_frame_free(&frame);
    av_packet_free(&packet);
    if(format)avformat_close_input(&format);
    if(io){av_freep(&io->buffer);avio_context_free(&io);}
    else av_free(read);
    return good;
}
static bool music_convert_output(FILE *source,FILE *out,MusicPickerKind kind,const atomic_bool *cancel)
{
    return out&&music_convert_run(source,out,NULL,0,kind,cancel,true);
}
static bool music_convert_preview_output(FILE *source,FILE *out,MusicPickerKind kind,const atomic_bool *cancel){
    return out&&music_convert_run(source,out,NULL,0,kind,cancel,false);
}
/* Strict full-stream comparison against an existing local converted WAV:
 * the identical decoder/resampler/byte order, no player and no output file.
 * A different duration or even one changed sample rejects the candidate. */
static bool music_convert_matches(FILE *source,FILE *existing,MusicPickerKind kind,const atomic_bool *cancel)
{
    MusicWav wav;
    if(!music_wav_open(existing,&wav)||wav.rate!=MUSIC_CONVERT_RATE||wav.channels!=2||
       wav.end<=wav.start||fseek(existing,wav.start,SEEK_SET))return false;
    return music_convert_run(source,NULL,existing,wav.end,kind,cancel,false);
}
#endif
#endif
