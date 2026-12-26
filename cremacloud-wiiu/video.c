#include "video.h"
#include "video_clock.h"
#include <string.h>
#ifdef CREAM_VIDEO
#include <SDL2/SDL.h>
#include <pthread.h>
#ifdef __WIIU__
#include <coreinit/thread.h>
#include <coreinit/cache.h>
#endif
#include <stdatomic.h>
#include <stdio.h>
#include <errno.h>
#include <limits.h>
#include <sys/stat.h>
#include <libavformat/avformat.h>
#include <libavcodec/avcodec.h>
#include <libswscale/swscale.h>
#include "video_fast.h"
#include "video_rows.h"
#include "video_native.h"
#include <libavutil/avconfig.h>


enum { FRAME_W=VIDEO_FRAME_MAX_W, FRAME_H=VIDEO_FRAME_MAX_H, MAX_MEDIA_MS=21600000 };
static bool running, background;
static pthread_t worker;
static char requested[600], opened[600];
static atomic_bool cancel, done, paused, pending_frame, suspended, os_suspended;
static atomic_int status, duration, position, jump, resume_from;
static atomic_uint quality_tier, decoder_backend, decoder_fallbacks;
static atomic_uint present_fps=VIDEO_PRESENT_FPS, decoded_count, dropped_count;
static atomic_uint decode_us,convert_us,upload_us,scene_count;
static atomic_uint tv_swap_us,pad_swap_us,gpu_compose_us,output_count;
static unsigned unique_presented, last_present_revision; /* rendering thread */
static int requested_seek=-1; /* UI thread, consumed on opening */
/* Bounded six-picture FIFO, plus displayed and worker-owned slots.
 * The UI takes ownership only when actually drawing. */
static pthread_mutex_t picture_lock=PTHREAD_MUTEX_INITIALIZER;
static _Alignas(32) uint32_t buffers[VIDEO_READY_DEPTH+2][FRAME_W*FRAME_H + 16];
static uint32_t *decoded=buffers[0], *displayed=buffers[1];
typedef struct { uint32_t *pixels; unsigned w,h,stride; int pts; uint32_t due; bool preview; } QueuedPicture;
static QueuedPicture ready[VIDEO_READY_DEPTH]={{.pixels=buffers[2]},{.pixels=buffers[3]},
    {.pixels=buffers[4]},{.pixels=buffers[5]},{.pixels=buffers[6]},{.pixels=buffers[7]}};
_Static_assert(VIDEO_READY_DEPTH==6,"initial buffer ownership must cover every slot");
static unsigned head,queued,displayed_w,displayed_h,displayed_stride,late_run;
static _Alignas(32) uint32_t compact[FRAME_W*FRAME_H];
static unsigned compact_revision;
static atomic_uint drop_seek,drop_rate,drop_late,last_consumed_tick,pts_backwards;
static atomic_uint decode_late,queue_late,native_reorder_inputs;
static atomic_uint queue_full_ms,parallel_pictures;
/* Caller holds the picture lock and has checked capacity. */
static void publish_picture(unsigned w,unsigned h,int pts,uint32_t due,bool preview)
{
    const unsigned tail=(head+queued)%VIDEO_READY_DEPTH;
    uint32_t *old=ready[tail].pixels;
    ready[tail]=(QueuedPicture){decoded,w,h,clip_upload_width(w),pts,due,preview};
    decoded=old;
    ++queued;
    atomic_store(&pending_frame,true);
}
static void clear_pictures_locked(void)
{
    queued=0;late_run=0;
    atomic_store(&pending_frame,false);
}
static void discard_picture(void)
{
    pthread_mutex_lock(&picture_lock);
    clear_pictures_locked();
    pthread_mutex_unlock(&picture_lock);
}
static void request_seek(int pos,bool only_idle)
{
    pthread_mutex_lock(&picture_lock);
    if(!only_idle || atomic_load(&jump)<0) {
        clear_pictures_locked();
        atomic_store(&jump,pos);
    }
    pthread_mutex_unlock(&picture_lock);
}
static int shown_status, shown_position;
static unsigned frame_revision;
#ifdef CREAM_VIDEO_AUDIO
#include <libswresample/swresample.h>
#include "audio.h"
#include "video_audio_stage.h"
static atomic_bool clip_audio;
static ClipAudioStage timed_audio; /* one worker; bounded ~200KiB */
static atomic_uint audio_backpressure,audio_overflow,audio_trim,audio_staged_peak,demux_us,audio_decode_us;
static void drain_timed_audio(ClipClock *clock);
static void refresh_clip_audio(void)
{
    bool has=atomic_load(&clip_audio) && !atomic_load(&cancel);
    audio_clip_mode(has,has && !atomic_load(&paused) && !atomic_load(&suspended) &&
        atomic_load(&status)==VIDEO_PLAYING);
}
#else
static void refresh_clip_audio(void){}
#endif

static bool interrupted(void)
{
    return atomic_load(&cancel) || atomic_load(&jump)>=0;
}
static int abort_io(void *opaque)
{
    (void)opaque;
    return atomic_load(&cancel);
}
typedef struct { FILE *file; long length; } ClipFile;
static int clip_read(void *opaque,uint8_t *buf,int size)
{
    ClipFile *clip=opaque;
    if(atomic_load(&cancel))return AVERROR_EXIT;
    size_t n=fread(buf,1,(size_t)size,clip->file);
    if(n)return (int)n;
    return feof(clip->file)?AVERROR_EOF:AVERROR(EIO);
}
static int64_t clip_seek(void *opaque,int64_t offset,int whence)
{
    ClipFile *clip=opaque;
    if(whence & AVSEEK_SIZE)return clip->length;
    whence&=~AVSEEK_FORCE;
    long here=ftell(clip->file);
    if(here<0 || (whence!=SEEK_SET && whence!=SEEK_CUR && whence!=SEEK_END))return AVERROR(EIO);
    int64_t origin=whence==SEEK_CUR?here:whence==SEEK_END?clip->length:0;
    if(offset < -origin || offset > clip->length-origin)return AVERROR(EINVAL);
    long next=(long)(origin+offset);
    return fseek(clip->file,next,SEEK_SET)?AVERROR(EIO):next;
}

static bool clip_active(void)
{
    return !atomic_load(&paused) && !atomic_load(&suspended) && !atomic_load(&os_suspended);
}

/* Queue up to six real PTS pictures. No overwrite on a polling-only UI
 * tick; the consumer chooses at render time. Preserve the true due time
 * even when late, so catch-up is measured against the media/audio clock. */
static bool schedule_picture(unsigned w,unsigned h,int pts,bool preview,ClipClock *clock)
{
    uint32_t blocked_at=0;bool full=false;
    while(!interrupted()) {
        const uint32_t ticks=SDL_GetTicks();
        const bool playing=clip_active();
        const int ahead=pts-clip_clock_update(clock,ticks,playing);
#ifdef CREAM_VIDEO_AUDIO
        if(playing && !preview)drain_timed_audio(clock);
#endif
        if(preview || (playing && ahead<=VIDEO_PREROLL_MS+100)) {
            pthread_mutex_lock(&picture_lock);
            if(!interrupted() && queued<VIDEO_READY_DEPTH && (preview || clip_active())) {
                if(full)atomic_fetch_add(&queue_full_ms,ticks-blocked_at);
                publish_picture(w,h,pts,preview?ticks:ticks+(uint32_t)ahead,preview);
                pthread_mutex_unlock(&picture_lock);
                return true;
            }
            bool blocked=queued>=VIDEO_READY_DEPTH && playing;
            if(blocked && !full){full=true;blocked_at=ticks;}
            pthread_mutex_unlock(&picture_lock);
            if(!blocked && full){atomic_fetch_add(&queue_full_ms,ticks-blocked_at);full=false;}
        }else if(full){atomic_fetch_add(&queue_full_ms,ticks-blocked_at);full=false;}
        SDL_Delay(playing?1:8);
    }
    return false;
}

static int clip_ms(int64_t t, AVRational base)
{
    if(t==AV_NOPTS_VALUE)return -1;
    int64_t ms=av_rescale_q(t,base,(AVRational){1,1000});
    return ms>MAX_MEDIA_MS?MAX_MEDIA_MS:ms<0?0:(int)ms;
}

#ifdef CREAM_VIDEO_AUDIO
/* Timed audio cannot sleep the shared demux/decode worker waiting for
 * the device ring. Keep future PCM and pump opportunistically, including
 * while waiting for picture space. Audio-only keeps its independent path. */
static unsigned stage_pending(void *opaque){(void)opaque;return audio_clip_pending();}
static size_t stage_write(void *opaque,const int16_t *pcm,size_t n)
{(void)opaque;return audio_clip_write(pcm,n);}
static void drain_timed_audio(ClipClock *clock)
{
    if(!timed_audio.len || interrupted() || !clip_active())return;
    const int now=clip_clock_update(clock,SDL_GetTicks(),true);
    const ClipStagePump result=clip_stage_pump(&timed_audio,now,stage_pending,stage_write,NULL);
    if(result.blocked)atomic_fetch_add(&audio_backpressure,1);
    if(result.trimmed)atomic_fetch_add(&audio_trim,result.trimmed);
}
static void queue_timed_audio(const int16_t *pcm,size_t count,int64_t at,ClipClock *clock)
{
    drain_timed_audio(clock);
    if(interrupted())return;
    size_t copied=clip_stage_push(&timed_audio,pcm,count,at);
    unsigned peak=atomic_load(&audio_staged_peak);
    if(timed_audio.frames>peak)atomic_store(&audio_staged_peak,timed_audio.frames);
    /* Grossly non-interleaved or malformed streams may exceed the staging
     * budget. Keep earlier timestamped audio and never freeze video. Log
     * actual overflowing sample frames rather than hiding the condition. */
    if(copied<count)atomic_fetch_add(&audio_overflow,(unsigned)(count-copied));
    drain_timed_audio(clock);
}
static bool audio_send_packet(AVCodecContext *codec,SwrContext *convert,AVFrame *frame,AVPacket *packet,
                              int64_t *written,ClipClock *clock,AVRational base,int64_t origin,
                              int64_t *next_sample)
{
    if(avcodec_send_packet(codec,packet)<0)return false;
    int rc;
    /* Keep PCM scratch off the heap: many small AAC packets otherwise
     * repeatedly allocate and free work buffers while decoding video. */
    _Alignas(32) int16_t pcm[12288*2];
    while((rc=avcodec_receive_frame(codec,frame))>=0) {
        if(frame->nb_samples<=0 || frame->nb_samples>6144 ||
           frame->sample_rate!=codec->sample_rate || frame->format!=codec->sample_fmt ||
           av_channel_layout_compare(&frame->ch_layout,&codec->ch_layout)!=0) {
            av_frame_unref(frame);
            return false;
        }
        int frames=swr_get_out_samples(convert,frame->nb_samples);
        if(frames<=0 || frames>12288){av_frame_unref(frame);return false;}
        const int64_t stamp=frame->best_effort_timestamp!=AV_NOPTS_VALUE?
            frame->best_effort_timestamp:frame->pts;
        uint8_t *out[]={(uint8_t *)pcm};
        int count=swr_convert(convert,out,frames,(const uint8_t **)frame->extended_data,frame->nb_samples);
        av_frame_unref(frame);
        if(count>0 && written) {
            size_t sent=0;
            while(sent<(size_t)count && !interrupted()) {
                size_t n=0;
                if(clip_active())
                    n=audio_clip_write(pcm+sent*2,(size_t)count-sent);
                sent+=n; *written+=n;
                int64_t heard=*written-audio_clip_pending();
                atomic_store(&position,(int)(heard<0?0:heard/48));
                if(!n)SDL_Delay(8);
            }
        } else if(count>0 && clock && next_sample) {
            int64_t at=stamp!=AV_NOPTS_VALUE ? clip_time_offset(av_rescale_q(stamp,base,(AVRational){1,48000}),origin) : *next_sample;
            if(at==AV_NOPTS_VALUE)at=(int64_t)clock->elapsed*VIDEO_PCM_PER_MS;
            if(at>=-(int64_t)MAX_MEDIA_MS*VIDEO_PCM_PER_MS && at<=(int64_t)MAX_MEDIA_MS*VIDEO_PCM_PER_MS) {
                queue_timed_audio(pcm,(size_t)count,at,clock);
                *next_sample=at+count;
            }
        }
        if(count<0)return false;
    }
    return rc==AVERROR(EAGAIN)||rc==AVERROR_EOF;
}
#endif

static unsigned clip_elapsed_us(uint64_t start)
{
    uint64_t frequency=SDL_GetPerformanceFrequency();
    uint64_t ticks=SDL_GetPerformanceCounter()-start;
    if(!frequency)return 0;
    if(ticks/frequency>5)return 5000000u;
    return (unsigned)(ticks*1000000u/frequency);
}

static bool decode_attempt(bool allow_hw)
{
    bool used_native=false, any_picture=false;
#ifdef __WIIU__
    ClipNative hw={0};
#else
    (void)allow_hw;
#endif
    ClipRows convert_rows={0};
    AVFormatContext *file=avformat_alloc_context();
    AVCodecContext *decoder=NULL;
    const AVCodecParameters *video_params=NULL;
#ifdef __WIIU__
#define CLIP_SEND(pkt) (used_native?clip_native_send(&hw,pkt):avcodec_send_packet(decoder,pkt))
#define CLIP_RECEIVE() (used_native?clip_native_receive(&hw):avcodec_receive_frame(decoder,frame))
#else
#define CLIP_SEND(pkt) avcodec_send_packet(decoder,pkt)
#define CLIP_RECEIVE() avcodec_receive_frame(decoder,frame)
#endif
#ifdef CREAM_VIDEO_AUDIO
    AVCodecContext *audio_decoder=NULL;
    SwrContext *resample=NULL;
    AVFrame *audio_frame=NULL;
    int audio_track=-1;
    int64_t written=0,next_audio_sample=AV_NOPTS_VALUE;
    clip_stage_reset(&timed_audio);atomic_store(&audio_staged_peak,0);
#endif
    AVPacket *packet=NULL;
    AVFrame *frame=NULL;
    struct SwsContext *scale=NULL;
    VideoStatus end=VIDEO_ERROR;
    AVIOContext *input=NULL;
    ClipFile clip={0};
    struct stat st;
    if(!file || stat(opened,&st) || !S_ISREG(st.st_mode) ||
       st.st_size<=0 || st.st_size>LONG_MAX)goto finish;
    clip.file=fopen(opened,"rb");
    if(!clip.file)goto finish;
    clip.length=(long)st.st_size;
    unsigned char *buffer=av_malloc(65536);
    if(!buffer)goto finish;
    input=avio_alloc_context(buffer,65536,0,&clip,clip_read,NULL,clip_seek);
    if(!input){av_free(buffer);goto finish;}
    file->pb=input;
    file->flags|=AVFMT_FLAG_CUSTOM_IO;
    file->interrupt_callback=(AVIOInterruptCB){abort_io,NULL};
    file->max_streams=32;
    file->probesize=524288;
    file->max_analyze_duration=2000000;
    if(avformat_open_input(&file,NULL,NULL,NULL)<0 || avformat_find_stream_info(file,NULL)<0) {
        end=VIDEO_INVALID_FILE;goto finish;
    }
    int track=av_find_best_stream(file,AVMEDIA_TYPE_VIDEO,-1,-1,NULL,0);
    if(track>=0 && (file->streams[track]->disposition & AV_DISPOSITION_ATTACHED_PIC))track=-1;
    if(track<0) {
        /* An attached album cover is not a timed video track. If the best-stream
         * heuristic selected it, still look for a supported real video track. */
        bool timed_video=false;
        for(unsigned i=0;i<file->nb_streams;++i) {
            const AVStream *stream=file->streams[i];
            if(stream->codecpar->codec_type!=AVMEDIA_TYPE_VIDEO ||
               (stream->disposition&AV_DISPOSITION_ATTACHED_PIC))continue;
            timed_video=true;
            if(avcodec_find_decoder(stream->codecpar->codec_id)){track=(int)i;break;}
        }
        if(timed_video && track<0){end=VIDEO_CODEC;goto finish;}
    }
    const bool audio_only=track<0;
    ClipQuality quality={0};
    packet=av_packet_alloc();
    if(!packet)goto finish;
    if(!audio_only) {
        video_params=file->streams[track]->codecpar;
        const AVCodecParameters *params=video_params;
        if(params->width<1 || params->height<1 || params->width>1920 || params->height>1280 ||
           (int64_t)params->width*params->height>1920*1088) {
            end=VIDEO_RESOLUTION;goto finish;
        }
        frame=av_frame_alloc();
        if(!frame)goto finish;
#ifdef __WIIU__
        used_native=allow_hw && clip_native_open(&hw,params,frame);
#endif
        if(!used_native) {
            /* Software decode must stay below the established input limit. */
            if(params->width>1280 || params->height>1280 ||
               (int64_t)params->width*params->height>1280*720) {
                end=VIDEO_RESOLUTION;goto finish;
            }
            const AVCodec *codec=avcodec_find_decoder(params->codec_id);
            if(!codec){end=VIDEO_CODEC;goto finish;}
            decoder=avcodec_alloc_context3(codec);
            if(!decoder || avcodec_parameters_to_context(decoder,params)<0)goto finish;
            const char *cfg=avcodec_configuration();
            const bool threads=cfg && !strstr(cfg,"--disable-pthreads");
            decoder->thread_count=threads?2:1;
            decoder->pkt_timebase=file->streams[track]->time_base;
            decoder->max_pixels=1280*736;
            if(avcodec_open2(decoder,codec,NULL)<0)goto finish;
        }
        quality=clip_quality_initial((unsigned)params->width,(unsigned)params->height);
        if(used_native)quality.tier=0;
        atomic_store(&quality_tier,quality.tier);
        atomic_store(&decoder_backend,used_native?2u:1u);
    }
#ifdef CREAM_VIDEO_AUDIO
    audio_track=av_find_best_stream(file,AVMEDIA_TYPE_AUDIO,-1,-1,NULL,0);
    if(audio_track>=0 && audio_clip_ready()) {
        const AVCodecParameters *audio_params=file->streams[audio_track]->codecpar;
        const AVCodec *aac=avcodec_find_decoder(audio_params->codec_id);
        audio_decoder=aac?avcodec_alloc_context3(aac):NULL;
        const AVChannelLayout stereo=AV_CHANNEL_LAYOUT_STEREO;
        if(audio_decoder)audio_decoder->pkt_timebase=file->streams[audio_track]->time_base;
        if(audio_decoder && avcodec_parameters_to_context(audio_decoder,audio_params)>=0 &&
           avcodec_open2(audio_decoder,aac,NULL)>=0 && audio_decoder->sample_rate>=16000 && audio_decoder->sample_rate<=96000 &&
           audio_decoder->ch_layout.nb_channels>=1 && audio_decoder->ch_layout.nb_channels<=2 &&
           swr_alloc_set_opts2(&resample,&stereo,AV_SAMPLE_FMT_S16,48000,&audio_decoder->ch_layout,
             audio_decoder->sample_fmt,audio_decoder->sample_rate,0,NULL)>=0 && swr_init(resample)>=0 &&
           (audio_frame=av_frame_alloc())) {
            audio_clip_reset();
            atomic_store(&clip_audio,true);
            refresh_clip_audio();
        } else audio_track=-1;
    } else audio_track=-1;
    if(audio_only) {
        if(audio_track<0){end=VIDEO_CODEC;goto finish;}
        track=audio_track;
        atomic_store(&status,VIDEO_PAUSED);
        refresh_clip_audio();
    }
#else
    if(audio_only){end=VIDEO_UNSUPPORTED;goto finish;}
#endif
    AVStream *stream=file->streams[track];
    const AVRational nominal=audio_only?(AVRational){0,1}:av_guess_frame_rate(file,stream,NULL);
    const unsigned cap=clip_present_rate(nominal.num,nominal.den);
    const int nominal_ms=(int)clip_nominal_step(nominal.num,nominal.den);
    atomic_store(&present_fps,cap);
    if(!audio_only && cap==60) {
        if(quality.tier<(used_native?1u:2u))quality.tier=used_native?1u:2u;
        atomic_store(&quality_tier,quality.tier);
    }
    int total=clip_ms(file->duration,AV_TIME_BASE_Q);
    atomic_store(&duration,total<0?0:total);
    int previous_pts=-1,target=audio_only?-1:0,last_picture_pts=-1;
    const bool rate_limited=clip_rate_limited(nominal.num,nominal.den,cap);
    const int64_t start_pts=stream->start_time==AV_NOPTS_VALUE?0:stream->start_time;
    const int media_audio_lead=
#ifdef CREAM_VIDEO_AUDIO
        !audio_only&&audio_track>=0?VIDEO_OUTPUT_LEAD_MS:0;
    const int64_t audio_origin=av_rescale_q(start_pts,stream->time_base,(AVRational){1,48000});
#else
        0;
#endif
    bool eof=false;
    ClipClock clock;
    clip_clock_start(&clock,SDL_GetTicks(),0,media_audio_lead,false);
    for(;;) {
        if(atomic_load(&cancel))break;
        int seek=atomic_exchange(&jump,-1);
        if(seek>=0) {
            discard_picture();
            if(total>0 && seek>=total)seek=total-1;
            const int64_t delta=av_rescale_q(seek,(AVRational){1,1000},stream->time_base);
            if(delta<0 || start_pts>INT64_MAX-delta ||
               av_seek_frame(file,track,start_pts+delta,AVSEEK_FLAG_BACKWARD)<0)continue;
            if(decoder)avcodec_flush_buffers(decoder);
#ifdef __WIIU__
            if(used_native) {
                /* Reinitialize reference picture buffers for a random seek.
                 * Never feed a new GOP to the decoder's previous DPB. */
                clip_native_close(&hw);
                av_frame_unref(frame);
                if(!clip_native_open(&hw,video_params,frame)) {
                    int expected=-1;atomic_compare_exchange_strong(&jump,&expected,seek);
                    goto finish;
                }
            }
#endif
#ifdef CREAM_VIDEO_AUDIO
            if(audio_track>=0) {
                audio_clip_mode(true,false);
                audio_clip_reset();
                clip_stage_reset(&timed_audio);
                avcodec_flush_buffers(audio_decoder);
                if(audio_only)written=(int64_t)seek*VIDEO_PCM_PER_MS;
                next_audio_sample=(int64_t)seek*VIDEO_PCM_PER_MS;
                swr_close(resample);
                if(swr_init(resample)<0){audio_track=-1;atomic_store(&clip_audio,false);refresh_clip_audio();}
            }
#endif
            previous_pts=-1;target=seek;last_picture_pts=-1;eof=false;any_picture=false;
            if(audio_only)atomic_store(&position,seek);
            /* Let B-picture reorder, conversion and a first slow UI paint run
             * ahead of playback instead of dropping the clip's first frames.
             * Apply the exact same lead to audio (after old samples are
             * flushed) and video; ordinary pause/resume does not add delay. */
            unsigned preroll=!audio_only && clip_active()?VIDEO_PREROLL_MS:0;
#ifdef CREAM_VIDEO_AUDIO
            if(preroll && audio_track>=0) {
                static const int16_t lead_silence[VIDEO_PREROLL_MS*VIDEO_PCM_PER_MS*2]={0};
                preroll=(unsigned)audio_clip_write(lead_silence,preroll*VIDEO_PCM_PER_MS)/VIDEO_PCM_PER_MS;
            }
#endif
            clip_clock_start(&clock,SDL_GetTicks(),seek,media_audio_lead+(int)preroll,clip_active());
            if(clip_active()) {
                atomic_store(&status,VIDEO_PLAYING);
                refresh_clip_audio();
            }
        }
        if(atomic_load(&os_suspended) || atomic_load(&suspended) || (atomic_load(&paused) && (audio_only || target<0))) {
            if(!atomic_load(&os_suspended) && !atomic_load(&suspended))atomic_store(&status,VIDEO_PAUSED);
            clip_clock_update(&clock,SDL_GetTicks(),false);
            SDL_Delay(8);
            continue;
        }
#ifdef CREAM_VIDEO_AUDIO
        if(audio_only) {
            if(audio_track<0){end=VIDEO_UNSUPPORTED;goto finish;}
            int read=av_read_frame(file,packet);
            if(read==AVERROR_EOF) {
                audio_send_packet(audio_decoder,resample,audio_frame,NULL,&written,NULL,stream->time_base,0,NULL);
                while(audio_clip_pending() && !interrupted())SDL_Delay(8);
                if(interrupted())continue;
                if(total>=0)atomic_store(&position,total);
                atomic_store(&status,VIDEO_END);refresh_clip_audio();
                while(!interrupted())SDL_Delay(12);
            } else if(read<0)goto finish;
            else {
                if(packet->stream_index==audio_track) {
                    const int pts=clip_ms(clip_time_offset(packet->pts,start_pts),stream->time_base);
                    if(target<0 || pts<0 || pts>=target) {
                        target=-1;
                        atomic_store(&status,VIDEO_PLAYING);
                        refresh_clip_audio();
                        if(!audio_send_packet(audio_decoder,resample,audio_frame,packet,&written,NULL,stream->time_base,0,NULL))goto finish;
                    }
                }
                av_packet_unref(packet);
            }
            continue;
        }
#endif
#ifdef CREAM_VIDEO_AUDIO
        if(audio_track>=0)drain_timed_audio(&clock);
#endif
        if(!eof) {
#ifdef CREAM_VIDEO_AUDIO
            const uint64_t demux_start=SDL_GetPerformanceCounter();
#endif
            int got=av_read_frame(file,packet);
#ifdef CREAM_VIDEO_AUDIO
            atomic_fetch_add(&demux_us,clip_elapsed_us(demux_start));
#endif
            if(got==AVERROR_EOF) {eof=true; const uint64_t decode_start=SDL_GetPerformanceCounter();
                const int flush_result=CLIP_SEND(NULL);atomic_fetch_add(&decode_us,clip_elapsed_us(decode_start));
                if(flush_result<0)goto finish;}
            else if(got<0)goto finish;
            else {
                if(packet->stream_index!=track) {
#ifdef CREAM_VIDEO_AUDIO
                    if(packet->stream_index==audio_track && (!atomic_load(&paused) || target<0)) {
                        const uint64_t audio_start=SDL_GetPerformanceCounter();
                        if(!audio_send_packet(audio_decoder,resample,audio_frame,packet,NULL,&clock,
                            file->streams[audio_track]->time_base,audio_origin,&next_audio_sample)) {
                            audio_track=-1;clip_stage_reset(&timed_audio);
                            atomic_store(&clip_audio,false);refresh_clip_audio();
                        }
                        atomic_fetch_add(&audio_decode_us,clip_elapsed_us(audio_start));
                    }
#endif
                    av_packet_unref(packet);continue;
                }
                if(decoder && decoder->codec_id==AV_CODEC_ID_H264) {
                    const int dts=packet->dts!=AV_NOPTS_VALUE?
                        clip_ms(clip_time_offset(packet->dts,start_pts),stream->time_base):-1;
                    const int now=clip_clock_update(&clock,SDL_GetTicks(),clip_active());
                    // Preserve every reference frame; let the decoder skip only
                    // disposable pictures on genuine sustained decode backlog.
                    decoder->skip_frame=target<0 && clip_active() &&
                        clip_overdue_for_decode(dts,now,decoder->skip_frame==AVDISCARD_NONREF)?
                        AVDISCARD_NONREF:AVDISCARD_DEFAULT;
                    /* Deblocking is costly on Espresso. On overload, omit it
                     * on non-reference pictures first, then non-key pictures
                     * only in the most aggressive tier. Reference pictures
                     * themselves are always decoded (except pre-existing
                     * nonref frame skip). Seeking retains ordinary filtering. */
                    decoder->skip_loop_filter=target<0 && clip_active()?
                        (quality.tier>=2?AVDISCARD_NONKEY:
                         quality.tier?AVDISCARD_NONREF:AVDISCARD_DEFAULT):AVDISCARD_DEFAULT;
                }
                const uint64_t decode_start=SDL_GetPerformanceCounter();
#ifdef __WIIU__
                const unsigned reverse_before=hw.backward_inputs;
#endif
                int rc=CLIP_SEND(packet);
#ifdef __WIIU__
                /* Preserve the hardware-order diagnostic even though ordered
                 * presentation no longer steps backwards. */
                if(used_native && hw.backward_inputs!=reverse_before)
                    atomic_fetch_add(&native_reorder_inputs,hw.backward_inputs-reverse_before);
#endif
                atomic_fetch_add(&decode_us,clip_elapsed_us(decode_start));
                av_packet_unref(packet);
                if(rc<0)goto finish;
            }
        }
        int got=AVERROR(EAGAIN);
        while(!interrupted()) {
            const uint64_t decode_start=SDL_GetPerformanceCounter();
            got=CLIP_RECEIVE();
            atomic_fetch_add(&decode_us,clip_elapsed_us(decode_start));
            if(got<0 || interrupted())break;
            int64_t stamp=frame->best_effort_timestamp;
            int t=clip_ms(clip_time_offset(stamp,start_pts),stream->time_base);
            atomic_fetch_add(&decoded_count,1);
            if(t<0)t=previous_pts<0?0:previous_pts+nominal_ms;
            if(t<target){atomic_fetch_add(&dropped_count,1);atomic_fetch_add(&drop_seek,1);continue;}
            if(frame->width<1 || frame->height<1 || frame->width>(used_native?1920:1280) || frame->height>1280 ||
               (int64_t)frame->width*frame->height>(used_native?1920*1088:1280*720)){end=VIDEO_RESOLUTION;goto finish;}
            const bool preview_seek=atomic_load(&paused) && target>=0;
            if(previous_pts>=0 && t<previous_pts)atomic_fetch_add(&pts_backwards,1);
            previous_pts=t;
            const int presentation=clip_clock_update(&clock,SDL_GetTicks(),clip_active());
            clip_quality_observe(&quality,t,presentation,clip_active(),target>=0);
            atomic_store(&quality_tier,quality.tier);
            if(!preview_seek && rate_limited && target<0 &&
               clip_same_present_slot(t,last_picture_pts,cap)) {
                atomic_fetch_add(&dropped_count,1);atomic_fetch_add(&drop_rate,1);continue;
            }
            /* On genuine decode starvation, advance to the audio clock
             * only if the viewer received another picture recently. */
            if(!preview_seek && target<0 && presentation-t>200 &&
               SDL_GetTicks()-atomic_load(&last_consumed_tick)<120u) {
                atomic_fetch_add(&dropped_count,1);atomic_fetch_add(&drop_late,1);atomic_fetch_add(&decode_late,1);continue;
            }
            unsigned w,h;
            const unsigned tier=target>=0?0:quality.tier;
            if(used_native)clip_hw_output_dimensions((unsigned)frame->width,(unsigned)frame->height,tier,&w,&h);
            else clip_output_dimensions((unsigned)frame->width,(unsigned)frame->height,tier,&w,&h);
            /* Native NV12 and software YUV420 go directly into RGBA8888 via
             * the worker's lookup-table converter. No 16-bit upload/swizzle. */
            const uint64_t convert_start=SDL_GetPerformanceCounter();
            const unsigned upload_stride=clip_upload_width(w);
            if(!clip_convert_rows(&convert_rows,frame,decoded,w,h,upload_stride,used_native)) {
#ifdef __WIIU__
                /* The fast path invalidates each core's sampled rows itself.
                 * Generic swscale still reads arbitrary rows on this core. */
                if(used_native)clip_native_sync_pixels(&hw);
#endif
                scale=sws_getCachedContext(scale,frame->width,frame->height,frame->format,(int)w,(int)h,
                    AV_PIX_FMT_RGBA,SWS_FAST_BILINEAR,NULL,NULL,NULL);
                uint8_t *planes[]={(uint8_t *)decoded,NULL,NULL,NULL};
                int stride[]={(int)(upload_stride*4),0,0,0};
                const int matrix=frame->colorspace==AVCOL_SPC_BT709?SWS_CS_ITU709:
                    frame->colorspace==AVCOL_SPC_BT2020_NCL?SWS_CS_BT2020:SWS_CS_ITU601;
                const int *coeff=sws_getCoefficients(matrix);
                const bool full=frame->color_range==AVCOL_RANGE_JPEG || frame->format==AV_PIX_FMT_YUVJ420P;
                if(!scale || !coeff || sws_setColorspaceDetails(scale,coeff,full,coeff,1,0,1<<16,1<<16)<0 ||
                   sws_scale(scale,(const uint8_t *const *)frame->data,frame->linesize,0,frame->height,planes,stride)!=(int)h)
                    goto finish;
#if !AV_HAVE_BIGENDIAN
                /* Host tests/ports use numerical RGBA words as well. */
                for(unsigned y=0;y<h;++y)for(unsigned x=0;x<w;++x) {
                    const size_t i=(size_t)y*upload_stride+x;
                    const uint8_t *px=(const uint8_t *)&decoded[i];
                    const uint32_t rgb=((uint32_t)px[0]<<24)|((uint32_t)px[1]<<16)|((uint32_t)px[2]<<8)|255u;
                    decoded[i]=rgb;
                }
#endif
                for(unsigned y=0;y<h;++y) {
                    uint32_t *out=decoded+(size_t)y*upload_stride;
                    for(unsigned x=w;x<upload_stride;++x)out[x]=out[w-1];
                }
            }else if(convert_rows.started && w*h>=100000u)atomic_fetch_add(&parallel_pictures,1);
            atomic_fetch_add(&convert_us,clip_elapsed_us(convert_start));
            // Publish ahead with PTS; only consumer exposes the queued picture.
            if(!schedule_picture(w,h,t,preview_seek,&clock))break;
            target=-1;
            last_picture_pts=t;
            if(preview_seek)atomic_store(&resume_from,t);
            atomic_store(&status,atomic_load(&paused)?VIDEO_PAUSED:VIDEO_PLAYING);
            refresh_clip_audio();
            any_picture=true;
            // A paused seek publishes one preview but preserves decoder output.
            while(atomic_load(&paused)&&!interrupted()){
                clip_clock_update(&clock,SDL_GetTicks(),false);
                SDL_Delay(8);
            }
        }
        if(interrupted())continue;
        if(got==AVERROR_EOF) {
            if(used_native && !any_picture)goto finish;
            while(atomic_load(&pending_frame) && !interrupted()) {
#ifdef CREAM_VIDEO_AUDIO
                if(audio_track>=0)drain_timed_audio(&clock);
#endif
                SDL_Delay(4);
            }
            if(interrupted())continue;
#ifdef CREAM_VIDEO_AUDIO
            if(audio_track>=0) {
                audio_send_packet(audio_decoder,resample,audio_frame,NULL,NULL,&clock,
                    file->streams[audio_track]->time_base,audio_origin,&next_audio_sample);
                while((timed_audio.len || audio_clip_pending()) && !interrupted()) {
                    drain_timed_audio(&clock);
                    /* At EOF don't wait indefinitely for an invalid future
                     * timestamp beyond the known media duration. */
                    if(timed_audio.len) {
                        const int64_t sample=timed_audio.chunks[timed_audio.head].at;
                        const int limit=total>0?total+1000:clock.elapsed+2000;
                        if(sample>(int64_t)limit*VIDEO_PCM_PER_MS) {
                            atomic_fetch_add(&audio_overflow,timed_audio.frames);clip_stage_reset(&timed_audio);
                        }
                    }
                    SDL_Delay(4);
                }
                if(interrupted())continue;
            }
#endif
            if(total>0)atomic_store(&position,total);
            atomic_store(&status,VIDEO_END);
            refresh_clip_audio();
            while(!interrupted())SDL_Delay(12);
        } else if(got<0 && got!=AVERROR(EAGAIN))goto finish;
    }
    end=VIDEO_IDLE;
finish:
#ifdef CREAM_VIDEO_AUDIO
    atomic_store(&clip_audio,false);
    refresh_clip_audio();
    audio_clip_reset();
    av_frame_free(&audio_frame);avcodec_free_context(&audio_decoder);swr_free(&resample);
#endif
    clip_rows_close(&convert_rows);
    sws_freeContext(scale);
#ifdef __WIIU__
    clip_native_close(&hw);
#endif
    av_frame_free(&frame);av_packet_free(&packet);avcodec_free_context(&decoder);
    avformat_close_input(&file);
    if(input){av_freep(&input->buffer);avio_context_free(&input);}
    if(clip.file)fclose(clip.file);
    const bool fallback=used_native && end!=VIDEO_IDLE && !atomic_load(&cancel);
    if(fallback)discard_picture();
    if(!atomic_load(&cancel))atomic_store(&status,fallback?VIDEO_LOADING:end);
    atomic_store(&decoder_backend,0);
#undef CLIP_SEND
#undef CLIP_RECEIVE
    return fallback;
}

static void *decode(void *opaque)
{
    (void)opaque;
#ifdef __WIIU__
    OSSetThreadAffinity(OSGetCurrentThread(),OS_THREAD_ATTRIB_AFFINITY_CPU0|OS_THREAD_ATTRIB_AFFINITY_CPU2);
#endif
    if(decode_attempt(true) && !atomic_load(&cancel)) {
        atomic_fetch_add(&decoder_fallbacks,1);
        /* Retry once with a fresh software context at the last real playhead
         * (or a newer user seek). Keep the paused/playing intent unchanged. */
        int pos=atomic_load(&position);
        int expected=-1;
        atomic_compare_exchange_strong(&jump,&expected,pos<0?0:pos);
        decode_attempt(false);
    }
    atomic_store(&done,true);
    return NULL;
}

bool video_supported(void){return true;}
void video_set_path(const char *path)
{
    if(!path)path="";
    if(!strcmp(requested,path))return;
    snprintf(requested,sizeof(requested),"%s",path);
    requested_seek=-1;
    atomic_store(&present_fps,VIDEO_PRESENT_FPS);
    if(running)atomic_store(&cancel,true);
    refresh_clip_audio();
    displayed_w=displayed_h=displayed_stride=0;
    atomic_store(&quality_tier,0);
    ++frame_revision;
    atomic_store(&status,*path?VIDEO_LOADING:VIDEO_IDLE);
}
/* Pause/suspend does not age queued timestamps. Rebase only existing
 * pictures on transition back to active; worker continues its own media
 * clock from the same pause. */
static uint32_t picture_hold_start;
static void picture_hold(bool was_active)
{
    const bool active=clip_active();
    if(active==was_active)return;
    const uint32_t now=SDL_GetTicks();
    pthread_mutex_lock(&picture_lock);
    if(!active)picture_hold_start=now;
    else {
        const uint32_t delta=now-picture_hold_start;
        for(unsigned i=0;i<queued;++i)
            if(!ready[(head+i)%VIDEO_READY_DEPTH].preview)ready[(head+i)%VIDEO_READY_DEPTH].due+=delta;
    }
    pthread_mutex_unlock(&picture_lock);
}
void video_background(bool hidden)
{
    if(background==hidden)return;
    const bool was=clip_active();
    background=hidden;atomic_store(&suspended,hidden);picture_hold(was);refresh_clip_audio();
}
/* HOME callbacks do no blocking work. On acquisition rebase playback at the
 * last frame actually visible, not the old wall-clock deadlines. A paused
 * clip stays paused and is not restarted. */
void video_os_release(void){atomic_store(&os_suspended,true);}
void video_os_resume(void)
{
    if(!atomic_load(&os_suspended))return;
    if(running && !atomic_load(&cancel) && !atomic_load(&paused) &&
       atomic_load(&status)==VIDEO_PLAYING && atomic_load(&position)>=0)
        request_seek(atomic_load(&position),true);
    atomic_store(&os_suspended,false);
}
void video_toggle(void)
{
    int state=atomic_load(&status);
    if(state==VIDEO_PLAYING||state==VIDEO_PAUSED) {
        bool stop=!atomic_load(&paused);
        if(!stop) {
            const int resume=atomic_exchange(&resume_from,-1);
            if(resume>=0)request_seek(resume,true);
        }
        const bool was=clip_active();
        atomic_store(&paused,stop);picture_hold(was);
        atomic_store(&status,stop?VIDEO_PAUSED:VIDEO_PLAYING);
        refresh_clip_audio();
    } else if(state==VIDEO_END) {
        atomic_store(&paused,false);
        request_seek(0,true);
    }
}
void video_seek_absolute(int milliseconds)
{
    if(!*requested)return;
    int p=milliseconds<0?0:milliseconds;
    if(p>MAX_MEDIA_MS)p=MAX_MEDIA_MS;
    if(!running || strcmp(requested,opened)) {requested_seek=p;return;}
    if(atomic_load(&cancel))return;
    int max=atomic_load(&duration);
    if(max>0 && p>=max)p=max-1;
    atomic_store(&resume_from,-1);
    request_seek(p,false);
}
void video_play_from(int milliseconds)
{
    if(!running || atomic_load(&cancel) || strcmp(requested,opened))return;
    /* Explicit bookmark wins over the old paused-preview resume point.
     * Publish the requested seek before releasing the worker from pause. */
    video_seek_absolute(milliseconds);
    atomic_store(&paused,false);
    atomic_store(&status,VIDEO_PLAYING);
    refresh_clip_audio();
}
void video_jump(int milliseconds)
{
    const int cur=atomic_load(&position);
    if(cur<0)return;
    const int64_t p=(int64_t)cur+milliseconds;
    video_seek_absolute(p<0?0:p>MAX_MEDIA_MS?MAX_MEDIA_MS:(int)p);
}
/* Call once at the start of an actual rendered frame, before either
 * output reads displayed. Preview can also be taken while paused. */
bool video_present_picture(void)
{
    bool got_frame=false;
    if(running && atomic_load(&pending_frame)) {
        pthread_mutex_lock(&picture_lock);
        if(atomic_load(&cancel) || atomic_load(&jump)>=0)clear_pictures_locked();
        else if(queued && !atomic_load(&suspended)) {
            const uint32_t now=SDL_GetTicks();
            const unsigned fps=atomic_load(&present_fps);
            const bool playing=!atomic_load(&paused);
            /* Preserve a sequence through one slow UI frame; only one extra
             * catch-up step per present unless the system genuinely stalled
             * for many consecutive media intervals. Never leave modest skew
             * permanently accumulating: four late presents trigger a step. */
            bool stepped=false;
            if(playing && queued>1u && !ready[head].preview) {
                const uint32_t oldest=ready[head].due,next=ready[(head+1)%VIDEO_READY_DEPTH].due;
                const bool persistent=clip_catchup_queued(now,oldest,next,fps,&late_run);
                while(queued>1u && !ready[head].preview &&
                      ((!stepped && (persistent || clip_skip_queued(now,ready[head].due,ready[(head+1)%VIDEO_READY_DEPTH].due,fps))) ||
                       clip_expired_queued(now,ready[head].due,ready[(head+1)%VIDEO_READY_DEPTH].due,fps))) {
                    head=(head+1)%VIDEO_READY_DEPTH;--queued;stepped=true;late_run=0;
                    atomic_fetch_add(&dropped_count,1);atomic_fetch_add(&drop_late,1);atomic_fetch_add(&queue_late,1);
                }
            }else late_run=0;
            QueuedPicture *pic=&ready[head];
            if(pic->preview || (playing && clip_render_due(now,pic->due,fps))) {
                displayed_w=pic->w;displayed_h=pic->h;displayed_stride=pic->stride;
                uint32_t *back=displayed;displayed=pic->pixels;pic->pixels=back;
                atomic_store(&position,pic->pts);
                atomic_store(&last_consumed_tick,now);
                ++frame_revision;
                got_frame=true;
                head=(head+1)%VIDEO_READY_DEPTH;--queued;
                atomic_store(&pending_frame,queued!=0);
            }
        }
        pthread_mutex_unlock(&picture_lock);
    }
    return got_frame;
}

bool video_tick(void)
{
    /* Preview is needed to trigger its first scene. During playback the
     * poll loop cannot consume pictures that aren't rendered. */
    bool got_frame=atomic_load(&paused) && video_present_picture();
    if(running && atomic_load(&done)) {
        pthread_join(worker,NULL);running=false;
    }
    if(!running && strcmp(opened,requested)) {
        snprintf(opened,sizeof(opened),"%s",requested);
        if(*opened) {
            atomic_store(&cancel,false);atomic_store(&done,false);discard_picture();
            atomic_store(&jump,requested_seek);requested_seek=-1;
            atomic_store(&position,-1);atomic_store(&duration,0);
            atomic_store(&paused,true);atomic_store(&resume_from,-1);atomic_store(&status,VIDEO_LOADING);
            pthread_attr_t attr;
            if(pthread_attr_init(&attr)==0) {
                if(pthread_attr_setstacksize(&attr,512*1024)==0)
                    running=pthread_create(&worker,&attr,decode,NULL)==0;
                pthread_attr_destroy(&attr);
            }
            if(!running)atomic_store(&status,VIDEO_ERROR);
        }
    }
    int state=atomic_load(&status),pts=atomic_load(&position)/75;
    bool redraw=got_frame || state!=shown_status || pts!=shown_position;
    shown_status=state;shown_position=pts;
    return redraw;
}
unsigned video_quality_tier(void){return atomic_load(&quality_tier);}
unsigned video_decoder_backend(void){return atomic_load(&decoder_backend);}
unsigned video_decoder_fallbacks(void){return atomic_load(&decoder_fallbacks);}
unsigned video_present_fps(void){return atomic_load(&present_fps);}
unsigned video_decoded_frames(void){return atomic_load(&decoded_count);}
unsigned video_dropped_frames(void){return atomic_load(&dropped_count);}
unsigned video_unique_presented_frames(void){return unique_presented;}
VideoWork video_work(void) {
    return (VideoWork){atomic_load(&decode_us),atomic_load(&convert_us),
                       atomic_load(&upload_us),atomic_load(&scene_count),atomic_load(&drop_seek),
                       atomic_load(&drop_rate),atomic_load(&drop_late),atomic_load(&pts_backwards),
                       atomic_load(&decode_late),atomic_load(&queue_late),atomic_load(&native_reorder_inputs),
                       atomic_load(&queue_full_ms),atomic_load(&parallel_pictures)
#ifdef CREAM_VIDEO_AUDIO
                       ,atomic_load(&demux_us),atomic_load(&audio_decode_us),atomic_load(&audio_backpressure),
                       atomic_load(&audio_overflow),atomic_load(&audio_trim),atomic_load(&audio_staged_peak)
#else
                       ,0,0,0,0,0,0
#endif
                       ,atomic_load(&tv_swap_us),atomic_load(&pad_swap_us),
                       atomic_load(&gpu_compose_us),atomic_load(&output_count)
                       };
}
void video_note_upload(unsigned us){atomic_fetch_add(&upload_us,us);}
void video_note_scene(void){atomic_fetch_add(&scene_count,1);}
void video_note_output(unsigned tv_us,unsigned pad_us,unsigned compose_us)
{
    atomic_fetch_add(&tv_swap_us,tv_us);atomic_fetch_add(&pad_swap_us,pad_us);
    atomic_fetch_add(&gpu_compose_us,compose_us);atomic_fetch_add(&output_count,1);
}

void video_note_present(unsigned revision)
{
    if(revision && revision!=last_present_revision) {
        last_present_revision=revision;++unique_presented;
    }
}
unsigned video_frame_revision(void){return frame_revision;}
VideoStatus video_status(void){return (VideoStatus)atomic_load(&status);}
int video_duration(void){return atomic_load(&duration);}
int video_position(void){return atomic_load(&position);}
bool video_frame_dimensions(unsigned *w,unsigned *h)
{
    *w=displayed_w;*h=displayed_h;
    return *w && *h;
}
const uint32_t *video_frame_upload(unsigned *w,unsigned *h,unsigned *stride)
{
    *stride=displayed_stride;
    return video_frame_dimensions(w,h)?displayed:NULL;
}
const uint32_t *video_frame(unsigned *w,unsigned *h)
{
    if(!video_frame_dimensions(w,h))return NULL;
    if(displayed_stride==displayed_w)return displayed;
    /* CPU fallback/capture and tiny filmstrip only; the GPU uses padded
     * owner buffer directly and never compacts or reallocates per frame. */
    if(compact_revision!=frame_revision) {
        for(unsigned y=0;y<displayed_h;++y)
            memcpy(compact+(size_t)y*displayed_w,displayed+(size_t)y*displayed_stride,
                   displayed_w*sizeof(*displayed));
        compact_revision=frame_revision;
    }
    return compact;
}
void video_shutdown(void)
{
    atomic_store(&cancel,true);
    if(running)pthread_join(worker,NULL);
    running=false;
}
#else
bool video_supported(void){return false;}
void video_set_path(const char *path){(void)path;}
void video_background(bool b){(void)b;}
void video_os_release(void){}
void video_os_resume(void){}
void video_toggle(void){}
void video_jump(int ms){(void)ms;}
void video_seek_absolute(int ms){(void)ms;}
void video_play_from(int ms){(void)ms;}
unsigned video_decoder_backend(void){return 0;}
unsigned video_decoder_fallbacks(void){return 0;}
unsigned video_present_fps(void){return VIDEO_PRESENT_FPS;}
unsigned video_decoded_frames(void){return 0;}
unsigned video_dropped_frames(void){return 0;}
unsigned video_unique_presented_frames(void){return 0;}
VideoWork video_work(void){return (VideoWork){0};}
void video_note_upload(unsigned us){(void)us;}
void video_note_scene(void){}
void video_note_output(unsigned tv_us,unsigned pad_us,unsigned compose_us){(void)tv_us;(void)pad_us;(void)compose_us;}
void video_note_present(unsigned revision){(void)revision;}
bool video_tick(void){return false;}
bool video_present_picture(void){return false;}
unsigned video_quality_tier(void){return 0;}
unsigned video_frame_revision(void){return 0;}
VideoStatus video_status(void){return VIDEO_UNSUPPORTED;}
int video_duration(void){return 0;}
int video_position(void){return 0;}
bool video_frame_dimensions(unsigned *w,unsigned *h){*w=*h=0;return false;}
const uint32_t *video_frame(unsigned *w,unsigned *h){*w=*h=0;return 0;}
const uint32_t *video_frame_upload(unsigned *w,unsigned *h,unsigned *stride){*w=*h=*stride=0;return 0;}
void video_shutdown(void){}
#endif
