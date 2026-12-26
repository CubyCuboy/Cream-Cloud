#include "cream_paths.h"
#include "audio.h"
static void audio_play_gain(SoundCue cue,unsigned gain);
static void audio_play_pitch(SoundCue cue,unsigned gain,unsigned pitch);
#include "music_wav.h"
#include "music_cycle.h"
#include "music_art.h"
#include "music_metadata.h"
#include "album_raster.h"
#include "rockola_rules.h"
/* Artwork decoding is independent of the threaded gallery decoder's globals. */
#define STB_IMAGE_STATIC
#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_JPEG
#define STBI_ONLY_PNG
#define STBI_NO_STDIO
#define STBI_NO_SIMD
#define STBI_NO_THREAD_LOCALS
#define STBI_NO_FAILURE_STRINGS
#define STBI_MAX_DIMENSIONS MUSIC_IMAGE_SIDE_MAX
#include "third_party/stb_image.h"
#include "drive_profile_decode.inc"
#include <SDL.h>
#include <stdio.h>
#include <stdbool.h>
#include <dirent.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <stdatomic.h>
#include <pthread.h>
#ifdef __WIIU__
#include <coreinit/thread.h>
#include <coreinit/time.h>
#define CREAM_MUSIC_PREFETCH 1
#define CREAM_PICKER_ASYNC 1
#include "music_prefetch.h"
#endif
#include <errno.h>
#include <fcntl.h>
#include "music_opus.h"
#define CREAM_ALBUM_RECOVERY 1
#include "album_recovery.h"
#define TD_MAGIC_FOR(path) "CCALBM04"
#include "thumb_disk.h"
#undef TD_MAGIC_FOR
#include <sys/stat.h>
#include <unistd.h>
#define DR_MP3_IMPLEMENTATION
#define DR_MP3_NO_SIMD
#include "dr_mp3.h"
#include "audio_samples.inc"
#include "wiiu_cues.inc"
#ifdef CREAM_REST_POUR_PCM
extern const Uint8 rest_pour_pcm[],rest_pour_pcm_end[];
__asm__(".pushsection .rodata.rest_pour,\"a\",@progbits\n"
        ".global rest_pour_pcm,rest_pour_pcm_end\n"
        "rest_pour_pcm:\n.incbin \"" CREAM_REST_POUR_PCM "\"\nrest_pour_pcm_end:\n.popsection\n");
#endif

#ifdef CREAM_REST_HOLD_PCM
extern const Uint8 rest_hold_pcm[],rest_hold_pcm_end[];
__asm__(".pushsection .rodata.rest_hold,\"a\",@progbits\n"
        ".global rest_hold_pcm,rest_hold_pcm_end\n"
        "rest_hold_pcm:\n.incbin \"" CREAM_REST_HOLD_PCM "\"\nrest_hold_pcm_end:\n.popsection\n");
#endif

enum { MUSIC_BUFFER = 32768 };
static SDL_AudioDeviceID device;
enum { CLIP_RING_FRAMES=16384 };
static Sint16 clip_ring[CLIP_RING_FRAMES*2];
static atomic_uint clip_read,clip_written,clip_mode;
static atomic_bool video_focus,os_audio_suspended,clear_transients;

// One producer (the decoder) and one consumer (the SDL audio callback).
void audio_clip_mode(bool enabled,bool playing)
{
    atomic_store(&clip_mode,enabled?(playing?3u:1u):0u);
}
void audio_video_focus(bool enabled){atomic_store(&video_focus,enabled);}
void audio_clip_reset(void)
{
    if(device)SDL_LockAudioDevice(device);
    atomic_store(&clip_read,0);atomic_store(&clip_written,0);
    if(device)SDL_UnlockAudioDevice(device);
}
bool audio_clip_ready(void){return device!=0;}
unsigned audio_clip_pending(void)
{
    const unsigned read=atomic_load_explicit(&clip_read,memory_order_acquire);
    return atomic_load_explicit(&clip_written,memory_order_acquire)-read;
}
size_t audio_clip_write(const int16_t *samples,size_t frames)
{
    if(!device || !samples)return 0;
    unsigned write=atomic_load_explicit(&clip_written,memory_order_relaxed);
    unsigned read=atomic_load_explicit(&clip_read,memory_order_acquire);
    size_t space=CLIP_RING_FRAMES-(write-read);
    if(frames>space)frames=space;
    for(size_t i=0;i<frames;++i) {
        size_t slot=((size_t)write+i)&(CLIP_RING_FRAMES-1);
        clip_ring[slot*2]=samples[i*2];
        clip_ring[slot*2+1]=samples[i*2+1];
    }
    atomic_store_explicit(&clip_written,write+(unsigned)frames,memory_order_release);
    return frames;
}
static FILE *music;
static MusicWav music_wav;
static char choice_source[32][600];
static Uint8 music_buffer[MUSIC_BUFFER];
static size_t music_cursor, music_bytes;
static Sint16 music_left, music_right;
static bool music_ready;
static unsigned phase;
static drmp3 *decoder;
static Sint16 decoded[2048];
static size_t decoded_index, decoded_count;
static unsigned music_rate = 24000;
static MusicCycle music_cycle;
/* Counters describe actual callback-consumed 48 kHz stereo frames, never
 * the ahead-of-playback decoder position or a guessed file duration. */
static atomic_uint music_rendered_frames,music_exact_duration_ms,music_revision_counter;
static atomic_uint music_seek_request;
static atomic_bool effect_audition;
static unsigned effect_audition_gain=65536u;
unsigned audio_music_revision(void){return atomic_load(&music_revision_counter);}
void audio_effect_audition(bool enabled){atomic_store(&effect_audition,enabled);}
static uint32_t music_exact_ms(FILE *file,drmp3 *mp3,MusicWav wav,unsigned rate){
    uint64_t frames=0;
    if(!rate)return 0;
    if(mp3){
        /* dr_mp3 can obtain the exact length from Xing/Info. Do NOT scan an
           unknown-length MP3 on the UI thread or starve the PCM reservoir. */
        if(mp3->totalPCMFrameCount==DRMP3_UINT64_MAX)return 0;
        frames=drmp3_get_pcm_frame_count(mp3);
    }else if(wav.channels && wav.end>wav.start)frames=(uint64_t)(wav.end-wav.start)/(2u*wav.channels);
    else if(file){long at=ftell(file);if(at<0)return 0;
        if(fseek(file,0,SEEK_END))return 0;long end=ftell(file);if(fseek(file,at,SEEK_SET)||end<0)return 0;
        frames=(uint64_t)end/4u;
    }
    uint64_t ms=frames*1000u/rate;
    return ms && ms<=UINT32_MAX/3u?(uint32_t)ms:0;
}
static void music_timeline_new(uint32_t duration){
    atomic_store(&music_exact_duration_ms,duration);atomic_store(&music_rendered_frames,0);
    atomic_store(&music_seek_request,0);atomic_fetch_add(&music_revision_counter,1);
}
static uint32_t music_consumed_ms(void){return (uint32_t)((uint64_t)atomic_load(&music_rendered_frames)*1000u/48000u);}

#ifdef CREAM_MUSIC_PREFETCH
/* Only the source producer may perform music filesystem I/O/decode. The
 * callback never takes music_source_lock, even if an SD operation stalls. */
static atomic_bool muted,repeat_track=true;
static bool music_silenced;
static MusicPrefetch music_prefetch;
static pthread_mutex_t music_source_lock=PTHREAD_MUTEX_INITIALIZER;
static pthread_t music_worker;
static bool music_worker_running;
static atomic_bool music_worker_stop,music_restart_requested;
static atomic_bool music_buffering=true,music_io_wait;
static bool music_played,music_starved,music_read_missing;
static MusicReadRetry music_retry;
static atomic_uint music_underruns,music_recoveries,music_callback_gaps;
static atomic_bool music_callback_reset;
static bool music_restart(void);
static void music_reset_recovery(void)
{
    music_retry=(MusicReadRetry){0};
    music_read_missing=false;music_played=false;music_starved=false;
    atomic_store(&music_buffering,true);atomic_store(&music_io_wait,false);
}
#else
static bool muted,music_silenced,repeat_track=true;
#endif
static atomic_bool music_finished;
bool audio_music_timeline(uint32_t *position_ms,uint32_t *duration_ms){
    const uint32_t single=atomic_load(&music_exact_duration_ms);
    if(!single||(!music&&!decoder)){if(position_ms)*position_ms=0;if(duration_ms)*duration_ms=0;return false;}
    uint32_t duration=single,position=music_consumed_ms();
    if(!repeat_track&&music_cycle.system)duration*=SYSTEM_MUSIC_REPEATS;
    if(repeat_track)position%=single;else if(position>duration)position=duration;
    if(position_ms)*position_ms=position;if(duration_ms)*duration_ms=duration;return true;
}
bool audio_music_seek(uint32_t position_ms){
#ifdef CREAM_MUSIC_PREFETCH
    uint32_t duration;if(!music_worker_running||!audio_music_timeline(NULL,&duration))return false;
    if(position_ms>=duration)position_ms=duration-1u;
    atomic_store(&music_seek_request,position_ms+1u);return true;
#else
    (void)position_ms;return false;
#endif
}

typedef struct { uint32_t big[ALBUM_FULL*ALBUM_FULL],small[ALBUM_NORMAL*ALBUM_NORMAL],player[ALBUM_PLAYER_W*ALBUM_PLAYER_H],toast[ALBUM_TOAST*ALBUM_TOAST]; } AlbumPlanes;
#ifdef __WIIU__
static AlbumPlanes album_surfaces[4]; /* live, preview, worker and one planned next song */
#else
static AlbumPlanes album_surfaces[3];
#endif
typedef struct {
    AlbumPlanes *planes;bool preview;
    char path[880];
    uint64_t identity;int64_t modified;
    unsigned serial,worker_failures;
    char hint[880];
    MusicTags tags;
    unsigned width,height,small_w,small_h,player_w,player_h,toast_w,toast_h;
    bool loaded;
#ifdef __WIIU__
    bool requested;
#endif
} CoverCache;
static CoverCache track_cover={.planes=album_surfaces},preview_cover={.planes=album_surfaces+1,.preview=true};
#ifdef __WIIU__
static AlbumPlanes *album_spare=album_surfaces+2;
static CoverCache next_cover={.planes=album_surfaces+3};
static bool cover_accept_prepared;
static unsigned cover_promote_serial,cover_queue_serial;
static void cover_request_next(const char *path);
static void cover_cancel_next(void);
static bool cover_take_next(void);
/* Separate from audio mixing and source locks: only image workers can wait. */
static pthread_mutex_t album_decode_lock=PTHREAD_MUTEX_INITIALIZER;
#endif
#ifdef __WIIU__
static struct {
    pthread_t thread;
    bool active;
    atomic_bool done,cancel;
    CoverCache output;
    CoverCache *target;
} cover_job;
#endif
#ifdef CREAM_ALBUM_RECOVERY
static char album_root[192],gallery_album_hint[880];
/* One authentic high-resolution source raster, private to the image worker.
 * Uses the source's current size/mtime, never a song title or a previous
 * player's selected index. Gallery-to-library commits can reuse it. */
static struct {
    char path[880];uint64_t bytes;int64_t modified;unsigned w,h;
    uint32_t pixels[ALBUM_FULL*ALBUM_FULL];
} last_album_source;
static bool preserve_album_cover(const char *source,const char *destination,const atomic_bool *cancel);
#endif
static atomic_uint spectrum[AUDIO_SPECTRUM_BARS];
static int band_filter[AUDIO_SPECTRUM_BARS-1];

static void cover_set_identity(CoverCache *cover,const char *path,uint64_t identity,int64_t modified)
{
    if(!path || strlen(path)>=sizeof(cover->path))path="";
    if (strcmp(cover->path,path)||cover->identity!=identity||cover->modified!=modified) {
        snprintf(cover->path,sizeof(cover->path),"%s",path);
        cover->identity=identity;cover->modified=modified;
        ++cover->serial; /* reject stale A -> B -> A jobs, not merely different paths */
        cover->worker_failures=0;
#ifdef __WIIU__
        if(cover_job.active&&cover_job.target==cover)atomic_store(&cover_job.cancel,true);
#endif
        cover->loaded=false;
#ifdef __WIIU__
        cover->requested=*cover->path!=0; /* preload before the first toast/view */
#endif
        cover->width=cover->height=cover->small_w=cover->small_h=cover->player_w=cover->player_h=cover->toast_w=cover->toast_h=0;
        cover->tags=(MusicTags){0};
    }
}

static void cover_set_path(CoverCache *cover,const char *path){cover_set_identity(cover,path,0,0);}
#ifdef __WIIU__
static void cover_request_next(const char *path){
    cover_promote_serial=0;
    if(++cover_queue_serial==0)++cover_queue_serial;
    cover_set_identity(&next_cover,path,cover_queue_serial,0);
#ifdef CREAM_ALBUM_RECOVERY
    /* A direct upcoming track has its own identity. Never use an unrelated
       previously viewed gallery item's hint. */
    next_cover.hint[0]=0;
#endif
}
static void cover_cancel_next(void){
    if(!cover_promote_serial)cover_set_identity(&next_cover,NULL,0,0);
}
static bool cover_take_next(void){
    if(!next_cover.loaded||!next_cover.path[0]||strcmp(next_cover.path,track_cover.path))return false;
    AlbumPlanes *old=track_cover.planes;track_cover.planes=next_cover.planes;next_cover.planes=old;
    track_cover.tags=next_cover.tags;track_cover.width=next_cover.width;track_cover.height=next_cover.height;
    track_cover.small_w=next_cover.small_w;track_cover.small_h=next_cover.small_h;
    track_cover.player_w=next_cover.player_w;track_cover.player_h=next_cover.player_h;
    track_cover.toast_w=next_cover.toast_w;track_cover.toast_h=next_cover.toast_h;
    track_cover.loaded=true;track_cover.requested=false;cover_promote_serial=0;
    cover_set_identity(&next_cover,NULL,0,0);return true;
}
#endif
static void cover_select_track(const char *path){
    /* Explicit track/session commits are a new source generation, even if an
     * import recreated a track at the previous library filename. Loops and
     * pause/resume do not call this and keep the predecoded rasters. */
    cover_set_identity(&track_cover,path,track_cover.identity+1,0);
#ifdef __WIIU__
    cover_promote_serial=0;
    if(cover_accept_prepared&&path&&*path&&!strcmp(path,next_cover.path)){
        if(!cover_take_next())cover_promote_serial=track_cover.serial;
    }
    cover_accept_prepared=false;
#endif
#ifdef CREAM_ALBUM_RECOVERY
    snprintf(track_cover.hint,sizeof(track_cover.hint),"%s",gallery_album_hint);
#endif
}
static bool cover_rgba(CoverCache *cover,const uint8_t *pixels,unsigned w,unsigned h)
{
    if(!pixels||!music_image_dimensions(w,h))return false;
    album_raster(pixels,w,h,ALBUM_FULL,ALBUM_FULL,cover->planes->big,&cover->width,&cover->height);
    if(!cover->preview){
        album_raster(pixels,w,h,ALBUM_PLAYER_W,ALBUM_PLAYER_H,cover->planes->player,&cover->player_w,&cover->player_h);
        album_raster(pixels,w,h,ALBUM_TOAST,ALBUM_TOAST,cover->planes->toast,&cover->toast_w,&cover->toast_h);
    }
    album_raster(pixels,w,h,cover->preview?ALBUM_NORMAL:ALBUM_REST_W,cover->preview?ALBUM_NORMAL:ALBUM_REST_H,
                  cover->planes->small,&cover->small_w,&cover->small_h);
    return cover->width&&cover->height;
}
static bool cover_rasters(MusicPicture picture,void *context){
    CoverCache *cover=context;
    int w=0,h=0,ch=0;
    if(!picture.bytes||!stbi_info_from_memory(picture.bytes,(int)picture.size,&w,&h,&ch)||!music_image_dimensions(w,h))return false;
    unsigned char *pixels=stbi_load_from_memory(picture.bytes,(int)picture.size,&w,&h,&ch,4);
    if(!pixels)return false;
    bool ok=cover_rgba(cover,pixels,(unsigned)w,(unsigned)h);
    stbi_image_free(pixels);return ok;
}
#ifdef CREAM_ALBUM_RECOVERY
static bool cover_packed(CoverCache *cover,const uint32_t *pixels,unsigned w,unsigned h)
{
    if(!pixels||!w||!h||w>ALBUM_FULL||h>ALBUM_FULL)return false;
    uint8_t *rgba=malloc((size_t)w*h*4);
    if(!rgba)return false;
    for(size_t i=0;i<(size_t)w*h;++i){
        rgba[4*i]=pixels[i]>>24;rgba[4*i+1]=pixels[i]>>16;rgba[4*i+2]=pixels[i]>>8;rgba[4*i+3]=pixels[i];
    }
    bool ok=cover_rgba(cover,rgba,w,h);free(rgba);return ok;
}
static bool cover_load_path_unlocked(CoverCache *cover,const char *source,const atomic_bool *cancel)
{
    if(atomic_load(cancel)||!*source)return false;
    struct stat st;
    const bool identified=album_regular(source,&st);
    if(identified&&!strcmp(last_album_source.path,source)&&last_album_source.bytes==(uint64_t)st.st_size&&
       last_album_source.modified==(int64_t)st.st_mtime&&
       cover_packed(cover,last_album_source.pixels,last_album_source.w,last_album_source.h))return true;
    if(music_picture_visit(source,cover_rasters,cover)){
        /* Never record a low-quality gallery-only fallback as a full master. */
        struct stat after;
        if(identified&&album_regular(source,&after)&&st.st_size==after.st_size&&st.st_mtime==after.st_mtime){
            snprintf(last_album_source.path,sizeof(last_album_source.path),"%s",source);
            last_album_source.bytes=(uint64_t)st.st_size;last_album_source.modified=st.st_mtime;
            last_album_source.w=cover->width;last_album_source.h=cover->height;
            memcpy(last_album_source.pixels,cover->planes->big,(size_t)cover->width*cover->height*4);
        }
        return true;
    }
    /* When Gallery already has a genuine album thumbnail, its bounded
       disposable SD cache is a last-resort source. The entire path, size,
       timestamp and cache checksum must match; no generic icons are cached. */
    if(!identified||!*album_root||atomic_load(cancel))return false;
    char dir[400];snprintf(dir,sizeof(dir),"%s" CREAM_CONFIG_DIR "/cache/media",album_root);
    uint32_t *pixels=malloc(TD_MAX_W*TD_MAX_H*sizeof(uint32_t));
    if(!pixels)return false;
    unsigned w,h,duration,sw,sh;
    bool ok=td_decode_info(dir,source,st.st_size,st.st_mtime,pixels,&w,&h,&duration,&sw,&sh)&&
            w&&h&&cover_packed(cover,pixels,w,h);
    free(pixels);return ok;
}
static bool cover_load_path(CoverCache *cover,const char *source,const atomic_bool *cancel)
{
#ifdef __WIIU__
    pthread_mutex_lock(&album_decode_lock);
#endif
    const bool ok=cover_load_path_unlocked(cover,source,cancel);
#ifdef __WIIU__
    pthread_mutex_unlock(&album_decode_lock);
#endif
    return ok;
}
static bool cover_legacy_origin(CoverCache *cover,const atomic_bool *cancel)
{
    if(cover->preview||!album_from_library(cover->path,album_root)||atomic_load(cancel))return false;
    char verified[880]="";
    /* A just-viewed Gallery source is explicit local context, but still
       requires the same complete-file or complete-PCM identity proof. */
    if(cover->hint[0]&&album_music_filename(cover->hint)&&strcmp(cover->hint,cover->path)&&
       album_same_stem(cover->path,strrchr(cover->hint,'/')?strrchr(cover->hint,'/')+1:cover->hint)&&
       album_verified_source(cover->hint,cover->path,cancel))
        snprintf(verified,sizeof(verified),"%s",cover->hint);
    if(!verified[0]){
        char directory[400];snprintf(directory,sizeof(directory),"%s" CREAM_MEDIA_DIR,album_root);
        DIR *dir=opendir(directory);if(!dir)return false;
        unsigned checked=0,visited=0;bool ambiguous=false;struct dirent *entry;
        while(!atomic_load(cancel)&&(entry=readdir(dir))){
            /* Bound recovery to app-received tracks and a few name candidates,
               yield to the live audio ring. Never traverse the user's whole SD. */
            if(++visited>2048){ambiguous=true;break;}
#ifdef __WIIU__
            if((visited&31u)==0)SDL_Delay(2);
#endif
            if(!music_picker_component(entry->d_name)||!album_music_filename(entry->d_name)||!album_same_stem(cover->path,entry->d_name))continue;
            if(++checked>6){ambiguous=true;break;}
            char source[880];int n=snprintf(source,sizeof(source),"%s/%s",directory,entry->d_name);
            if(n<0||(size_t)n>=sizeof(source)||!album_verified_source(source,cover->path,cancel))continue;
            if(verified[0]){ambiguous=true;break;} /* never guess between distinct editions */
            snprintf(verified,sizeof(verified),"%s",source);
        }
        closedir(dir);
        if(ambiguous)return false;
    }
    if(!verified[0]||atomic_load(cancel)||!cover_load_path(cover,verified,cancel))return false;
    /* Save the original verified JPEG/PNG into the installed track's own
       config library once, so subsequent playback does not reconvert it
       for identification. If only a cached raster remains, keep it as-is;
       never manufacture replacement encoded artwork. */
    (void)preserve_album_cover(verified,cover->path,cancel);
    return true;
}
#endif
static void cover_decode_cancellable(CoverCache *cover,const atomic_bool *cancel)
{
    if(cover->loaded)return;
    cover->loaded=true;
    if(!cover->path[0])return;
    if(!cover->preview){
        FILE *file=fopen(cover->path,"rb");
        if(file){cover->tags=music_tags_file(file);fclose(file);}
    }
#ifdef CREAM_ALBUM_RECOVERY
    if(!cover_load_path(cover,cover->path,cancel))cover_legacy_origin(cover,cancel);
#else
    (void)cancel;(void)music_picture_visit(cover->path,cover_rasters,cover);
#endif
}
static void cover_decode(CoverCache *cover)
{
    const atomic_bool cancel=false;cover_decode_cancellable(cover,&cancel);
}
#ifdef __WIIU__
static void *cover_worker(void *context)
{
    (void)context;
    OSThread *self=OSGetCurrentThread();
    OSSetThreadAffinity(self,OS_THREAD_ATTRIB_AFFINITY_CPU0|OS_THREAD_ATTRIB_AFFINITY_CPU2);
    if(OSGetThreadPriority(self)<23)OSSetThreadPriority(self,23);
#ifndef CREAM_ALBUM_RECOVERY
    pthread_mutex_lock(&album_decode_lock);
#endif
    cover_decode_cancellable(&cover_job.output,&cover_job.cancel);
#ifndef CREAM_ALBUM_RECOVERY
    pthread_mutex_unlock(&album_decode_lock);
#endif
    atomic_store_explicit(&cover_job.done,true,memory_order_release);
    return NULL;
}
bool audio_cover_tick(void)
{
    bool changed=false;
    if(cover_job.active && atomic_load_explicit(&cover_job.done,memory_order_acquire)) {
        pthread_join(cover_job.thread,NULL);
        cover_job.active=false;
        CoverCache *target=cover_job.target;
        if(target && target->serial==cover_job.output.serial && !strcmp(target->path,cover_job.output.path)) {
            album_spare=target->planes;target->planes=cover_job.output.planes;
            target->small_w=cover_job.output.small_w;target->small_h=cover_job.output.small_h;
            target->width=cover_job.output.width;target->height=cover_job.output.height;
            target->player_w=cover_job.output.player_w;target->player_h=cover_job.output.player_h;
            target->toast_w=cover_job.output.toast_w;target->toast_h=cover_job.output.toast_h;target->tags=cover_job.output.tags;
            target->loaded=true;target->requested=false;
            if(target==&next_cover){
                if(cover_promote_serial==track_cover.serial&&cover_take_next())changed=true;
            }else changed=true;
        }
    }
    if(!cover_job.active) {
        CoverCache *target=track_cover.requested&&!track_cover.loaded&&(!cover_promote_serial||cover_promote_serial!=track_cover.serial)?&track_cover:
                           next_cover.requested&&!next_cover.loaded?&next_cover:
                           preview_cover.requested&&!preview_cover.loaded?&preview_cover:NULL;
        if(target) {
            cover_job.target=target;
            cover_job.output=(CoverCache){.planes=album_spare,.preview=target->preview,.serial=target->serial};
            snprintf(cover_job.output.path,sizeof(cover_job.output.path),"%s",target->path);
            snprintf(cover_job.output.hint,sizeof(cover_job.output.hint),"%s",target->hint);
            atomic_store(&cover_job.done,false);atomic_store(&cover_job.cancel,false);
            pthread_attr_t attr;
            if(!pthread_attr_init(&attr)) {
                if(!pthread_attr_setstacksize(&attr,512*1024))
                    cover_job.active=pthread_create(&cover_job.thread,&attr,cover_worker,NULL)==0;
                pthread_attr_destroy(&attr);
            }
            /* A transient resource failure during Gallery exit must not
               permanently turn a track's cover into the note placeholder. */
            if(!cover_job.active&&++target->worker_failures>=3){
                target->loaded=true;target->requested=false;
                if(target==&next_cover){if(cover_promote_serial==track_cover.serial&&cover_take_next())changed=true;}
                else changed=true;
            }
        }
    }
    return changed;
}
#else
bool audio_cover_tick(void){return false;}
#endif
static const uint32_t *cover_pixels(CoverCache *cover,bool small,unsigned *width,unsigned *height)
{
#ifdef __WIIU__
    if(!cover->loaded) {
        if(cover->path[0])cover->requested=true;
        else cover->loaded=true;
    }
#else
    cover_decode(cover);
#endif
    unsigned w=small?cover->small_w:cover->width,h=small?cover->small_h:cover->height;
    if(width)*width=w;if(height)*height=h;
    return w && h ? (small?cover->planes->small:cover->planes->big) : NULL;
}
const uint32_t *audio_music_art(bool rest,unsigned *w,unsigned *h){
    if(rest)return cover_pixels(&track_cover,true,w,h);
    (void)cover_pixels(&track_cover,false,NULL,NULL);
    if(w)*w=track_cover.player_w;if(h)*h=track_cover.player_h;
    return track_cover.player_w&&track_cover.player_h?track_cover.planes->player:NULL;
}
const uint32_t *audio_music_art_full(unsigned *w,unsigned *h){return cover_pixels(&track_cover,false,w,h);}
const uint32_t *audio_music_art_toast(unsigned *w,unsigned *h){
    (void)cover_pixels(&track_cover,false,NULL,NULL);
    if(w)*w=track_cover.toast_w;if(h)*h=track_cover.toast_h;
    return track_cover.toast_w&&track_cover.toast_h?track_cover.planes->toast:NULL;
}
const char *audio_music_title(void){(void)cover_pixels(&track_cover,false,NULL,NULL);return track_cover.tags.title[0]?track_cover.tags.title:audio_current();}
const char *audio_music_artist(void){(void)cover_pixels(&track_cover,false,NULL,NULL);return track_cover.tags.artist;}
const uint32_t *audio_preview_art(bool full,unsigned *w,unsigned *h){return cover_pixels(&preview_cover,!full,w,h);}
void audio_update_preview_art(const char *path){cover_set_path(&preview_cover,path);}
void audio_update_preview_art_revision(const char *path,uint64_t bytes,int64_t modified){
#ifdef CREAM_ALBUM_RECOVERY
    if(path&&*path&&strlen(path)<sizeof(gallery_album_hint))snprintf(gallery_album_hint,sizeof(gallery_album_hint),"%s",path);
#endif
    cover_set_identity(&preview_cover,path,bytes,modified);
}
bool audio_music_art_pending(void){return track_cover.path[0]&&!track_cover.loaded;}
bool audio_music_art_available(void){return track_cover.loaded&&track_cover.width&&track_cover.height;}
void audio_music_spectrum(unsigned levels[AUDIO_SPECTRUM_BARS])
{
    for(unsigned i=0;i<AUDIO_SPECTRUM_BARS;++i)
        levels[i]=atomic_load_explicit(&spectrum[i],memory_order_relaxed);
}

/* Conversion to WAV necessarily loses embedded cover tags. Copy the exact
 * supplied JPEG/PNG to a track-qualified .cover next to the imported
 * audio; the normal reader uses the same source visitor on every screen.
 * The source is never altered and an existing user cover is never replaced. */
typedef struct {char dest[880];const atomic_bool *cancel;} AlbumImport;
static bool persist_album_picture(MusicPicture picture,void *context)
{
    AlbumImport *import=context;
    if(atomic_load(import->cancel))return false;
    int w=0,h=0,ch=0;
    if(!stbi_info_from_memory(picture.bytes,(int)picture.size,&w,&h,&ch)||!music_image_dimensions(w,h))return false;
    unsigned char *rgba=stbi_load_from_memory(picture.bytes,(int)picture.size,&w,&h,&ch,4);
    if(!rgba)return false;
    stbi_image_free(rgba);
    if(!music_image_dimensions(w,h)||atomic_load(import->cancel))return false;
    char part[896];
    int n=snprintf(part,sizeof(part),"%s.part",import->dest);
    if(n<0||(size_t)n>=sizeof(part))return false;
    struct stat st;
    if(!stat(import->dest,&st)||errno!=ENOENT)return false;
    int fd=open(part,O_WRONLY|O_CREAT|O_EXCL,0600);
    if(fd<0)return false;
    FILE *out=fdopen(fd,"wb");
    if(!out){close(fd);remove(part);return false;}
    bool copied=fwrite(picture.bytes,1,picture.size,out)==picture.size;
    bool closed=fclose(out)==0;
    if(!closed||!copied||atomic_load(import->cancel)||!stat(import->dest,&st)||errno!=ENOENT||rename(part,import->dest)){
        remove(part);return false;
    }
    return true;
}
static bool preserve_album_cover_unlocked(const char *source,const char *destination,const atomic_bool *cancel)
{
    AlbumImport import={.cancel=cancel};
    int n=snprintf(import.dest,sizeof(import.dest),"%s.cover",destination);
    if(n<0||(size_t)n>=sizeof(import.dest))return false;
    return music_picture_visit(source,persist_album_picture,&import);
}
static bool preserve_album_cover(const char *source,const char *destination,const atomic_bool *cancel)
{
#ifdef __WIIU__
    pthread_mutex_lock(&album_decode_lock);
#endif
    bool ok=preserve_album_cover_unlocked(source,destination,cancel);
#ifdef __WIIU__
    pthread_mutex_unlock(&album_decode_lock);
#endif
    return ok;
}
/* Stage optional art before making the imported track visible. A cancel or
 * collision during the potentially slow image read must not leave behind a
 * track that the picker reports as cancelled. */
static bool commit_track_with_cover(const char *source,const char *part,const char *dest,const atomic_bool *cancel)
{
    if(atomic_load(cancel)){remove(part);return false;}
    const bool has_cover=preserve_album_cover(source,part,cancel);
    char staged[900],final[900];struct stat st;
    snprintf(staged,sizeof(staged),"%s.cover",part);
    snprintf(final,sizeof(final),"%s.cover",dest);
    if(atomic_load(cancel)||!stat(dest,&st)||errno!=ENOENT||
       !stat(final,&st)||errno!=ENOENT||rename(part,dest)){
        remove(part);if(has_cover)remove(staged);return false;
    }
    if(has_cover&&(!stat(final,&st)||errno!=ENOENT||rename(staged,final)))remove(staged);
    return true;
}

static void spectrum_feed(unsigned sum[AUDIO_SPECTRUM_BARS],int pcm)
{
    /* Decimated at 12 kHz; adjacent low-pass envelopes yield eight bands. */
    static const unsigned shift[AUDIO_SPECTRUM_BARS-1]={8,7,6,5,4,3,1};
    int previous=0;
    for(unsigned i=0;i<AUDIO_SPECTRUM_BARS-1;++i){
        band_filter[i]+=(pcm-band_filter[i])/(int)(1u<<shift[i]);
        int v=band_filter[i]-previous;
        sum[i]+=(unsigned)(v<0?-v:v);
        previous=band_filter[i];
    }
    int v=pcm-previous;
    sum[AUDIO_SPECTRUM_BARS-1]+=(unsigned)(v<0?-v:v);
}
static void spectrum_update(const unsigned result[AUDIO_SPECTRUM_BARS],unsigned count)
{
    for(unsigned i=0;i<AUDIO_SPECTRUM_BARS;++i){
        unsigned old=atomic_load_explicit(&spectrum[i],memory_order_relaxed);
        unsigned next=count?result[i]*100u/count/1300u:0;
        if(next>100)next=100;
        if(next<old)next=(next+old*3)/4;
        atomic_store_explicit(&spectrum[i],next,memory_order_relaxed);
    }
}
static char mount_path[192], selected_track[160], choices[32][160];
static size_t choice_count, library_count;
#ifdef __WIIU__
static unsigned library_generation,picker_generation,rules_generation;
#endif
static bool builtin_present,builtin_hidden;
/* Suspend the exact library decoder, stream position, partially-consumed buffers,
 * phase and controls. The live stream outlives either screen; pause position is
 * restored only by an explicit library/source change. Loop and silence belong
 * to the shared player, not either screen. SD-only tracks stay temporary. */
typedef struct {
    bool active,paused,finished,ready,builtin;
    bool silence,repeat;
    char selection[160];
#ifdef CREAM_MUSIC_PREFETCH
    MusicPrefetchSnapshot prefetched;
    MusicReadRetry retry;
    bool restart_pending,buffering,io_wait,played,starved;
#endif
    FILE *file;
    drmp3 *mp3;
    MusicWav wav;
    MusicCycle cycle;
    Uint8 buffer[MUSIC_BUFFER];
    Sint16 samples[2048],left,right;
    size_t cursor,bytes,index,count;
    unsigned phase,rate,timeline_frames,timeline_duration;
    char library_cover[880];
    char name[160],source[880],folder[640],entry[256],owned[440];
    uint64_t source_length;int64_t source_mtime;
} MusicSessionState;
static MusicSessionState library_sessions[2],inactive_sessions[2];
static unsigned music_session;
static bool rest_initialized,shared_playback;
static MusicOrder play_order[2];
static uint32_t play_order_random;
static bool auto_advance_tried;
#define rockola (library_sessions[music_session])
static RockolaRules rockola_rules;
bool audio_rockola_active(void){return rockola.active;}
bool audio_rockola_builtin_active(void){return rockola.active && rockola.builtin;}
static FILE *open_builtin_music(void);
static FILE *open_builtin_music_at(char *source,size_t capacity);
static bool rockola_skip(int direction);
static void music_order_load(void);
static bool select_music(const char *name,bool off,bool persist);
static bool save_music_preference(void);

static void audio_path(char path[440], const char *file)
{
    snprintf(path, 440, "%s" CREAM_CONFIG_DIR "/%s", mount_path, file);
}
static const Uint8 *effect;
/* A dedicated continuous cup-fill voice. No device lock is taken when the
 * gesture changes; the callback owns its cursor and fades. */
static atomic_bool rest_fill_active;
static unsigned rest_fill_cursor,rest_fill_gain;
void audio_rest_fill(bool active){atomic_store_explicit(&rest_fill_active,active,memory_order_relaxed);}
static int rest_fill_sample(bool active)
{
    if(active) {
        if(rest_fill_gain<128)++rest_fill_gain;
    } else if(rest_fill_gain)--rest_fill_gain;
    if(!rest_fill_gain){rest_fill_cursor=0;return 0;}
#ifdef CREAM_REST_HOLD_PCM
    const unsigned frames=(unsigned)(rest_hold_pcm_end-rest_hold_pcm)/2;
    const Uint8 *pcm=rest_hold_pcm;
#else
    const unsigned frames=sizeof(ui_bloom)/2;
    const Uint8 *pcm=ui_bloom;
#endif
    if(rest_fill_cursor>=frames)return 0;
    const unsigned i=rest_fill_cursor++;
    const Sint16 raw=(Sint16)(((Uint16)pcm[i*2]<<8)|pcm[i*2+1]);
    return (int)raw*(int)rest_fill_gain/(128*2);
}
static unsigned effect_length, effect_position, effect_step, effect_gain=256;
static bool alternate[SOUND_CUE_COUNT];
static const struct { const Uint8 *data; unsigned size; } clips[] = {
    {click_0, sizeof(click_0)}, {click_1, sizeof(click_1)}, {click_2, sizeof(click_2)},
    {click_3, sizeof(click_3)}, {click_4, sizeof(click_4)}, {click_5, sizeof(click_5)},
    {click_6, sizeof(click_6)}, {ui_bloom,sizeof(ui_bloom)},
    {ui_settle,sizeof(ui_settle)}, {ui_switch,sizeof(ui_switch)}
};

static const struct { unsigned clip, pitch; } cues[SOUND_CUE_COUNT] = {
    [SOUND_KEY] = {0, 276}, [SOUND_MOVE] = {1, 290}, [SOUND_ACCEPT] = {2, 256},
    [SOUND_BACK] = {8, 256}, [SOUND_START] = {4, 256}, [SOUND_SUCCESS] = {5, 256},
    [SOUND_ERROR] = {6, 234}, [SOUND_OPEN] = {7, 256}, [SOUND_TAB] = {9, 256},
    [SOUND_MARK] = {0, 326}, [SOUND_UNMARK] = {0, 210},
    [SOUND_SEARCH] = {4, 304}, [SOUND_RESULTS] = {5, 300}, [SOUND_PROFILE] = {2, 226},
    [SOUND_DISCONNECT] = {3, 187},
    [SOUND_FAVORITE_ADD] = {7, 325}, [SOUND_FAVORITE_REMOVE] = {8, 220},
    [SOUND_SHIFT_ON] = {9, 305}, [SOUND_SHIFT_OFF] = {9, 204},
    [SOUND_ERASE] = {1, 199}, [SOUND_SPACE] = {0, 232},
    [SOUND_NO_RESULTS] = {8, 184},
};

static Sint16 sample(const Uint8 *bytes)
{
    return (Sint16)(((Uint16)bytes[0] << 8) | bytes[1]);
}

#ifdef __WIIU__
#define CREAM_REMOTE_SLEEP_US(us) OSSleepTicks(OSMicrosecondsToTicks(us))
#endif
#include "sound_bank_runtime.inc"

#ifdef CREAM_MUSIC_PREFETCH
static bool decoder_read_error(void)
{
#ifdef __WIIU__
    /* All music MP3 decoders are opened by drmp3_init_file. Clear the
     * stdio error and decoder EOF latch; retained partial MP3 data stays valid. */
    if(decoder && decoder->onRead==drmp3__on_read_stdio && decoder->pUserData) {
        FILE *file=decoder->pUserData;
        if(ferror(file)) {
            clearerr(file);decoder->atEnd=DRMP3_FALSE;return true;
        }
    }
#endif
    return false;
}
static void decode_music_sample(void)
{
    music_left=music_right=0;music_read_missing=false;
    if(atomic_load(&music_finished))return;
    if(decoder) {
        if(decoded_index>=decoded_count) {
            if(music_retry.rewind) {
                if(!drmp3_seek_to_pcm_frame(decoder,0)){music_read_missing=true;return;}
                music_retry.rewind=false;
            }
            const unsigned channels=decoder->channels;
            if(!channels || channels>2){atomic_store(&music_finished,true);return;}
            decoded_count=(size_t)drmp3_read_pcm_frames_s16(decoder,2048/channels,decoded)*channels;
            decoded_index=0;
            const bool io_error=decoder_read_error();
            if(!decoded_count && io_error){music_read_missing=true;return;}
            if(!decoded_count && music_cycle_repeat(&music_cycle,repeat_track)) {
                if(!drmp3_seek_to_pcm_frame(decoder,0)){music_retry.rewind=true;music_read_missing=true;return;}
                decoded_count=(size_t)drmp3_read_pcm_frames_s16(decoder,2048/channels,decoded)*channels;
                const bool loop_error=decoder_read_error();
                if(!decoded_count){music_retry.rewind=!loop_error;music_read_missing=true;return;}
            }
            if(!decoded_count){atomic_store(&music_finished,true);return;}
        }
        music_left=decoded[decoded_index++];
        music_right=decoder->channels==2?decoded[decoded_index++]:music_left;
        return;
    }
    if(!music)return;
    const unsigned frame=music_wav.channels?music_wav.channels*2:4;
    if(music_cursor+frame>music_bytes) {
        if(music_retry.seek) {
            clearerr(music);
            if(fseek(music,music_retry.offset,SEEK_SET)){music_read_missing=true;return;}
            music_retry.seek=false;
        }
        long at=ftell(music);
        if(at<0){clearerr(music);music_read_missing=true;return;}
        size_t count=sizeof(music_buffer);
        if(music_wav.channels) {
            if(at>=music_wav.end) {
                if(!music_cycle_repeat(&music_cycle,repeat_track)){atomic_store(&music_finished,true);return;}
                clearerr(music);
                if(fseek(music,music_wav.start,SEEK_SET)){
                    music_retry.seek=true;music_retry.offset=music_wav.start;music_read_missing=true;return;
                }
                at=music_wav.start;
            }
            long remaining=at>=music_wav.start?music_wav.end-at:0;
            if(remaining<=0){music_read_missing=true;return;}
            if(count>(size_t)remaining)count=(size_t)remaining;
        }
        size_t bytes=fread(music_buffer,1,count,music);
        bool failed=ferror(music);
        if(!music_wav.channels && !failed && bytes<frame && feof(music)) {
            if(!music_cycle_repeat(&music_cycle,repeat_track)){atomic_store(&music_finished,true);return;}
            clearerr(music);
            if(fseek(music,0,SEEK_SET)){
                music_retry.seek=true;music_retry.offset=0;music_read_missing=true;return;
            }
            at=0;bytes=fread(music_buffer,1,count,music);failed=ferror(music);
        }
        const size_t aligned=bytes-bytes%frame;
        if(failed || aligned!=bytes) {
            clearerr(music);
            music_retry.seek=true;music_retry.offset=at+(long)aligned;
        }
        music_bytes=aligned;music_cursor=0;
        if(music_bytes<frame) {
            /* A WAV before its declared end, a failed read, or a loop that
             * could not supply a whole frame is recoverable, not finished. */
            music_read_missing=true;
            if(!music_retry.seek){music_retry.seek=true;music_retry.offset=at;}
            return;
        }
    }
    const Uint8 *p=music_buffer+music_cursor;
    if(music_wav.channels){
        music_left=(Sint16)wav_le16(p);music_right=music_wav.channels==2?(Sint16)wav_le16(p+2):music_left;
    } else {music_left=sample(p);music_right=sample(p+2);}
    music_cursor+=frame;
}
#else
static void decode_music_sample(void)
{
    music_left = music_right = 0;
#ifdef CREAM_MUSIC_PREFETCH
    if(atomic_load(&music_finished))return;
#else
    if (muted || atomic_load(&music_finished)) return;
#endif
    if (decoder) {
        if (decoded_index >= decoded_count) {
            unsigned channels = decoder->channels;
            decoded_count = (size_t)drmp3_read_pcm_frames_s16(decoder, 2048 / channels, decoded) * channels;
            if (!decoded_count && music_cycle_repeat(&music_cycle,repeat_track) && drmp3_seek_to_pcm_frame(decoder, 0))
                decoded_count = (size_t)drmp3_read_pcm_frames_s16(decoder, 2048 / channels, decoded) * channels;
            if(!decoded_count)atomic_store(&music_finished,true);
            decoded_index = 0;
        }
        if (decoded_index < decoded_count) {
            music_left = decoded[decoded_index++];
            music_right = decoder->channels == 2 ? decoded[decoded_index++] : music_left;
        }
        return;
    }
    if (!music) return;
    const unsigned frame=music_wav.channels?music_wav.channels*2:4;
    if (music_cursor + frame > music_bytes) {
        if(music_wav.channels) {
            long at=ftell(music);
            if(at>=music_wav.end && music_cycle_repeat(&music_cycle,repeat_track) && !fseek(music,music_wav.start,SEEK_SET))at=music_wav.start;
            long remaining=at>=music_wav.start?music_wav.end-at:0;
            size_t count=remaining>0?(size_t)remaining:0;
            if(count>sizeof(music_buffer))count=sizeof(music_buffer);
            music_bytes=fread(music_buffer,1,count,music);
        } else {
            music_bytes=fread(music_buffer,1,sizeof(music_buffer),music);
            if(music_bytes<4 && feof(music) && music_cycle_repeat(&music_cycle,repeat_track) && !fseek(music,0,SEEK_SET))
                music_bytes=fread(music_buffer,1,sizeof(music_buffer),music);
        }
        music_cursor=0;
        if(music_bytes<frame)atomic_store(&music_finished,true);
    }
    if(music_cursor+frame<=music_bytes) {
        const Uint8 *p=music_buffer+music_cursor;
        if(music_wav.channels) {
            music_left=(Sint16)wav_le16(p);
            music_right=music_wav.channels==2?(Sint16)wav_le16(p+2):music_left;
        } else {
            music_left=sample(p);music_right=sample(p+2);
        }
        music_cursor+=frame;
    }
}

#endif

static void read_music(void)
{
    decode_music_sample();
    if(atomic_load(&music_finished) || (!music && !decoder))return;
#ifdef CREAM_MUSIC_PREFETCH
    if(music_read_missing)return;
#endif
    music_cycle_smooth(&music_cycle,music_rate,&music_left,&music_right);
    const unsigned gain=music_cycle_sample(&music_cycle,repeat_track,music_rate);
    music_left=(Sint16)((int)music_left*(int)gain/256);
    music_right=(Sint16)((int)music_right*(int)gain/256);
}

#ifdef CREAM_MUSIC_PREFETCH
/* Fill complete 48-kHz stereo frames in small bounded chunks. Decode and SD
 * access happen behind the source lock, never behind the SDL device lock. */
static bool music_fetch_sample(void)
{
    read_music();
    if(music_read_missing) {
        music_ready=false;
        music_retry_failure(&music_retry,SDL_GetTicks());
        atomic_store(&music_io_wait,true);
        return false;
    }
    if(music_retry.failures){music_retry_success(&music_retry);atomic_store(&music_io_wait,false);}
    music_ready=!atomic_load(&music_finished);
    return music_ready;
}
static bool music_seek_locked(uint32_t position){
    uint32_t single=atomic_load(&music_exact_duration_ms);if(!single||!music_rate)return false;
    unsigned completed=!repeat_track&&music_cycle.system?position/single:0;
    uint32_t in_cycle=position%single;uint64_t frame=(uint64_t)in_cycle*music_rate/1000u;
    /* dr_mp3's cursor is physical PCM including encoder delay; its decoder
       discards the leading delay during read. For a nonzero seek, add delay. */
    bool ok=false;
    if(decoder){uint64_t prior=decoder->currentPCMFrame;
        ok=drmp3_seek_to_pcm_frame(decoder,frame?frame+decoder->delayInPCMFrames:0);
        if(!ok)(void)drmp3_seek_to_pcm_frame(decoder,prior);
    }else if(music){
        unsigned channels=music_wav.channels?music_wav.channels:2;
        uint64_t offset=(uint64_t)(music_wav.channels?music_wav.start:0)+frame*channels*2u;
        if(offset<=LONG_MAX)ok=fseek(music,(long)offset,SEEK_SET)==0;
    }
    if(!ok)return false;
    if(device)SDL_LockAudioDevice(device);
    music_cursor=music_bytes=decoded_index=decoded_count=phase=0;
    music_ready=false;music_left=music_right=0;
    music_cycle.completed=completed;music_cycle.position=frame;
    music_cycle.duration=(uint64_t)single*music_rate/1000u;music_cycle.wrapping=false;music_cycle.seam_left=0;
    atomic_store(&music_finished,false);atomic_store(&music_restart_requested,false);
    music_prefetch_reset(&music_prefetch);music_reset_recovery();
    atomic_store(&music_rendered_frames,(unsigned)((uint64_t)position*48u));
    atomic_store(&music_callback_reset,true);
    if(device)SDL_UnlockAudioDevice(device);
    return true;
}
static unsigned music_fill_locked(void)
{
    unsigned seek=atomic_exchange(&music_seek_request,0);
    if(seek)(void)music_seek_locked(seek-1u);
    if(atomic_exchange(&music_restart_requested,false) && !music_restart()) {
        /* Retry an explicit rewind on the worker, never on the UI/callback. */
        atomic_store(&music_finished,false);music_ready=false;
        decoded_index=decoded_count=music_cursor=music_bytes=0;phase=0;
        if(decoder)music_retry.rewind=true;
        else {music_retry.seek=true;music_retry.offset=music_wav.channels?music_wav.start:0;}
        music_retry_failure(&music_retry,SDL_GetTicks());atomic_store(&music_io_wait,true);
        return 0;
    }
    if(muted || (!music && !decoder) || atomic_load(&music_finished) ||
       !music_retry_due(&music_retry,SDL_GetTicks()))return 0;
    const unsigned pending=music_prefetch_pending(&music_prefetch);
    if(pending>=MUSIC_PREFETCH_TARGET)return 0;
    unsigned limit=MUSIC_PREFETCH_TARGET-pending;
    if(limit>MUSIC_PREFETCH_CHUNK)limit=MUSIC_PREFETCH_CHUNK;
    Sint16 pcm[MUSIC_PREFETCH_CHUNK*2];
    unsigned count=0;
    if(!music_ready && !music_fetch_sample())return 0;
    while(count<limit && !muted && !atomic_load(&music_finished) && music_ready) {
        pcm[count*2]=music_left;pcm[count*2+1]=music_right;++count;
        phase+=music_rate;
        while(phase>=48000){
            phase-=48000;
            if(!music_fetch_sample()){phase%=48000;break;}
        }
    }
    return music_prefetch_push(&music_prefetch,pcm,count);
}
static void *music_prefetch_worker(void *context)
{
    (void)context;
    OSThread *self=OSGetCurrentThread();
    OSSetThreadAffinity(self,OS_THREAD_ATTRIB_AFFINITY_CPU0|OS_THREAD_ATTRIB_AFFINITY_CPU2);
    const int normal=OSGetThreadPriority(self)>16?16:OSGetThreadPriority(self);
    int current=OSGetThreadPriority(self);
    while(!atomic_load(&music_worker_stop)) {
        unsigned n=0;
        const bool urgent=!muted && !atomic_load(&music_finished) &&
            !atomic_load(&video_focus) && !atomic_load(&clip_mode) &&
            music_prefetch_pending(&music_prefetch)<MUSIC_PREFETCH_URGENT;
        const int priority=urgent && normal>11?11:normal;
        if(priority!=current && OSSetThreadPriority(self,priority))current=priority;
        /* Freeze source consumption during multimedia, just like the callback. */
        if(!atomic_load(&video_focus) && !atomic_load(&clip_mode)) {
            pthread_mutex_lock(&music_source_lock);
            n=music_fill_locked();
            pthread_mutex_unlock(&music_source_lock);
        }
        /* Native timer, larger bursts, and a yield to keep other I/O
         * workers responsive. No spin while waiting on a failing card. */
        /* More aggressively reserve PCM ahead of SD contention; a small
         * sleep guarantees lower priority workers can still run. */
        OSSleepTicks(OSMillisecondsToTicks(n?1:urgent?3:12));
    }
    return NULL;
}
#endif
static void save_playback_preferences(void);
static int levels[3] = {100,100,100};
int audio_level(unsigned kind) { return kind<3?levels[kind]:0; }

bool audio_set_level(unsigned kind,int next,bool persist)
{
    if(kind>=3)return false;const int old=levels[kind];
    if (next<0) next=0;
    if (next>100) next=100;
    if (device) SDL_LockAudioDevice(device);
    levels[kind]=next;

    const bool unmuted=kind==0 && next>old && music_silenced;
    if(unmuted)music_silenced=false;
    if (device) SDL_UnlockAudioDevice(device);
    if(unmuted)save_playback_preferences();
    if(!persist)return true;
    if (!mount_path[0]) return false;
    char path[440]; audio_path(path,"levels.cfg");
    FILE *file = fopen(path,"w");
    if (!file) return false;
    bool ok = fprintf(file,"%d %d %d",levels[0],levels[1],levels[2])>0;
    return fclose(file)==0 && ok;
}
bool audio_adjust(unsigned kind,int direction){if(kind>=3)return false;int prior=audio_level(kind),target=prior+10*direction;if(target<0)target=0;if(target>100)target=100;return target==prior||audio_set_level(kind,target,true);}

static Sint16 mixed_sample(int cue,int music_sample)
{
    int value = cue*levels[1]/100 + music_sample*levels[0]/400;
    return (Sint16)(value>32767 ? 32767 : value < -32768 ? -32768 : value);
}

static void mix(void *context, Uint8 *buffer, int bytes)
{
    (void)context;
    SDL_memset(buffer, 0, (size_t)bytes);
    /* The ProcUI release callback may precede our next main-loop iteration,
     * or WHB can block until reacquisition. Never wait on an SDL backend
     * mutex during foreground loss. Preserve both PCM reader positions. */
    if(atomic_load_explicit(&os_audio_suspended,memory_order_acquire))return;
    if(atomic_exchange_explicit(&clear_transients,false,memory_order_acq_rel)){
        effect_length=effect_position=0;rest_fill_gain=rest_fill_cursor=0;
    }
    Sint16 *out=(Sint16 *)buffer;
    const unsigned mode=atomic_load(&clip_mode);
    const bool solo=atomic_load(&video_focus) || mode!=0;
    const bool filling=!solo && atomic_load_explicit(&rest_fill_active,memory_order_relaxed);
    const bool audition=atomic_load(&effect_audition);unsigned consumed=0;
    unsigned band_sum[AUDIO_SPECTRUM_BARS]={0}, band_count=0;
#ifndef CREAM_MUSIC_PREFETCH
    const bool music_playing=!muted && !atomic_load(&music_finished) && (music || decoder);
#endif
    unsigned read=atomic_load_explicit(&clip_read,memory_order_relaxed);
    unsigned ready=atomic_load_explicit(&clip_written,memory_order_acquire);
#ifdef CREAM_MUSIC_PREFETCH
    unsigned music_read=atomic_load_explicit(&music_prefetch.reader,memory_order_relaxed);
    const unsigned music_write=atomic_load_explicit(&music_prefetch.writer,memory_order_acquire);
    const bool music_unpaused=!muted;
    const bool music_expected=!solo && music_unpaused && (music || decoder);
#ifdef __WIIU__
    /* The SDL mixer is a dedicated thread. Promote once, not per sample.
     * A late mixer with a healthy PCM reservoir is distinct from SD starvation. */
    static OSThread *mixer_thread;
    static uint32_t prior_mix_ms;
    static bool prior_music;
    OSThread *self=OSGetCurrentThread();
    if(self!=mixer_thread) {
        mixer_thread=self;
        if(self && OSGetThreadPriority(self)>8)OSSetThreadPriority(self,8);
        prior_music=false;
    }
    const uint32_t mix_ms=SDL_GetTicks();
    const bool timed_music=music_expected && !atomic_load(&music_finished);
    if(atomic_exchange(&music_callback_reset,false))prior_music=false;
    if(timed_music && prior_music && music_callback_late(mix_ms,prior_mix_ms,(unsigned)bytes/4u))
        atomic_fetch_add_explicit(&music_callback_gaps,1,memory_order_relaxed);
    prior_mix_ms=mix_ms;prior_music=timed_music;
#endif
    if(music_expected && atomic_load(&music_buffering)) {
        const unsigned queued=music_write-music_read;
        const bool finished=atomic_load(&music_finished);
        if(music_prefetch_can_resume(queued,music_starved,finished)) {
            if(music_starved){atomic_fetch_add_explicit(&music_recoveries,1,memory_order_relaxed);music_starved=false;}
            atomic_store(&music_buffering,false);
        }
    }
    bool allow_music=music_expected && !atomic_load(&music_buffering);
#endif
    for (int frame = 0; frame < bytes / 4; ++frame) {
#ifndef CREAM_MUSIC_PREFETCH
        if (!solo && !music_ready) {
            read_music();
            music_ready = true;
        }
#endif
        if(!solo){if(audition){if(effect_audition_gain>8u)effect_audition_gain-=8u;else effect_audition_gain=0;}
          else if(effect_audition_gain<65536u)effect_audition_gain+=8u;}
        int cue = 0;
        if (!solo && effect_position < effect_length) {
            cue = sample(effect + (effect_position >> 8) * 2)*(int)effect_gain/256;
            effect_position += effect_step;
        }
        if(!solo)cue+=rest_fill_sample(filling);
        else {rest_fill_cursor=0;rest_fill_gain=0;}
        if(solo) {
            Sint16 left=0,right=0;
            if(mode==3 && read!=ready) {
                unsigned i=(read++&(CLIP_RING_FRAMES-1))*2;
                left=clip_ring[i];right=clip_ring[i+1];
            }
            int l=left*levels[0]/100,r=right*levels[0]/100;
            *out++=(Sint16)(l>32767?32767:l<-32768?-32768:l);
            *out++=(Sint16)(r>32767?32767:r<-32768?-32768:r);
            if(mode==3 && (frame&3)==0){
                spectrum_feed(band_sum,(l+r)/2);
                ++band_count;
            }
            continue;
        }
#ifdef CREAM_MUSIC_PREFETCH
        Sint16 left=0,right=0;
        const bool playing=allow_music && music_read!=music_write && (!audition||effect_audition_gain);
        if(playing) {
            const unsigned i=(music_read++&(MUSIC_PREFETCH_FRAMES-1))*2;
            left=music_prefetch.pcm[i];right=music_prefetch.pcm[i+1];music_played=true;++consumed;
        } else if((!audition||effect_audition_gain)&&allow_music && !atomic_load(&music_finished)) {
            /* Count one episode, not one silent sample. Buffer enough to
             * resume continuously rather than playing isolated fragments. */
            allow_music=false;
            atomic_store(&music_buffering,true);
            if(music_played){atomic_fetch_add_explicit(&music_underruns,1,memory_order_relaxed);music_starved=true;}
        }
        *out++=mixed_sample(cue,playing&&!music_silenced?(int)left*(int)effect_audition_gain/65536:0);
        *out++=mixed_sample(cue,playing&&!music_silenced?(int)right*(int)effect_audition_gain/65536:0);
        if(playing && (frame&3)==0){
            spectrum_feed(band_sum,((int)left+right)*levels[0]/200);
            ++band_count;
        }
#else
        *out++ = mixed_sample(cue,music_playing&&!music_silenced?(int)music_left*(int)effect_audition_gain/65536:0);
        *out++ = mixed_sample(cue,music_playing&&!music_silenced?(int)music_right*(int)effect_audition_gain/65536:0);
        if(!music_playing||(audition&&!effect_audition_gain))continue;++consumed;
        if((frame&3)==0){
            spectrum_feed(band_sum,((int)music_left+music_right)*levels[0]/200);
            ++band_count;
        }
        phase += music_rate;
        while (phase >= 48000) {
            phase -= 48000;
            read_music();
        }
#endif
    }
    if(mode==3)atomic_store_explicit(&clip_read,read,memory_order_release);
#ifdef CREAM_MUSIC_PREFETCH
    if(!solo)atomic_store_explicit(&music_prefetch.reader,music_read,memory_order_release);
#endif
    if(consumed)atomic_fetch_add(&music_rendered_frames,consumed);
    spectrum_update(band_sum,band_count);
}

static bool music_extension(const char *name,bool *wave)
{
    const char *ext=strrchr(name,'.');
    *wave=ext && !strcasecmp(ext,".wav");
    return *wave || (ext && !strcasecmp(ext,".mp3"));
}
/* Built-in IDs are not filesystem paths. Only this compiled table can resolve one. */
#ifndef CREAM_SYSTEM_MUSIC_CONTENT
#define CREAM_SYSTEM_MUSIC_CONTENT "fs:/vol/content/system-music/"
#endif
#include "system_music_edition.h"
static struct { const char *id,*name,*path; bool present,hidden; } system_songs[]={
    {"@system:saucer-lane-01","Morning Pour",CREAM_SYSTEM_MUSIC_CONTENT "saucer-lane-01.mp3",false,false},
    {"@system:saucer-lane-02","Sidewalk Bossa",CREAM_SYSTEM_MUSIC_CONTENT "saucer-lane-02.mp3",false,false},
    {"@system:saucer-lane-03","Warm Milk",CREAM_SYSTEM_MUSIC_CONTENT "saucer-lane-03.mp3",false,false},
    {"@system:saucer-lane-04","Corner Table",CREAM_SYSTEM_MUSIC_CONTENT "saucer-lane-04.mp3",false,false},
    {"@system:saucer-lane-05","Rainy Window",CREAM_SYSTEM_MUSIC_CONTENT "saucer-lane-05.mp3",false,false},
    {"@system:saucer-lane-06","Pastry Case",CREAM_SYSTEM_MUSIC_CONTENT "saucer-lane-06.mp3",false,false},
    {"@system:saucer-lane-07","Latte Art",CREAM_SYSTEM_MUSIC_CONTENT "saucer-lane-07.mp3",false,false},
    {"@system:saucer-lane-08","Last Order",CREAM_SYSTEM_MUSIC_CONTENT "saucer-lane-08.mp3",false,false},
    {"@system:puzzle-loops-01","Tide Clock",CREAM_SYSTEM_MUSIC_CONTENT "puzzle-loops-01.mp3",false,false},
    {"@system:puzzle-loops-02","Quiet Library",CREAM_SYSTEM_MUSIC_CONTENT "puzzle-loops-02.mp3",false,false},
    {"@system:puzzle-loops-03","Bright Tiles",CREAM_SYSTEM_MUSIC_CONTENT "puzzle-loops-03.mp3",false,false},
    {"@system:puzzle-loops-04","Night Lab",CREAM_SYSTEM_MUSIC_CONTENT "puzzle-loops-04.mp3",false,false},
    {"@system:lobby-time","Lobby Time",CREAM_SYSTEM_MUSIC_CONTENT "lobby-time.mp3",false,false},
};
#define SYSTEM_SONG_COUNT (sizeof(system_songs)/sizeof(system_songs[0]))
static int system_song_index(const char *id) {
    if(id)for(size_t i=0;i<SYSTEM_SONG_COUNT;++i)if(!strcmp(id,system_songs[i].id))return (int)i;
    return -1;
}
static size_t system_count(bool include_hidden) {
    size_t n=0;
    for(size_t i=0;i<SYSTEM_SONG_COUNT;++i)n+=system_songs[i].present && (include_hidden || !system_songs[i].hidden);
    return n;
}
static int system_at(size_t index,bool include_hidden) {
    for(size_t i=0;i<SYSTEM_SONG_COUNT;++i)if(system_songs[i].present && (include_hidden || !system_songs[i].hidden)){
        if(!index)return (int)i;
        --index;
    }
    return -1;
}
static void system_marker(size_t i,char path[440]) {
    char name[112];snprintf(name,sizeof(name),"music-%s.disabled",system_songs[i].id+8);audio_path(path,name);
}
static void discover_system_music(void) {
    for(size_t i=0;i<SYSTEM_SONG_COUNT;++i) {
        struct stat st;system_songs[i].present=!stat(system_songs[i].path,&st) && S_ISREG(st.st_mode);
        system_songs[i].hidden=false;
        if(mount_path[0]){
            char path[440];system_marker(i,path);FILE *f=fopen(path,"rb");
            if(f){system_songs[i].hidden=fgetc(f)=='1';fclose(f);}
        }
    }
}
const char *audio_track_label(const char *id){
    int i=system_song_index(id);return !id?"":i>=0?system_songs[i].name:*id?id:CREAM_SYSTEM_DEFAULT_NAME;
}
bool audio_track_bundled(const char *id){return id && (!*id || system_song_index(id)>=0);}
static bool music_new_system(const char *id)
{
    return id && (system_song_index(id)>=0 || (!*id && !strcmp(CREAM_SYSTEM_DEFAULT_NAME,"Morning Pour")));
}
static bool music_same_system(const char *a,const char *b)
{
    if(!a||!b)return false;
    if(!strcmp(a,b))return true;
    /* The public default PCM is the same CC0 Morning Pour as this named MP3.
       Do not queue the same song for another three passes on rotation. */
    return !strcmp(CREAM_SYSTEM_DEFAULT_NAME,"Morning Pour") &&
        ((!*a&&!strcmp(b,"@system:saucer-lane-01")) || (!*b&&!strcmp(a,"@system:saucer-lane-01")));
}
static void scan_tracks(const char *path,bool incoming)
{
    DIR *dir=opendir(path);
    if(!dir)return;
    struct dirent *entry;
    while(choice_count<32 && (entry=readdir(dir))) {
        const char *name=entry->d_name;
        if(incoming) {
            size_t prefix=strspn(name,"0123456789abcdef");
            if((prefix==16 || prefix==64) && name[prefix]=='_')name+=prefix+1;
        }
        size_t len=strlen(name);
        bool wave;
        if(!len || name[0]=='.' || len>=sizeof(choices[0]) ||
           !music_extension(name,&wave) || strpbrk(name,"/\\:\r\n"))continue;
        int n=snprintf(choice_source[choice_count],sizeof(choice_source[0]),"%s/%s",path,entry->d_name);
        struct stat st;
        if(n<0 || (size_t)n>=sizeof(choice_source[0]) ||
           stat(choice_source[choice_count],&st) || !S_ISREG(st.st_mode))continue;
        memcpy(choices[choice_count++],name,len+1);
    }
    closedir(dir);
}
static size_t list_tracks(bool external)
{
    choice_count=0;
    if(!mount_path[0])return 0;
    char path[440];
    if(!external) {
        audio_path(path,"music");scan_tracks(path,false);
    } else {
        snprintf(path,sizeof(path),"%s" CREAM_MEDIA_DIR,mount_path);scan_tracks(path,true);
        snprintf(path,sizeof(path),"%s" CREAM_RECEIVED_DIR,mount_path);scan_tracks(path,true);
        snprintf(path,sizeof(path),"%s/Music",mount_path);scan_tracks(path,false);
        scan_tracks(mount_path,false);
    }
    return choice_count;
}
static bool builtin_available(void){return builtin_present && !builtin_hidden;}
size_t audio_list_tracks(void)
{
    library_count=list_tracks(false)+(builtin_available()?1u:0u)+system_count(false);
#ifdef __WIIU__
    ++library_generation;
#endif
    return library_count;
}
bool audio_has_tracks(void){return library_count!=0 || audio_rockola_active();}
bool audio_music_output_available(void){
#ifdef CREAM_MUSIC_PREFETCH
    return device && music_worker_running;
#else
    return true;
#endif
}
bool audio_music_buffering(void){
#ifdef CREAM_MUSIC_PREFETCH
    return audio_music_output_available() && (music || decoder) && !muted &&
        !atomic_load(&music_finished) && (atomic_load(&music_buffering) || atomic_load(&music_io_wait)) &&
        !atomic_load(&video_focus) && !atomic_load(&clip_mode);
#else
    return false;
#endif
}
bool audio_music_read_waiting(void){
#ifdef CREAM_MUSIC_PREFETCH
    return audio_music_buffering() && atomic_load(&music_io_wait);
#else
    return false;
#endif
}
unsigned audio_music_take_underruns(void){
#ifdef CREAM_MUSIC_PREFETCH
    return atomic_exchange(&music_underruns,0);
#else
    return 0;
#endif
}
unsigned audio_music_take_recoveries(void){
#ifdef CREAM_MUSIC_PREFETCH
    return atomic_exchange(&music_recoveries,0);
#else
    return 0;
#endif
}
unsigned audio_music_take_callback_gaps(void){
#ifdef CREAM_MUSIC_PREFETCH
    return atomic_exchange(&music_callback_gaps,0);
#else
    return 0;
#endif
}
const char *audio_library_id(size_t index)
{
    if(index>=library_count)return NULL;
    if(builtin_available()) {
        if(!index)return "";
        --index;
    }
    const size_t systems=system_count(false);
    if(index<systems)return system_songs[system_at(index,false)].id;
    index-=systems;
    return index<choice_count?choices[index]:NULL;
}
bool audio_library_builtin(size_t index)
{
    const char *id=audio_library_id(index);
    return audio_track_bundled(id);
}
const char *audio_library_name(size_t index)
{
    const char *id=audio_library_id(index);
    return audio_track_label(id);
}
bool audio_library_current(size_t index)
{
    const char *id=audio_library_id(index);
    return id && (music || decoder) &&
        (rockola.active ? rockola.builtin && !strcmp(id,rockola.entry) : !strcmp(id,selected_track));
}
bool audio_library_select(size_t index)
{
    const char *id=audio_library_id(index);
    if(id && rockola.active && audio_library_current(index))
        return !audio_paused_music() || audio_toggle_music();
    return id && audio_set_music(id,false);
}
size_t audio_import_choices(void) { return list_tracks(true); }

static bool music_valid(const char *path,bool wave)
{
    if(wave) {
        FILE *file=fopen(path,"rb");
        if(!file)return false;
        MusicWav info;bool ok=music_wav_open(file,&info);fclose(file);return ok;
    }
    drmp3 *m=calloc(1,sizeof(*m));
    if(!m)return false;
    bool ok=drmp3_init_file(m,path,NULL);
    if(ok) {
        Sint16 sample[2];
        ok=m->channels>=1 && m->channels<=2 && drmp3_read_pcm_frames_s16(m,1,sample)==1;
        drmp3_uninit(m);
    }
    free(m);return ok;
}

bool audio_import(size_t index)
{
    if(index>=choice_count || !mount_path[0])return false;
    const char *name=choices[index],*source=choice_source[index];
    const char *ext=strrchr(name,'.');
    bool wave;
    if(!music_extension(name,&wave) || !music_valid(source,wave))return false;
    char dest[440],part[448],relative[180];
    struct stat st;
    for(unsigned i=1;;++i) {
        if(i>99)return false;
        if(i==1)snprintf(relative,sizeof(relative),"music/%s",name);
        else snprintf(relative,sizeof(relative),"music/%.*s (%u)%s",(int)(ext-name)>145?145:(int)(ext-name),name,i,ext);
        audio_path(dest,relative);
        if(!strcmp(dest,source))return true;
        if(stat(dest,&st)!=0){
            if(errno!=ENOENT)return false;
            char cover[450];snprintf(cover,sizeof(cover),"%s.cover",dest);
            if(!stat(cover,&st))continue;
            if(errno!=ENOENT)return false;
            break;
        }
    }
    snprintf(part,sizeof(part),"%s.part",dest);
    FILE *in=fopen(source,"rb");
    if(!in)return false;
    FILE *out=fopen(part,"wb");
    if(!out){fclose(in);return false;}
    char block[8192];size_t n;bool ok=true;
    while((n=fread(block,1,sizeof(block),in))>0)
        if(fwrite(block,1,n,out)!=n){ok=false;break;}
    ok=ok && !ferror(in);fclose(in);
    if(fclose(out) || !ok){remove(part);return false;}
    const atomic_bool cancel=false;
    return commit_track_with_cover(source,part,dest,&cancel);
}

const char *audio_track(size_t i) { return i < choice_count ? choices[i] : ""; }

/* Folder state is independent of the background playlist. */
enum { MUSIC_PICK_LIMIT=2048 };
typedef struct {char name[256]; MusicPickerKind kind;} MusicPickerEntry;
static MusicPickerEntry *picker_entries;
static char picker_folder[640];
static size_t picker_count;
static struct {
    pthread_t thread;
    bool active;
    atomic_bool cancel,done;
    int result;
    char source[880],name[160],folder[640],entry[256];
    char temporary_output[440],builtin_cover_source[880];
    MusicPickerKind kind;
    bool temporary,builtin,automatic,joined;
    FILE *prepared_file;
    drmp3 *prepared_mp3;
    MusicWav prepared_wav;
    uint32_t prepared_duration;
    Sint16 warm[2048];size_t warm_count;
    uint64_t source_length;int64_t source_mtime;
    bool reused_conversion;
} picker_import;
/* One inactive conversion retained for this process. Only paths created by
   picker_prepare_rockola become owned cache files; user audio is never moved
   or overwritten. Active streams retain their own file ownership. */
static struct {
    char path[440],source[880];
    uint64_t length;int64_t mtime;
} recent_conversion;
enum { ROCKOLA_RECENT_MAX_BYTES=32*1024*1024 };

#ifdef CREAM_PICKER_ASYNC
/* The UI owns the published list. A read-only scan builds a fresh private
 * list and publishes it only on success; cancellation never changes the list. */
static struct {
    pthread_t thread;
    bool active,fallback;
    atomic_bool cancel,done;
    int result,skip_after;
    char requested[640],resolved[640];
    MusicPickerEntry *entries;
    size_t count;
} picker_scan;
#endif

static bool picker_supports(MusicPickerKind kind)
{
    if(!music_picker_converts(kind))return kind==MUSIC_PICK_MP3 || kind==MUSIC_PICK_WAV;
#ifdef CREAM_VIDEO_AUDIO
    return music_convert_supported(kind);
#else
    return false;
#endif
}
const char *audio_picker_supported_formats(void)
{
    static char text[128];
    strcpy(text,"MP3 y WAV PCM");
    const char *labels[]={"Opus","Ogg","AAC","M4A (AAC)","FLAC"};
    for(MusicPickerKind k=MUSIC_PICK_OPUS;k<=MUSIC_PICK_FLAC;++k) {
        if(!picker_supports(k))continue;
        size_t n=strlen(text);
        snprintf(text+n,sizeof(text)-n,", %s",labels[k-MUSIC_PICK_OPUS]);
    }
    return text;
}
static bool music_picker_inbox(void){return !strcmp(picker_folder,CREAM_MEDIA_DIR);}
static bool picker_kind(const char *name,MusicPickerKind *kind)
{
    const char *ext=strrchr(name,'.');
    if(!ext)return false;
    if(!strcasecmp(ext,".mp3"))*kind=MUSIC_PICK_MP3;
    else if(!strcasecmp(ext,".wav"))*kind=MUSIC_PICK_WAV;
    else if(!strcasecmp(ext,".opus"))*kind=MUSIC_PICK_OPUS;
    else if(!strcasecmp(ext,".ogg") || !strcasecmp(ext,".oga"))*kind=MUSIC_PICK_OGG;
    else if(!strcasecmp(ext,".aac"))*kind=MUSIC_PICK_AAC;
    else if(!strcasecmp(ext,".m4a"))*kind=MUSIC_PICK_M4A;
    else if(!strcasecmp(ext,".flac"))*kind=MUSIC_PICK_FLAC;
    else return false;
    return picker_supports(*kind);
}
static bool picker_stat(const char *path,struct stat *data)
{
    int status=lstat(path,data);
    if(status && (errno==ENOSYS || errno==ENOTSUP))status=stat(path,data);
    return status==0;
}
static int picker_order_mode(const void *left,const void *right,bool inbox)
{
    const MusicPickerEntry *a=left,*b=right;
    bool af=a->kind==MUSIC_PICK_FOLDER,bf=b->kind==MUSIC_PICK_FOLDER;
    if(af!=bf)return af?-1:1;
    int order=strcasecmp(music_picker_display_name(a->name,inbox),music_picker_display_name(b->name,inbox));
    return order?order:strcmp(a->name,b->name);
}
static int picker_order_plain(const void *a,const void *b){return picker_order_mode(a,b,false);}
static int picker_order_received(const void *a,const void *b){return picker_order_mode(a,b,true);}

static bool picker_read_directory(const char *relative,MusicPickerEntry *entries,size_t *result,
                                  const atomic_bool *cancel)
{
    if(!mount_path[0] || !entries || !result || (cancel && atomic_load(cancel)))return false;
    char path[860];
    const int n=snprintf(path,sizeof(path),"%s%s",mount_path,relative);
    if(n<=0 || (size_t)n>=sizeof(path))return false;
    DIR *dir=opendir(path);
    if(!dir)return false;
    size_t count=0;
    bool ok=true;
#ifdef CREAM_PICKER_ASYNC
    unsigned visited=0;
#endif
    while(count<MUSIC_PICK_LIMIT) {
        if(cancel && atomic_load(cancel)){ok=false;break;}
        errno=0;
        struct dirent *entry=readdir(dir);
        if(!entry){
#ifdef CREAM_PICKER_ASYNC
            if(errno)ok=false;
#endif
            break;
        }
#ifdef CREAM_PICKER_ASYNC
        /* Yield frequently even when most entries aren't music. Avoid
         * saturating the SD service while the playback ring is replenished. */
        if((++visited&15u)==0)SDL_Delay(2);
#endif
        char child[880];
        const char *name=entry->d_name;
        if(strlen(name)>=sizeof(entries[0].name) || !music_picker_component(name))continue;
        int len=snprintf(child,sizeof(child),"%s%s%s",path,path[n-1]=='/'?"":"/",name);
        struct stat data;
        if(len<0 || (size_t)len>=sizeof(child) || !picker_stat(child,&data))continue;
        MusicPickerKind kind=MUSIC_PICK_FOLDER;
        if(!S_ISDIR(data.st_mode) && (!S_ISREG(data.st_mode) || !picker_kind(name,&kind)))continue;
        snprintf(entries[count].name,sizeof(entries[0].name),"%s",name);
        entries[count++].kind=kind;
    }
    closedir(dir);
    if(!ok || (cancel && atomic_load(cancel)))return false;
    qsort(entries,count,sizeof(*entries),!strcmp(relative,CREAM_MEDIA_DIR)?picker_order_received:picker_order_plain);
    *result=count;
    return !(cancel && atomic_load(cancel));
}

#ifdef CREAM_PICKER_ASYNC
static void *picker_scan_worker(void *context)
{
    (void)context;
#ifdef __WIIU__
    OSThread *self=OSGetCurrentThread();
    OSSetThreadAffinity(self,OS_THREAD_ATTRIB_AFFINITY_CPU0|OS_THREAD_ATTRIB_AFFINITY_CPU2);
    if(OSGetThreadPriority(self)<23)OSSetThreadPriority(self,23);
#endif
    picker_scan.entries=calloc(MUSIC_PICK_LIMIT,sizeof(*picker_scan.entries));
    bool ok=false;
    if(picker_scan.entries) {
        const char *candidates[]={picker_scan.requested,CREAM_RECEIVED_DIR,"/"};
        const unsigned attempts=picker_scan.fallback?3:1;
        for(unsigned i=0;i<attempts && !atomic_load(&picker_scan.cancel);++i) {
            if(picker_read_directory(candidates[i],picker_scan.entries,&picker_scan.count,&picker_scan.cancel)) {
                snprintf(picker_scan.resolved,sizeof(picker_scan.resolved),"%s",candidates[i]);ok=true;break;
            }
        }
    }
    picker_scan.result=atomic_load(&picker_scan.cancel)?-2:ok?1:-1;
    atomic_store_explicit(&picker_scan.done,true,memory_order_release);
    return NULL;
}
static bool picker_scan_start(const char *relative,bool fallback,int skip_after)
{
    if(!mount_path[0] || !relative || !*relative || strlen(relative)>=sizeof(picker_scan.requested) ||
       picker_scan.active || picker_import.active)return false;
    snprintf(picker_scan.requested,sizeof(picker_scan.requested),"%s",relative);
    picker_scan.resolved[0]=0;picker_scan.entries=NULL;picker_scan.count=0;
    picker_scan.fallback=fallback;picker_scan.skip_after=skip_after;
    atomic_store(&picker_scan.cancel,false);atomic_store(&picker_scan.done,false);
    pthread_attr_t attr;
    if(!pthread_attr_init(&attr)) {
        if(!pthread_attr_setstacksize(&attr,512*1024))
            picker_scan.active=pthread_create(&picker_scan.thread,&attr,picker_scan_worker,NULL)==0;
        pthread_attr_destroy(&attr);
    }
    return picker_scan.active;
}
bool audio_picker_scanning(void){return picker_scan.active;}
int audio_picker_scan_tick(void)
{
    if(!picker_scan.active || !atomic_load_explicit(&picker_scan.done,memory_order_acquire))return 0;
    pthread_join(picker_scan.thread,NULL);
    picker_scan.active=false;
    int result=atomic_load(&picker_scan.cancel)?-2:picker_scan.result;
    if(result==1) {
        MusicPickerEntry *old=picker_entries;
        picker_entries=picker_scan.entries;picker_scan.entries=NULL;
        picker_count=picker_scan.count;
        snprintf(picker_folder,sizeof(picker_folder),"%s",picker_scan.resolved);
#ifdef __WIIU__
        ++picker_generation;
#endif
        free(old);
    }
    free(picker_scan.entries);picker_scan.entries=NULL;
    const int skip=picker_scan.skip_after;
    picker_scan.skip_after=0;
    if(result==1 && skip && !rockola_skip(skip))result=-1;
    return result;
}
static bool picker_directory(const char *relative){return picker_scan_start(relative,false,0);}
size_t audio_picker_open(void)
{
    picker_scan_start(CREAM_MEDIA_DIR,true,0);
    return picker_count;
}
#else
bool audio_picker_scanning(void){return false;}
int audio_picker_scan_tick(void){return 0;}
static bool picker_directory(const char *relative)
{
    if(!picker_entries)picker_entries=calloc(MUSIC_PICK_LIMIT,sizeof(*picker_entries));
    size_t count=0;
    if(!picker_read_directory(relative,picker_entries,&count,NULL))return false;
    if(relative!=picker_folder)snprintf(picker_folder,sizeof(picker_folder),"%s",relative);
#ifdef __WIIU__
    ++picker_generation;
#endif
    picker_count=count;return true;
}
size_t audio_picker_open(void)
{
    picker_folder[0]=0;
    picker_count=0;
    if(!picker_directory(CREAM_MEDIA_DIR) && !picker_directory(CREAM_RECEIVED_DIR))
        picker_directory("/");
    return picker_count;
}
#endif
size_t audio_picker_count(void){return picker_count;}
const char *audio_picker_folder(void){return picker_folder;}
bool audio_picker_has_parent(void){return picker_folder[0]=='/' && picker_folder[1];}
bool audio_picker_go_up(void)
{
    char parent[sizeof(picker_folder)];
    snprintf(parent,sizeof(parent),"%s",picker_folder);
    return music_picker_ascend(parent) && picker_directory(parent);
}
const char *audio_picker_name(size_t index)
{
    return index<picker_count?music_picker_display_name(picker_entries[index].name,music_picker_inbox()):"";
}
MusicPickerKind audio_picker_kind(size_t index)
{
    return index<picker_count?picker_entries[index].kind:MUSIC_PICK_FOLDER;
}
bool audio_picker_enter(size_t index)
{
    char target[sizeof(picker_folder)];
    return index<picker_count && picker_entries[index].kind==MUSIC_PICK_FOLDER &&
        music_picker_path(target,sizeof(target),picker_folder,picker_entries[index].name) && picker_directory(target);
}
static bool picker_copy(void)
{
    const MusicPickerKind kind=picker_import.kind;
    const char *source=picker_import.source,*name=picker_import.name;
    const char *ext=strrchr(name,'.');
    const bool convert=music_picker_converts(kind);
    if(!ext || !picker_supports(kind) || (!convert && !music_valid(source,kind==MUSIC_PICK_WAV)))return false;
    const char *output_ext=convert?".wav":ext;
    char relative[180],dest[440],part[450];
    struct stat data;
    bool vacant=false;
    for(unsigned i=1;i<=99;++i){
        int base=(int)(ext-name);
        if(base>142)base=142;
        if(i==1)snprintf(relative,sizeof(relative),"music/%.*s%s",base,name,output_ext);
        else snprintf(relative,sizeof(relative),"music/%.*s (%u)%s",base,name,i,output_ext);
        audio_path(dest,relative);
        if(!strcmp(dest,source))return true; /* already installed */
        if(stat(dest,&data)){
            if(errno!=ENOENT)break;
            /* A remaining explicit sidecar belongs to a previous track, not
             * the newly imported one. Choose a fresh filename instead. */
            char cover[450];snprintf(cover,sizeof(cover),"%s.cover",dest);
            if(!stat(cover,&data))continue;
            vacant=errno==ENOENT;break;
        }
    }
    if(!vacant)return false;
    snprintf(part,sizeof(part),"%s.pick.part",dest);
    FILE *in=fopen(source,"rb");
    if(!in)return false;
    FILE *out=fopen(part,"wb");
    if(!out){fclose(in);return false;}
    bool copied=false;
    if(convert){
#ifdef CREAM_VIDEO_AUDIO
        copied=music_convert_output(in,out,kind,&picker_import.cancel);
#endif
    }else{
        unsigned char block[16384];size_t n;
        copied=true;
        while(!atomic_load(&picker_import.cancel) && (n=fread(block,1,sizeof(block),in))>0)
            if(fwrite(block,1,n,out)!=n){copied=false;break;}
        copied=copied && feof(in) && !ferror(in);
    }
    fclose(in);
    if(fclose(out) || !copied){remove(part);return false;}
    return commit_track_with_cover(source,part,dest,&picker_import.cancel);
}
static bool picker_prepare_rockola(void)
{
    const MusicPickerKind kind=picker_import.kind;
    struct stat data;
    if(!picker_stat(picker_import.source,&data) || !S_ISREG(data.st_mode) ||
       atomic_load(&picker_import.cancel))return false;
    picker_import.source_length=(uint64_t)data.st_size;
    picker_import.source_mtime=(int64_t)data.st_mtime;
    if(!music_picker_converts(kind))return true; /* Open and warm once below on this worker. */
    if(recent_conversion.path[0] && !strcmp(recent_conversion.source,picker_import.source) &&
       recent_conversion.length==picker_import.source_length && recent_conversion.mtime==picker_import.source_mtime &&
       picker_stat(recent_conversion.path,&data) && S_ISREG(data.st_mode)){
        snprintf(picker_import.temporary_output,sizeof(picker_import.temporary_output),"%s",recent_conversion.path);
        picker_import.reused_conversion=true;
        return true;
    }
#ifdef CREAM_VIDEO_AUDIO
    /* Conversion files are exclusively created in our own config directory,
     * not the library. Only the file created by this request is ever deleted. */
    char directory[440];
    audio_path(directory,"rockola");
    if(mkdir(directory,0777) && errno!=EEXIST)return false;
    if(!picker_stat(directory,&data) || !S_ISDIR(data.st_mode))return false;
    FILE *in=fopen(picker_import.source,"rb");
    if(!in)return false;
    FILE *out=NULL;
    char dest[440];
    const unsigned nonce=SDL_GetTicks();
    for(unsigned i=0;i<64;++i) {
        const int n=snprintf(dest,sizeof(dest),"%s/preview-%08x-%02u.wav",directory,nonce,i);
        if(n<0 || (size_t)n>=sizeof(dest))break;
        int fd=open(dest,O_CREAT|O_EXCL|O_WRONLY,0600);
        if(fd<0){if(errno==EEXIST)continue;break;}
        out=fdopen(fd,"wb");
        if(!out){close(fd);remove(dest);}
        break;
    }
    if(!out){fclose(in);return false;}
    #ifdef __WIIU__
    const bool copied=music_convert_preview_output(in,out,kind,&picker_import.cancel);
#else
    const bool copied=music_convert_output(in,out,kind,&picker_import.cancel);
#endif
    fclose(in);
    const bool closed=fclose(out)==0;
    if(!copied || !closed || atomic_load(&picker_import.cancel) || !music_valid(dest,true)) {
        remove(dest);return false;
    }
    snprintf(picker_import.temporary_output,sizeof(picker_import.temporary_output),"%s",dest);
    return true;
#else
    return false;
#endif
}
static bool picker_warm_rockola(void)
{
    const char *path=picker_import.temporary_output[0]?picker_import.temporary_output:picker_import.source;
    const bool wave=picker_import.temporary_output[0] || picker_import.kind==MUSIC_PICK_WAV;
    picker_import.prepared_file=NULL;picker_import.prepared_mp3=NULL;
    picker_import.prepared_wav=(MusicWav){0};picker_import.warm_count=0;picker_import.builtin_cover_source[0]=0;
    if(picker_import.builtin && !picker_import.source[0]){
        picker_import.prepared_file=open_builtin_music_at(picker_import.builtin_cover_source,sizeof(picker_import.builtin_cover_source));
        return picker_import.prepared_file!=NULL;
    }
    if(wave){
        FILE *f=fopen(path,"rb");if(!f)return false;
        if(!music_wav_open(f,&picker_import.prepared_wav)){fclose(f);return false;}
        picker_import.prepared_file=f;
        return true;
    }
    drmp3 *d=calloc(1,sizeof(*d));
    if(!d || !drmp3_init_file(d,path,NULL)){free(d);return false;}
    if(d->channels<1 || d->channels>2){drmp3_uninit(d);free(d);return false;}
    picker_import.warm_count=(size_t)drmp3_read_pcm_frames_s16(d,2048/d->channels,picker_import.warm)*d->channels;
    if(!picker_import.warm_count){drmp3_uninit(d);free(d);return false;}
    picker_import.prepared_mp3=d;
    return true;
}
static void *picker_import_worker(void *context)
{
    (void)context;
#ifdef __WIIU__
    OSThread *self=OSGetCurrentThread();
    OSSetThreadAffinity(self,OS_THREAD_ATTRIB_AFFINITY_CPU0|OS_THREAD_ATTRIB_AFFINITY_CPU2);
    /* Still below the PCM producer's urgent priority. A user-selected track
       needn't wait behind background image work on the UI core. */
    if(OSGetThreadPriority(self)<19)OSSetThreadPriority(self,19);
#endif
    picker_import.reused_conversion=false;picker_import.source_length=0;picker_import.source_mtime=0;
    bool ok=picker_import.builtin?(picker_import.source[0] || builtin_present):picker_import.temporary?picker_prepare_rockola():picker_copy();
    if(ok && picker_import.temporary && !atomic_load(&picker_import.cancel))ok=picker_warm_rockola();
    picker_import.prepared_duration=ok&&picker_import.temporary?
        music_exact_ms(picker_import.prepared_file,picker_import.prepared_mp3,picker_import.prepared_wav,
            picker_import.prepared_mp3?picker_import.prepared_mp3->sampleRate:picker_import.prepared_wav.rate?picker_import.prepared_wav.rate:24000):0;
    picker_import.result=ok?1:atomic_load(&picker_import.cancel)?-2:-1;
    atomic_store(&picker_import.done,true);
    return NULL;
}
static bool picker_start(size_t index,bool temporary)
{
    if(index>=picker_count || picker_import.active || audio_picker_scanning() || audio_picker_kind(index)==MUSIC_PICK_FOLDER)return false;
    const char *name=audio_picker_name(index);
    if(!music_picker_component(name) || strlen(name)>=sizeof(picker_import.name))return false;
    char child[680];
    if(!music_picker_path(child,sizeof(child),picker_folder,picker_entries[index].name))return false;
    int n=snprintf(picker_import.source,sizeof(picker_import.source),"%s%s",mount_path,child);
    if(n<0 || (size_t)n>=sizeof(picker_import.source))return false;
    snprintf(picker_import.name,sizeof(picker_import.name),"%s",name);
    picker_import.kind=audio_picker_kind(index);
    picker_import.temporary=temporary;picker_import.automatic=false;picker_import.joined=false;
    picker_import.builtin=false;
    picker_import.temporary_output[0]=0;
    snprintf(picker_import.folder,sizeof(picker_import.folder),"%s",picker_folder);
    snprintf(picker_import.entry,sizeof(picker_import.entry),"%s",picker_entries[index].name);
    atomic_store(&picker_import.cancel,false);
    atomic_store(&picker_import.done,false);
    picker_import.active=pthread_create(&picker_import.thread,NULL,picker_import_worker,NULL)==0;
#ifdef __WIIU__
    if(picker_import.active&&temporary)cover_request_next(picker_import.source);
#endif
    return picker_import.active;
}
bool audio_picker_start_import(size_t index){return picker_start(index,false);}
static size_t rockola_systems(void){return (builtin_present?1u:0u)+system_count(true);}
size_t audio_rockola_count(void){return picker_count+rockola_systems();}
bool audio_rockola_is_builtin(size_t index){return index<rockola_systems();}
static int rockola_song(size_t index){return builtin_present && !index?-1:system_at(index-(builtin_present?1u:0u),true);}
static size_t rockola_picker_index(size_t index){return index-rockola_systems();}
const char *audio_rockola_name(size_t index){
    if(audio_rockola_is_builtin(index)){int i=rockola_song(index);return i<0?CREAM_SYSTEM_DEFAULT_NAME:system_songs[i].name;}
    return audio_picker_name(rockola_picker_index(index));
}
MusicPickerKind audio_rockola_kind(size_t index){
    return audio_rockola_is_builtin(index)?(rockola_song(index)<0?MUSIC_PICK_WAV:MUSIC_PICK_MP3):audio_picker_kind(rockola_picker_index(index));
}
bool audio_rockola_enter(size_t index){
    return !audio_rockola_is_builtin(index) && index<audio_rockola_count() && audio_picker_enter(rockola_picker_index(index));
}
static bool rockola_entry_id(size_t index,char id[ROCKOLA_ID_MAX])
{
    if(index>=audio_rockola_count())return false;
    if(audio_rockola_is_builtin(index)){
        int i=rockola_song(index);snprintf(id,ROCKOLA_ID_MAX,"%s",i<0?ROCKOLA_BUILTIN_ID:system_songs[i].id);return true;
    }
    index=rockola_picker_index(index);
    return picker_entries[index].kind!=MUSIC_PICK_FOLDER &&
        music_picker_path(id,ROCKOLA_ID_MAX,picker_folder,picker_entries[index].name) && rockola_id_valid(id);
}
static bool rockola_current_id(char id[ROCKOLA_ID_MAX])
{
    if(!rockola.active)return false;
    if(rockola.builtin){snprintf(id,ROCKOLA_ID_MAX,"%s",rockola.entry[0]?rockola.entry:ROCKOLA_BUILTIN_ID);return true;}
    return music_picker_path(id,ROCKOLA_ID_MAX,rockola.folder,rockola.entry);
}
bool audio_rockola_current(size_t index){
    if(!music&&!decoder)return false;char wanted[ROCKOLA_ID_MAX],current[ROCKOLA_ID_MAX];
    if(!rockola_entry_id(index,wanted))return false;
    if(rockola_current_id(current))return !strcmp(current,wanted);
    /* The regular library can be playing a system song while Rockola opens. */
    if(audio_rockola_is_builtin(index))return !strcmp(wanted,selected_track[0]?selected_track:ROCKOLA_BUILTIN_ID);
    return false;
}
unsigned audio_rockola_flags(size_t index)
{
    char id[ROCKOLA_ID_MAX];
    return rockola_entry_id(index,id)?rockola_rule_flags(&rockola_rules,id):0;
}
bool audio_rockola_toggle_rule(size_t index,unsigned flag)
{
    char id[ROCKOLA_ID_MAX],path[440];
    if(!mount_path[0] || picker_import.active || audio_picker_scanning() || !rockola_entry_id(index,id))return false;
    audio_path(path,"rockola-rules.cfg");
    if(!rockola_rules_toggle(&rockola_rules,path,id,flag))return false;
#ifdef __WIIU__
    ++rules_generation;
#endif
    char current[ROCKOLA_ID_MAX];
    if(flag==AUDIO_ROCKOLA_EXCLUDED && (rockola_rule_flags(&rockola_rules,id)&flag) &&
       rockola_current_id(current) && !strcmp(id,current)){audio_rockola_stop();save_music_preference();}
    return true;
}
static bool rockola_start_builtin(size_t index)
{
    if(!audio_rockola_is_builtin(index) || picker_import.active || audio_picker_scanning())return false;
    int song=rockola_song(index);
    snprintf(picker_import.source,sizeof(picker_import.source),"%s",song<0?"":system_songs[song].path);
    snprintf(picker_import.name,sizeof(picker_import.name),"%s",audio_rockola_name(index));
    snprintf(picker_import.folder,sizeof(picker_import.folder),"%s",picker_folder);
    snprintf(picker_import.entry,sizeof(picker_import.entry),"%s",song<0?"":system_songs[song].id);
    picker_import.kind=song<0?MUSIC_PICK_WAV:MUSIC_PICK_MP3;
    picker_import.temporary=true;picker_import.builtin=true;picker_import.automatic=false;picker_import.joined=false;
    picker_import.temporary_output[0]=0;
    atomic_store(&picker_import.cancel,false);atomic_store(&picker_import.done,false);
    picker_import.active=pthread_create(&picker_import.thread,NULL,picker_import_worker,NULL)==0;
#ifdef __WIIU__
    if(picker_import.active&&picker_import.source[0])cover_request_next(picker_import.source);
#endif
    return picker_import.active;
}
bool audio_rockola_select(size_t index){
    if(!audio_music_output_available())return false;
    if(index>=audio_rockola_count() || (audio_rockola_flags(index)&AUDIO_ROCKOLA_EXCLUDED))return false;
    return audio_rockola_is_builtin(index)?rockola_start_builtin(index):picker_start(rockola_picker_index(index),true);
}
bool audio_rockola_start(size_t index){return audio_rockola_select(index);}
bool audio_picker_busy(void){return picker_import.active || audio_picker_scanning();}
bool audio_picker_rockola_automatic(void){return picker_import.active && picker_import.temporary && picker_import.automatic;}
bool audio_picker_rockola_pending(void)
{
    if(picker_import.active && picker_import.temporary)return true;
#ifdef CREAM_PICKER_ASYNC
    return picker_scan.active && picker_scan.skip_after;
#else
    return false;
#endif
}
void audio_picker_cancel(void){
    if(picker_import.active)atomic_store(&picker_import.cancel,true);
#ifdef CREAM_PICKER_ASYNC
    if(picker_scan.active)atomic_store(&picker_scan.cancel,true);
#endif
}
static void close_track(FILE *file,drmp3 *mp3)
{
    if(file)fclose(file);
    if(mp3){drmp3_uninit(mp3);free(mp3);}
}
static void capture_session(MusicSessionState *saved)
{
    saved->silence=music_silenced;saved->repeat=repeat_track;
    snprintf(saved->selection,sizeof(saved->selection),"%s",selected_track);
    saved->file=music;saved->mp3=decoder;saved->wav=music_wav;saved->cycle=music_cycle;
    memcpy(saved->buffer,music_buffer,sizeof(music_buffer));
    memcpy(saved->samples,decoded,sizeof(decoded));
    saved->cursor=music_cursor;saved->bytes=music_bytes;
    saved->index=decoded_index;saved->count=decoded_count;
    saved->phase=phase;saved->rate=music_rate;
    saved->timeline_frames=atomic_load(&music_rendered_frames);saved->timeline_duration=atomic_load(&music_exact_duration_ms);
    saved->left=music_left;saved->right=music_right;
    saved->paused=muted;saved->finished=atomic_load(&music_finished);
    saved->ready=music_ready;
#ifdef CREAM_MUSIC_PREFETCH
    music_prefetch_snapshot(&music_prefetch,&saved->prefetched);
    saved->restart_pending=atomic_load(&music_restart_requested);
    saved->retry=music_retry;saved->buffering=atomic_load(&music_buffering);
    saved->io_wait=atomic_load(&music_io_wait);saved->played=music_played;saved->starved=music_starved;
#endif
    snprintf(saved->library_cover,sizeof(saved->library_cover),"%s",track_cover.path);
}
static void rockola_save_library(void){capture_session(&rockola);}
static void restore_session(const MusicSessionState *saved)
{
    music=saved->file;decoder=saved->mp3;music_wav=saved->wav;music_cycle=saved->cycle;
    memcpy(music_buffer,saved->buffer,sizeof(music_buffer));
    memcpy(decoded,saved->samples,sizeof(decoded));
    music_cursor=saved->cursor;music_bytes=saved->bytes;
    decoded_index=saved->index;decoded_count=saved->count;
    phase=saved->phase;music_rate=saved->rate;
    atomic_store(&music_rendered_frames,saved->timeline_frames);atomic_store(&music_exact_duration_ms,saved->timeline_duration);
    atomic_store(&music_seek_request,0);atomic_fetch_add(&music_revision_counter,1);
    music_left=saved->left;music_right=saved->right;
    muted=saved->paused;atomic_store(&music_finished,saved->finished);
    music_ready=saved->ready;
#ifdef CREAM_MUSIC_PREFETCH
    music_prefetch_restore(&music_prefetch,&saved->prefetched);
    atomic_store(&music_restart_requested,saved->restart_pending);
    music_retry=saved->retry;music_read_missing=false;music_played=saved->played;music_starved=saved->starved;
    atomic_store(&music_buffering,saved->buffering);atomic_store(&music_io_wait,saved->io_wait);
#endif
}
static void discard_rest_session(void)
{
    if(!rest_initialized)return;
    MusicSessionState *saved=&inactive_sessions[1],*library=&library_sessions[1];
    close_track(saved->file,saved->mp3);
    if(library->active)close_track(library->file,library->mp3);
    if(library->owned[0])remove(library->owned);
    saved->file=NULL;saved->mp3=NULL;
    library->active=false;library->file=NULL;library->mp3=NULL;library->owned[0]=0;
    rest_initialized=false;
}
bool audio_shared_playback(void){return shared_playback;}
void audio_toggle_shared_playback(void)
{
    if(music_session)return; /* Only offered on the menu Sound page. */
    if(!shared_playback)discard_rest_session();
    shared_playback=!shared_playback;
    save_playback_preferences();
}
void audio_rest_mode(bool entering)
{
    if(shared_playback || music_session==(unsigned)entering)return;
    /* A pending temporary preparation belongs to the old screen, not the
       newly resumed decoder. Never install it into the wrong session. */
    if(picker_import.active && picker_import.temporary)audio_picker_cancel();
#ifdef CREAM_PICKER_ASYNC
    if(picker_scan.active && picker_scan.skip_after)atomic_store(&picker_scan.cancel,true);
#endif
#ifdef CREAM_MUSIC_PREFETCH
    pthread_mutex_lock(&music_source_lock);
#endif
    if(device)SDL_LockAudioDevice(device);
    MusicSessionState *old=&inactive_sessions[music_session];
    capture_session(old);
    music_session=entering?1:0;
    auto_advance_tried=false;
    MusicSessionState *next=&inactive_sessions[music_session];
    const bool initial=entering&&!rest_initialized;
    if(initial){
        /* Empty live stream so select_music cannot close the saved menu source. */
        music=NULL;decoder=NULL;music_wav=(MusicWav){0};music_cycle=(MusicCycle){0};
        muted=true;music_ready=false;atomic_store(&music_finished,true);music_timeline_new(0);
        music_cursor=music_bytes=decoded_index=decoded_count=phase=0;
#ifdef CREAM_MUSIC_PREFETCH
        music_prefetch_reset(&music_prefetch);music_reset_recovery();atomic_store(&music_restart_requested,false);
#endif
    }else{
        restore_session(next);next->file=NULL;next->mp3=NULL;
        music_silenced=next->silence;repeat_track=next->repeat;
        snprintf(selected_track,sizeof(selected_track),"%s",next->selection);
    }
    if(device)SDL_UnlockAudioDevice(device);
#ifdef CREAM_MUSIC_PREFETCH
    pthread_mutex_unlock(&music_source_lock);
#endif
    if(initial){
        rest_initialized=true;
        /* First use inherits the selection but not the live decoder. Subsequent
           transitions only swap retained decoder and prefetched samples. */
        select_music(old->selection,!old->file&&!old->mp3,false);
        if(device)SDL_LockAudioDevice(device);
        muted=old->paused;
        if(device)SDL_UnlockAudioDevice(device);
    }else cover_select_track(next->library_cover);
}
static int rockola_play_prepared(void)
{
    const char *path=picker_import.temporary_output[0]?picker_import.temporary_output:picker_import.source;
    FILE *next_file=picker_import.prepared_file;
    drmp3 *next_mp3=picker_import.prepared_mp3;
    MusicWav next_wav=picker_import.prepared_wav;
    if(!next_file && !next_mp3)return -1;
#ifdef CREAM_MUSIC_PREFETCH
    if(pthread_mutex_trylock(&music_source_lock)!=0)return 0;
#endif
    uint32_t exact=picker_import.prepared_duration;
    picker_import.prepared_file=NULL;picker_import.prepared_mp3=NULL;
    FILE *old_file=NULL;
    drmp3 *old_mp3=NULL;
    char old_owned[440]={0},old_source[880]={0};
    uint64_t old_length=0;int64_t old_mtime=0;
    if(device)SDL_LockAudioDevice(device);
    if(!rockola.active)rockola_save_library();
    else {
        old_file=music;old_mp3=decoder;
        snprintf(old_owned,sizeof(old_owned),"%s",rockola.owned);
        snprintf(old_source,sizeof(old_source),"%s",rockola.source);
        old_length=rockola.source_length;old_mtime=rockola.source_mtime;
    }
    music=next_file;decoder=next_mp3;music_wav=next_wav;
    music_cycle=(MusicCycle){.system=picker_import.builtin && music_new_system(picker_import.entry)};
    auto_advance_tried=false;
    music_rate=next_mp3?next_mp3->sampleRate:next_wav.rate?next_wav.rate:24000;
    music_timeline_new(exact);
    music_cursor=music_bytes=decoded_index=phase=0;
    decoded_count=picker_import.warm_count;
    if(decoded_count)memcpy(decoded,picker_import.warm,decoded_count*sizeof(*decoded));
    music_left=music_right=0;music_ready=false;muted=false;
    atomic_store(&music_finished,false);
#ifdef CREAM_MUSIC_PREFETCH
    music_prefetch_reset(&music_prefetch);music_reset_recovery();
    atomic_store(&music_restart_requested,false);
#endif
    rockola.active=true;rockola.builtin=picker_import.builtin;
    snprintf(rockola.name,sizeof(rockola.name),"%s",picker_import.name);
    snprintf(rockola.source,sizeof(rockola.source),"%s",picker_import.source);
    snprintf(rockola.folder,sizeof(rockola.folder),"%s",picker_import.folder);
    snprintf(rockola.entry,sizeof(rockola.entry),"%s",picker_import.entry);
    snprintf(rockola.owned,sizeof(rockola.owned),"%s",picker_import.temporary_output);
    rockola.source_length=picker_import.source_length;rockola.source_mtime=picker_import.source_mtime;
    if(device)SDL_UnlockAudioDevice(device);
#ifdef CREAM_MUSIC_PREFETCH
    pthread_mutex_unlock(&music_source_lock);
#endif
    close_track(old_file,old_mp3);
    if(picker_import.reused_conversion)recent_conversion.path[0]=0; /* transferred ownership */
    if(old_owned[0]){
        struct stat st;
        if(old_length && !stat(old_owned,&st) && st.st_size>0 && st.st_size<ROCKOLA_RECENT_MAX_BYTES){
            if(recent_conversion.path[0])remove(recent_conversion.path);
            snprintf(recent_conversion.path,sizeof(recent_conversion.path),"%s",old_owned);
            snprintf(recent_conversion.source,sizeof(recent_conversion.source),"%s",old_source);
            recent_conversion.length=old_length;recent_conversion.mtime=old_mtime;
        }else remove(old_owned);
    }
#ifdef __WIIU__
    cover_accept_prepared=true;
#endif
    cover_select_track(picker_import.source[0]?picker_import.source:picker_import.builtin_cover_source[0]?picker_import.builtin_cover_source:*path?path:NULL);
    /* Persist a bundled song exactly as if it had been selected in Sonido.
     * A raw SD track has no library ID and never replaces the library preference. */
    if(rockola.builtin && !music_session)save_music_preference();
    return 1;
}
void audio_rockola_stop(void)
{
    if(picker_import.active && picker_import.temporary)audio_picker_cancel();
#ifdef CREAM_PICKER_ASYNC
    if(picker_scan.active && picker_scan.skip_after)atomic_store(&picker_scan.cancel,true);
#endif
    if(!rockola.active)return;
#ifdef CREAM_MUSIC_PREFETCH
    pthread_mutex_lock(&music_source_lock);
#endif
    if(device)SDL_LockAudioDevice(device);
    FILE *old_file=music;
    drmp3 *old_mp3=decoder;
    music=rockola.file;decoder=rockola.mp3;music_wav=rockola.wav;music_cycle=rockola.cycle;
    memcpy(music_buffer,rockola.buffer,sizeof(music_buffer));
    memcpy(decoded,rockola.samples,sizeof(decoded));
    music_cursor=rockola.cursor;music_bytes=rockola.bytes;
    decoded_index=rockola.index;decoded_count=rockola.count;
    phase=rockola.phase;music_rate=rockola.rate;
    atomic_store(&music_rendered_frames,rockola.timeline_frames);atomic_store(&music_exact_duration_ms,rockola.timeline_duration);
    atomic_store(&music_seek_request,0);atomic_fetch_add(&music_revision_counter,1);
    music_left=rockola.left;music_right=rockola.right;
    muted=rockola.paused;atomic_store(&music_finished,rockola.finished);
    music_ready=rockola.ready;auto_advance_tried=false; /* Keep the current loop, silence and order choices. */
#ifdef CREAM_MUSIC_PREFETCH
    music_prefetch_restore(&music_prefetch,&rockola.prefetched);
    atomic_store(&music_restart_requested,rockola.restart_pending);
    music_retry=rockola.retry;music_read_missing=false;music_played=rockola.played;music_starved=rockola.starved;
    atomic_store(&music_buffering,rockola.buffering);atomic_store(&music_io_wait,rockola.io_wait);
#endif
    rockola.active=false;rockola.file=NULL;rockola.mp3=NULL;
    if(device)SDL_UnlockAudioDevice(device);
#ifdef CREAM_MUSIC_PREFETCH
    pthread_mutex_unlock(&music_source_lock);
#endif
    close_track(old_file,old_mp3);
    if(rockola.owned[0])remove(rockola.owned);
    rockola.owned[0]=0;
    cover_select_track(rockola.library_cover);
}
/* direction==2 identifies an automatic advance through an asynchronous
 * folder scan. An order change to manual while scanning cancels that advance. */
static size_t rockola_candidates(int direction,uint16_t *candidates){
    const bool automatic=direction==2;
    const MusicOrder order=audio_music_order();
    const size_t count=audio_rockola_count(),offset=rockola_systems();
    if(!count)return 0;
    size_t current=count;
    if(rockola.builtin)for(size_t i=0;i<offset;++i){
        int song=rockola_song(i);if(!strcmp(song<0?"":system_songs[song].id,rockola.entry)){current=i;break;}
    }
    if(!rockola.builtin)for(size_t i=0;i<picker_count;++i)
        if(!strcmp(picker_entries[i].name,rockola.entry)){current=i+offset;break;}
    size_t eligible=0;
    for(size_t step=0;step<count;++step) {
        const size_t next=current==count?(direction<0?count-1-step:step):
            (current+(direction<0?count-1-step:1+step))%count;
        if(audio_rockola_kind(next)==MUSIC_PICK_FOLDER ||
           (audio_rockola_flags(next)&AUDIO_ROCKOLA_EXCLUDED))continue;
        if(automatic){
            if(next==current || (next<offset)!=rockola.builtin)continue;
            if(rockola.builtin){
                int song=rockola_song(next);
                if(music_same_system(rockola.entry,song<0?"":system_songs[song].id))continue;
            }
        }
        candidates[eligible++]=(uint16_t)next;
    }
    if(automatic && order==MUSIC_ORDER_SHUFFLE)music_order_shuffle(candidates,eligible,&play_order_random);
    return eligible;
}
static bool rockola_skip(int direction)
{
    if(!rockola.active || audio_picker_busy() || !direction)return false;
    const bool automatic=direction==2;
    const MusicOrder order=audio_music_order();
    if(automatic && !music_order_auto(order,repeat_track))return false;
    /* The playing folder belongs to the running song, not the browsing view. */
    if((!automatic || !rockola.builtin) && rockola.folder[0] && strcmp(picker_folder,rockola.folder)) {
#ifdef CREAM_PICKER_ASYNC
        return picker_scan_start(rockola.folder,false,direction);
#else
        if(!picker_directory(rockola.folder))return false;
#endif
    }
    uint16_t candidates[MUSIC_PICK_LIMIT+SYSTEM_SONG_COUNT+1];
    const size_t eligible=rockola_candidates(direction,candidates);
    for(size_t i=0;i<eligible;++i)if(audio_rockola_select(candidates[i])){picker_import.automatic=automatic;return true;}
    return false;
}
int audio_picker_tick(void)
{
    if(!picker_import.active || !atomic_load(&picker_import.done))return 0;
    if(!picker_import.joined){pthread_join(picker_import.thread,NULL);picker_import.joined=true;}
    if(picker_import.temporary) {
        if(atomic_load(&picker_import.cancel) || (picker_import.automatic && !music_order_auto(audio_music_order(),repeat_track)))picker_import.result=-2;
        if(picker_import.result==1){
            int published=rockola_play_prepared();
            if(!published)return 0; /* source worker will release its bounded chunk */
            if(published<0)picker_import.result=-1;
        }
        picker_import.active=false;
        close_track(picker_import.prepared_file,picker_import.prepared_mp3);
        picker_import.prepared_file=NULL;picker_import.prepared_mp3=NULL;
        if(picker_import.result!=1 && picker_import.temporary_output[0] && !picker_import.reused_conversion)
            remove(picker_import.temporary_output);
        if(picker_import.result==-1 && picker_import.reused_conversion && recent_conversion.path[0]){
            remove(recent_conversion.path);recent_conversion.path[0]=0;
        }
        picker_import.temporary_output[0]=0;
#ifdef __WIIU__
        if(picker_import.result!=1&&!strcmp(next_cover.path,picker_import.source))cover_cancel_next();
#endif
    } else {picker_import.active=false;if(picker_import.result==1)audio_list_tracks();}
    return picker_import.result;
}

const char *audio_current(void)
{
    return !music && !decoder ? "" : rockola.active ? rockola.name : audio_track_label(selected_track);
}

static FILE *open_builtin_music_at(char *source,size_t capacity)
{
    const char *bundled="fs:/vol/content/background.pcm";
    char path[440];
    FILE *file=fopen(bundled,"rb");
    const char *used=bundled;
    if(!file && mount_path[0]) {
        audio_path(path,"background.pcm");
        file=fopen(path,"rb");used=path;
    }
    if(source&&capacity)snprintf(source,capacity,"%s",file?used:"");
    return file;
}
static FILE *open_builtin_music(void){return open_builtin_music_at(NULL,0);}

static bool library_path(const char *name,char path[440])
{
    bool wave;
    if(!mount_path[0] || !name || !*name || name[0]=='.' || strpbrk(name,"/\\:\r\n") ||
       strlen(name)>=sizeof(selected_track) || !music_extension(name,&wave))return false;
    char rel[190];
    snprintf(rel,sizeof(rel),"music/%s",name);
    audio_path(path,rel);
    return true;
}

static bool save_music_preference(void)
{
    if(music_session)return true; /* Independent Rest never overwrites menu preference. */
    if(!mount_path[0])return false;
    const char *id=selected_track;
    if(rockola.active){
        if(!rockola.builtin)return true;
        const int song=system_song_index(rockola.entry);
        if(song>=0){
            if(!system_songs[song].present || system_songs[song].hidden)return true;
        }else if(!builtin_available())return true;
        id=rockola.entry;
    }
    char path[440];audio_path(path,"music.cfg");
    FILE *prefs=fopen(path,"w");
    if(!prefs)return false;
    bool written=(!music && !decoder)?
        fputs("!\n",prefs)>=0:fprintf(prefs,"%s%s\n",muted?"-:":"",id)>=0;
    return fclose(prefs)==0 && written;
}

static bool select_music(const char *name, bool off, bool persist)
{
    char path[440]={0};
    drmp3 *next = NULL;
    FILE *built_in = NULL;
    MusicWav next_wav={0};
    if (!off && name && *name) {
        int song=system_song_index(name);bool wave=false;
        if(song>=0) {
            if(!system_songs[song].present || system_songs[song].hidden)return false;
            snprintf(path,sizeof(path),"%s",system_songs[song].path);
        } else if (!library_path(name,path) || !music_extension(name,&wave))return false;
        if(wave) {
            built_in=fopen(path,"rb");
            if(!built_in)return false;
            if(!music_wav_open(built_in,&next_wav)){fclose(built_in);return false;}
        } else {
            next=calloc(1,sizeof(*next));
            if(!next || !drmp3_init_file(next,path,NULL)){free(next);return false;}
        }
    } else if (!off) {
        if(!builtin_available())return false;
        built_in=open_builtin_music_at(path,sizeof(path));
        if(!built_in)return false;
    }
#ifdef CREAM_MUSIC_PREFETCH
    pthread_mutex_lock(&music_source_lock);
#endif
    if (device) SDL_LockAudioDevice(device);
    const uint32_t exact=music_exact_ms(built_in,next,next_wav,next?next->sampleRate:next_wav.rate?next_wav.rate:24000);
    drmp3 *old = decoder;
    FILE *old_music = music;
    decoder = next;
    music = built_in;
    music_wav=next_wav;
    music_cycle=(MusicCycle){.system=!off && music_new_system(name?name:"")};
    auto_advance_tried=false;
    muted = off;
    atomic_store(&music_finished,false);
    music_rate = next ? next->sampleRate : next_wav.rate?next_wav.rate:24000;
    music_timeline_new(exact);
    music_cursor = music_bytes = decoded_index = decoded_count = phase = 0;
    music_ready = false;
#ifdef CREAM_MUSIC_PREFETCH
    music_prefetch_reset(&music_prefetch);music_reset_recovery();
    atomic_store(&music_restart_requested,false);
#endif
    snprintf(selected_track, sizeof(selected_track), "%s", !off && name ? name : "");
    if (device) SDL_UnlockAudioDevice(device);
#ifdef CREAM_MUSIC_PREFETCH
    pthread_mutex_unlock(&music_source_lock);
#endif
    if (old) {
        drmp3_uninit(old);
        free(old);
    }
    if (old_music) fclose(old_music);
    cover_select_track(!off?path:NULL);
    if(persist)save_music_preference();
    return true;
}

bool audio_set_music(const char *name, bool off) { audio_rockola_stop();return select_music(name, off, true); }

bool audio_paused_music(void) {
#ifdef CREAM_MUSIC_PREFETCH
    return (!music && !decoder) || muted || !music_worker_running ||
        (atomic_load(&music_finished) && !atomic_load(&music_restart_requested) && !music_prefetch_pending(&music_prefetch));
#else
    return (!music && !decoder) || muted || atomic_load(&music_finished);
#endif
}
bool audio_loop_music(void){return repeat_track;}
bool audio_music_silenced(void){return music_silenced;}

static bool choose_first_track(bool paused)
{
    for(size_t i=0;i<library_count;++i) {
        const char *id=audio_library_id(i);
        if(id && select_music(id,false,false)) {
            if(paused) {
                if(device)SDL_LockAudioDevice(device);
                muted=true;
                if(device)SDL_UnlockAudioDevice(device);
            }
            return true;
        }
    }
    return false;
}

static bool hide_builtin(void)
{
    if(!mount_path[0] || !builtin_available())return false;
    char path[440];audio_path(path,"music-builtin.disabled");
    FILE *marker=fopen(path,"wb");
    if(!marker)return false;
    const bool written=fputs("1\n",marker)>=0;
    if(fclose(marker)!=0 || !written)return false;
    builtin_hidden=true;
    return true;
}

bool audio_has_hidden_system_music(void) {
    if(builtin_present && builtin_hidden)return true;
    for(size_t i=0;i<SYSTEM_SONG_COUNT;++i)if(system_songs[i].present && system_songs[i].hidden)return true;
    return false;
}
bool audio_restore_system_music(void) {
    if(!mount_path[0])return false;
    bool ok=true;char path[440];
    if(builtin_present && builtin_hidden){
        audio_path(path,"music-builtin.disabled");
        if(!unlink(path) || errno==ENOENT)builtin_hidden=false;else ok=false;
    }
    for(size_t i=0;i<SYSTEM_SONG_COUNT;++i)if(system_songs[i].present && system_songs[i].hidden){
        system_marker(i,path);
        if(!unlink(path) || errno==ENOENT)system_songs[i].hidden=false;else ok=false;
    }
    audio_list_tracks();return ok;
}
bool audio_library_remove(const char *id)
{
    if(!id || !mount_path[0] || strlen(id)>=sizeof(selected_track))return false;
    audio_rockola_stop();
    char key[sizeof(selected_track)];
    snprintf(key,sizeof(key),"%s",id);
    const bool active=(music || decoder) && !strcmp(key,selected_track);
    const bool paused=audio_paused_music();
    const int sys=system_song_index(key);
    if(audio_track_bundled(key)) {
        if(sys>=0){
            if(!system_songs[sys].present || system_songs[sys].hidden)return false;
            char path[440];system_marker((size_t)sys,path);FILE *f=fopen(path,"wb");
            if(!f)return false;
            bool ok=fputs("1\n",f)>=0;if(fclose(f) || !ok)return false;
            system_songs[sys].hidden=true;
        }else if(!hide_builtin())return false;
        if(active)select_music(NULL,true,false);
    } else {
        char path[440];struct stat st;
        if(!library_path(key,path) || stat(path,&st) || !S_ISREG(st.st_mode))return false;
        if(active)select_music(NULL,true,false); /* FAT may reject unlinking open files. */
        if(unlink(path)!=0) {
            if(active && select_music(key,false,false) && paused) {
                if(device)SDL_LockAudioDevice(device);
                muted=true;
                if(device)SDL_UnlockAudioDevice(device);
            }
            return false;
        }
    }
    audio_list_tracks();
    if(active) {
        if(!choose_first_track(paused))select_music(NULL,true,false);
        save_music_preference();
    } else if(!audio_has_tracks())select_music(NULL,true,true);
    return true;
}

static void save_playback_preferences(void)
{
    if(!mount_path[0] || music_session)return;
    char path[440];audio_path(path,"music-playback.cfg");
    FILE *prefs=fopen(path,"w");
    if(prefs){fprintf(prefs,"%d %d %d\n",(int)music_silenced,(int)repeat_track,(int)shared_playback);fclose(prefs);}
}

void audio_toggle_music_loop(void)
{
    if(!audio_has_tracks())return;
    if(device)SDL_LockAudioDevice(device);
    const bool was_repeating=repeat_track;repeat_track=!repeat_track;
    if(was_repeating){uint32_t single=atomic_load(&music_exact_duration_ms);uint64_t period=(uint64_t)single*48u;
        if(period&&period<=UINT32_MAX)atomic_store(&music_rendered_frames,atomic_load(&music_rendered_frames)%(unsigned)period);}
    auto_advance_tried=false;
    if(device)SDL_UnlockAudioDevice(device);
    save_playback_preferences();
}

void audio_toggle_music_silence(void)
{
    if(!audio_has_tracks())return;
    if(device)SDL_LockAudioDevice(device);
    music_silenced=!music_silenced;
    if(device)SDL_UnlockAudioDevice(device);
    save_playback_preferences();
}

static bool music_restart(void)
{
    bool rewound=decoder?drmp3_seek_to_pcm_frame(decoder,0):
        music && !fseek(music,music_wav.channels?music_wav.start:0,SEEK_SET);
    if(!rewound)return false;
    atomic_store(&music_rendered_frames,0);music_cycle.completed=0;music_cycle.position=0;music_cycle.wrapping=false;music_cycle.seam_left=0;
    music_cursor=music_bytes=decoded_index=decoded_count=phase=0;
    music_ready=false;
    music_left=music_right=0;
    atomic_store(&music_finished,false);
#ifdef CREAM_MUSIC_PREFETCH
    music_retry=(MusicReadRetry){0};music_read_missing=false;
    atomic_store(&music_io_wait,false);atomic_store(&music_buffering,true);
#endif
    return true;
}

bool audio_toggle_music(void)
{
    if(!audio_music_output_available() || !audio_has_tracks())return false;
    if(!music && !decoder) {
        if(!choose_first_track(false))return false;
        save_music_preference();
        return true;
    }
    if(device)SDL_LockAudioDevice(device);
#ifdef CREAM_MUSIC_PREFETCH
    const bool ended=atomic_load(&music_finished) && !music_prefetch_pending(&music_prefetch);
    const bool playable=music_worker_running;
    if(playable) {
        if(ended){atomic_store(&music_restart_requested,true);muted=false;}
        else muted=!muted;
    }
#else
    const bool ended=atomic_load(&music_finished);
    const bool playable=!ended || music_restart();
    if(playable)muted=ended?false:!muted;
#endif
    if(device)SDL_UnlockAudioDevice(device);
    if(!playable)return false;
    if(ended)auto_advance_tried=false;
    save_music_preference();
    return true;
}

bool audio_skip_track(int direction)
{
    if(!audio_music_output_available())return false;
    if(audio_rockola_active())return rockola_skip(direction);
    const size_t count=audio_list_tracks();
    if(!count)return false;
    size_t current=count;
    for(size_t i=0;i<count;++i)
        if(audio_library_current(i)){current=i;break;}
    for(size_t step=0;step<count;++step) {
        size_t next=current==count?(direction<0?count-1-step:step):
            (current+(direction<0?count-1-step:1+step))%count;
        if(audio_library_select(next))return true;
    }
    return false;
}

static size_t library_candidates(size_t count,uint16_t *candidates){
    size_t current=count;
    for(size_t i=0;i<count;++i)if(audio_library_current(i)){current=i;break;}
    size_t eligible=0;
    for(size_t step=0;step<count;++step){
        const size_t next=current==count?step:(current+1+step)%count;
        const char *id=audio_library_id(next);
        if(next!=current && id && !music_same_system(selected_track,id))
            candidates[eligible++]=(uint16_t)next;
    }
    if(audio_music_order()==MUSIC_ORDER_SHUFFLE)music_order_shuffle(candidates,eligible,&play_order_random);
    return eligible;
}

#ifdef __WIIU__
/* A queued next song is a real committed choice, not a guessed thumbnail.
 * Plan once against the exact order and current source. Keep a separate
 * worker so browsing, manual picks and the current PCM producer stay live. */
typedef struct {
    bool valid,worker_live,ready,failed,is_rockola,builtin,library,raw_builtin;
    unsigned revision,session,order,catalog,picker,rules,cover_token;
    pthread_t thread;atomic_bool cancel,done;
    char id[ROCKOLA_ID_MAX],source[880],name[160],folder[640],entry[256],temporary[440],cover_source[880];
    MusicPickerKind kind;FILE *file;drmp3 *mp3;MusicWav wav;
    Sint16 warm[2048];size_t warm_count;uint32_t duration;
    uint64_t source_length;int64_t source_mtime;
} NextMusicPrep;
static NextMusicPrep queued_next;
static unsigned next_attempt_revision,next_attempt_catalog,next_attempt_picker,next_attempt_rules,next_attempt_order,next_attempt_session;
static bool next_attempted;
enum { NEXT_MUSIC_PREFETCH_MS=12000,NEXT_MUSIC_CANCEL_AWAY_MS=15000 };
static void next_music_dispose(void){
    close_track(queued_next.file,queued_next.mp3);queued_next.file=NULL;queued_next.mp3=NULL;
    if(queued_next.temporary[0])remove(queued_next.temporary);
    queued_next.temporary[0]=0;queued_next.ready=false;
}
static void next_music_cancel(void){
    queued_next.valid=false;next_attempted=false;
    if(queued_next.worker_live)atomic_store(&queued_next.cancel,true);
    else next_music_dispose();
    if(queued_next.cover_token&&next_cover.identity==queued_next.cover_token)cover_cancel_next();
}
static bool next_music_convert(NextMusicPrep *q){
#ifdef CREAM_VIDEO_AUDIO
    char dir[440],path[440];audio_path(dir,"rockola");
    if(mkdir(dir,0777)&&errno!=EEXIST)return false;
    FILE *in=fopen(q->source,"rb"),*out=NULL;if(!in)return false;
    const unsigned nonce=SDL_GetTicks();
    for(unsigned k=0;k<64;++k){
        int n=snprintf(path,sizeof path,"%s/next-%08x-%02u.wav",dir,nonce,k);
        if(n<0||(size_t)n>=sizeof path)break;
        int fd=open(path,O_CREAT|O_EXCL|O_WRONLY,0600);
        if(fd<0){if(errno==EEXIST)continue;break;}
        out=fdopen(fd,"wb");if(!out){close(fd);remove(path);}break;
    }
    if(!out){fclose(in);return false;}
    bool ok=music_convert_preview_output(in,out,q->kind,&q->cancel);fclose(in);
    bool closed=fclose(out)==0;
    if(!ok||!closed||atomic_load(&q->cancel)){remove(path);return false;}
    snprintf(q->temporary,sizeof q->temporary,"%s",path);return true;
#else
    (void)q;return false;
#endif
}
static void *next_music_worker(void *opaque){
    NextMusicPrep *q=opaque;bool ok=false;
    OSThread *self=OSGetCurrentThread();OSSetThreadAffinity(self,OS_THREAD_ATTRIB_AFFINITY_CPU0|OS_THREAD_ATTRIB_AFFINITY_CPU2);
    if(OSGetThreadPriority(self)<23)OSSetThreadPriority(self,23);
    if(atomic_load(&q->cancel))goto done;
    if(q->raw_builtin){
        q->file=open_builtin_music_at(q->cover_source,sizeof q->cover_source);ok=q->file!=NULL;
    }else{
        struct stat st;if(!picker_stat(q->source,&st)||!S_ISREG(st.st_mode)||atomic_load(&q->cancel))goto done;
        q->source_length=(uint64_t)st.st_size;q->source_mtime=(int64_t)st.st_mtime;
        snprintf(q->cover_source,sizeof q->cover_source,"%s",q->source);
        if(music_picker_converts(q->kind)&&!next_music_convert(q))goto done;
        const char *play=q->temporary[0]?q->temporary:q->source;
        if(q->temporary[0]||q->kind==MUSIC_PICK_WAV){
            q->file=fopen(play,"rb");ok=q->file&&music_wav_open(q->file,&q->wav);
        }else{
            q->mp3=calloc(1,sizeof(*q->mp3));
            if(!q->mp3||!drmp3_init_file(q->mp3,play,NULL)){free(q->mp3);q->mp3=NULL;goto done;}
            if(q->mp3->channels<1||q->mp3->channels>2)goto done;
            q->warm_count=(size_t)drmp3_read_pcm_frames_s16(q->mp3,2048/q->mp3->channels,q->warm)*q->mp3->channels;
            ok=q->warm_count!=0;
        }
    }
    if(ok&&!atomic_load(&q->cancel))
        q->duration=music_exact_ms(q->file,q->mp3,q->wav,q->mp3?q->mp3->sampleRate:q->wav.rate?q->wav.rate:24000);
done:
    q->failed=!ok||atomic_load(&q->cancel);
    if(q->failed){close_track(q->file,q->mp3);q->file=NULL;q->mp3=NULL;
        if(q->temporary[0])remove(q->temporary);q->temporary[0]=0;}
    atomic_store_explicit(&q->done,true,memory_order_release);return NULL;
}
static bool next_music_matches(void){
    NextMusicPrep *q=&queued_next;
    return q->valid&&q->revision==audio_music_revision()&&q->session==music_session&&q->order==(unsigned)audio_music_order()&&
        music_order_auto(audio_music_order(),repeat_track)&&q->is_rockola==rockola.active&&
        (q->is_rockola?(q->picker==picker_generation&&q->rules==rules_generation):
          q->catalog==library_generation)&&!audio_picker_busy();
}
static bool next_music_plan(void){
    NextMusicPrep *q=&queued_next;
    if(q->worker_live||q->valid)return false;
    /* No auto choice if the playing folder is no longer the live listing.
       The existing asynchronous folder scan will resolve it at EOF instead. */
    if(rockola.active&&!rockola.builtin&&strcmp(rockola.folder,picker_folder))return false;
    memset(q,0,sizeof(*q));q->is_rockola=rockola.active;q->library=!rockola.active;
    q->revision=audio_music_revision();q->session=music_session;q->order=audio_music_order();
    q->catalog=library_generation;q->picker=picker_generation;q->rules=rules_generation;
    uint16_t candidates[MUSIC_PICK_LIMIT+SYSTEM_SONG_COUNT+1];
    size_t count=q->is_rockola?rockola_candidates(2,candidates):library_candidates(library_count,candidates);
    if(!count)return false;
    const size_t index=candidates[0]; /* shuffle once; this exact ID is used at EOF */
    if(q->is_rockola){
        if(!rockola_entry_id(index,q->id))return false;
        q->builtin=audio_rockola_is_builtin(index);q->kind=audio_rockola_kind(index);
        snprintf(q->name,sizeof q->name,"%s",audio_rockola_name(index));
        snprintf(q->folder,sizeof q->folder,"%s",picker_folder);
        if(q->builtin){
            const int song=rockola_song(index);q->raw_builtin=song<0;
            snprintf(q->entry,sizeof q->entry,"%s",song<0?"":system_songs[song].id);
            if(song>=0)snprintf(q->source,sizeof q->source,"%s",system_songs[song].path);
        }else{
            const size_t pick=rockola_picker_index(index);char child[680];
            if(!music_picker_path(child,sizeof child,picker_folder,picker_entries[pick].name))return false;
            int n=snprintf(q->source,sizeof q->source,"%s%s",mount_path,child);if(n<0||(size_t)n>=sizeof q->source)return false;
            snprintf(q->entry,sizeof q->entry,"%s",picker_entries[pick].name);
        }
    }else{
        const char *id=audio_library_id(index);if(!id)return false;
        snprintf(q->id,sizeof q->id,"%s",id);
        if(!*id){q->raw_builtin=true;q->kind=MUSIC_PICK_WAV;}
        else {
            int song=system_song_index(id);bool wave=false;
            if(song>=0)snprintf(q->source,sizeof q->source,"%s",system_songs[song].path);
            else {char path[440];if(!library_path(id,path)||!music_extension(id,&wave))return false;snprintf(q->source,sizeof q->source,"%s",path);}
            q->kind=wave?MUSIC_PICK_WAV:MUSIC_PICK_MP3;
        }
    }
    atomic_store(&q->cancel,false);atomic_store(&q->done,false);
    q->worker_live=pthread_create(&q->thread,NULL,next_music_worker,q)==0;
    q->valid=q->worker_live;
    if(q->valid&&q->source[0]){cover_request_next(q->source);q->cover_token=next_cover.identity;}
    return q->valid;
}
static void next_music_poll(void){
    NextMusicPrep *q=&queued_next;
    if(q->valid&&!next_music_matches())next_music_cancel();
    uint32_t at=0,duration=0;
    bool timed=audio_music_timeline(&at,&duration);
    if(timed&&duration>at&&duration-at>NEXT_MUSIC_CANCEL_AWAY_MS){if(q->valid)next_music_cancel();next_attempted=false;}
    if(q->worker_live&&atomic_load_explicit(&q->done,memory_order_acquire)){
        pthread_join(q->thread,NULL);q->worker_live=false;
        if(!q->valid)next_music_dispose();
        else {
            q->ready=!q->failed;
            if(q->ready&&!q->source[0]&&q->cover_source[0]){
                cover_request_next(q->cover_source);q->cover_token=next_cover.identity;
            }
        }
    }
    const bool changed=!next_attempted||next_attempt_revision!=audio_music_revision()||
        next_attempt_catalog!=library_generation||next_attempt_picker!=picker_generation||
        next_attempt_rules!=rules_generation||next_attempt_order!=(unsigned)audio_music_order()||next_attempt_session!=music_session;
    if(!q->valid&&!q->worker_live&&changed&&timed&&duration>at&&duration-at<=NEXT_MUSIC_PREFETCH_MS&&
       !muted&&!atomic_load(&effect_audition)&&!audio_picker_busy()&&!atomic_load(&video_focus)&&
       !atomic_load(&clip_mode)&&music_order_auto(audio_music_order(),repeat_track)&&!auto_advance_tried){
        next_attempted=true;next_attempt_revision=audio_music_revision();next_attempt_catalog=library_generation;
        next_attempt_picker=picker_generation;next_attempt_rules=rules_generation;next_attempt_order=audio_music_order();next_attempt_session=music_session;
        (void)next_music_plan();
    }
}
bool audio_next_music_waiting(void){
    return queued_next.valid&&queued_next.worker_live&&atomic_load(&music_finished)
#ifdef CREAM_MUSIC_PREFETCH
        &&!music_prefetch_pending(&music_prefetch)
#endif
        ;
}
/* Transfer the exact pre-opened source directly into the normal menu
 * stream, without opening or decoding anything on the calling UI thread. */
static int next_music_publish_library(void){
    NextMusicPrep *q=&queued_next;
    if(!q->ready||(!q->file&&!q->mp3))return -1;
#ifdef CREAM_MUSIC_PREFETCH
    if(pthread_mutex_trylock(&music_source_lock)!=0)return 0;
#endif
    FILE *old=music;drmp3 *old_decoder=decoder;
    if(device)SDL_LockAudioDevice(device);
    music=q->file;decoder=q->mp3;music_wav=q->wav;q->file=NULL;q->mp3=NULL;
    music_cycle=(MusicCycle){.system=music_new_system(q->id)};
    muted=false;music_ready=false;music_left=music_right=0;auto_advance_tried=false;
    music_rate=decoder?decoder->sampleRate:music_wav.rate?music_wav.rate:24000;
    music_timeline_new(q->duration);music_cursor=music_bytes=decoded_index=phase=0;
    decoded_count=q->warm_count;if(decoded_count)memcpy(decoded,q->warm,decoded_count*sizeof(*decoded));
    atomic_store(&music_finished,false);
#ifdef CREAM_MUSIC_PREFETCH
    music_prefetch_reset(&music_prefetch);music_reset_recovery();atomic_store(&music_restart_requested,false);
#endif
    snprintf(selected_track,sizeof selected_track,"%s",q->id);
    if(device)SDL_UnlockAudioDevice(device);
#ifdef CREAM_MUSIC_PREFETCH
    pthread_mutex_unlock(&music_source_lock);
#endif
    close_track(old,old_decoder);
    cover_accept_prepared=true;cover_select_track(q->cover_source[0]?q->cover_source:q->source);
    save_music_preference();q->valid=q->ready=false;q->cover_token=0;
    return 1;
}
static int next_music_publish(void){
    NextMusicPrep *q=&queued_next;
    if(!next_music_matches())return -1;
    if(q->worker_live)return 0; /* retain exact identity until ready; no second conversion */
    if(q->failed||!q->ready)return -1;
    if(q->library)return next_music_publish_library();
    /* Take ownership of the prepared transient stream through the existing
       Rockola publication/cancellation route. Worker was joined already. */
    if(picker_import.active)return 0;
    picker_import.prepared_file=q->file;picker_import.prepared_mp3=q->mp3;q->file=NULL;q->mp3=NULL;
    picker_import.prepared_wav=q->wav;picker_import.prepared_duration=q->duration;
    picker_import.warm_count=q->warm_count;
    if(q->warm_count)memcpy(picker_import.warm,q->warm,q->warm_count*sizeof(*q->warm));
    picker_import.source_length=q->source_length;picker_import.source_mtime=q->source_mtime;
    snprintf(picker_import.source,sizeof picker_import.source,"%s",q->source);
    snprintf(picker_import.name,sizeof picker_import.name,"%s",q->name);
    snprintf(picker_import.folder,sizeof picker_import.folder,"%s",q->folder);
    snprintf(picker_import.entry,sizeof picker_import.entry,"%s",q->entry);
    snprintf(picker_import.builtin_cover_source,sizeof picker_import.builtin_cover_source,"%s",q->cover_source);
    snprintf(picker_import.temporary_output,sizeof picker_import.temporary_output,"%s",q->temporary);q->temporary[0]=0;
    picker_import.kind=q->kind;picker_import.temporary=true;picker_import.builtin=q->builtin;picker_import.automatic=true;
    picker_import.joined=true;picker_import.reused_conversion=false;picker_import.result=1;
    atomic_store(&picker_import.cancel,false);atomic_store(&picker_import.done,true);picker_import.active=true;
    q->valid=q->ready=false;q->cover_token=0;
    return 1;
}
#else
bool audio_next_music_waiting(void){return false;}
#endif
static bool advance_music_track(void)
{
    if(rockola.active)return rockola_skip(2);
    /* The menu rotates the displayed library, including imported files. */
    const size_t count=audio_list_tracks();
    if(!count)return false;
    uint16_t candidates[32+SYSTEM_SONG_COUNT+1];
    const size_t eligible=library_candidates(count,candidates);
    for(size_t i=0;i<eligible;++i)if(audio_library_select(candidates[i]))return true;
    return false;
}

bool audio_music_tick(void)
{
#ifdef __WIIU__
    next_music_poll();
#endif
    if(muted || atomic_load(&effect_audition) || !atomic_load(&music_finished) || audio_picker_busy() ||
       atomic_load(&video_focus) || atomic_load(&clip_mode) || (!music && !decoder))return false;
#ifdef CREAM_MUSIC_PREFETCH
    if(atomic_load(&music_restart_requested) || music_prefetch_pending(&music_prefetch))return false;
#endif
    if(repeat_track){
        /* Repeat enabled during the final fade, when EOF is already queued. */
#ifdef CREAM_MUSIC_PREFETCH
        if(music_cycle.duration){atomic_store(&music_restart_requested,true);return true;}
#else
        if(music_cycle.duration)return music_restart();
#endif
        return false;
    }
    if(!music_order_auto(audio_music_order(),repeat_track) || auto_advance_tried)return false;
#ifdef __WIIU__
    if(queued_next.valid){
        int result=next_music_publish();
        if(result==0)return false; /* real queued source still preparing */
        if(result>0)return true;
        next_music_cancel();
    }
#endif
    /* One attempted traversal per EOF. Missing/corrupt sources cannot rescan
     * the SD continuously, and a manual restart or new selection resets it. */
    auto_advance_tried=true;
    return advance_music_track();
}

MusicOrder audio_music_order(void){return play_order[music_session];}
static bool now_playing_enabled=true;
bool audio_now_playing_enabled(void){return now_playing_enabled;}
static void now_playing_load(void){
    if(!mount_path[0])return;char path[440],bak[450];audio_path(path,"now-playing.cfg");FILE *f=fopen(path,"r");
    if(!f){snprintf(bak,sizeof(bak),"%s.bak",path);f=fopen(bak,"r");}
    if(f){unsigned v;if(fscanf(f,"%u",&v)==1&&v<=1u)now_playing_enabled=v!=0;fclose(f);}
}
bool audio_set_now_playing_enabled(bool enabled){
    now_playing_enabled=enabled;if(!mount_path[0])return false;
    char path[440],tmp[450],bak[450];audio_path(path,"now-playing.cfg");snprintf(tmp,sizeof tmp,"%s.tmp",path);snprintf(bak,sizeof bak,"%s.bak",path);
    FILE *f=fopen(tmp,"w");if(!f)return false;bool ok=fprintf(f,"%u\n",enabled?1u:0u)>0;
    if(fclose(f)||!ok)return false;if(rename(tmp,path)==0)return true;
    FILE *old=fopen(path,"rb");if(!old)return false;fclose(old);remove(bak);
    if(rename(path,bak))return false;if(!rename(tmp,path)){remove(bak);return true;}(void)rename(bak,path);return false;
}
static void music_order_load(void)
{
    if(!mount_path[0])return;
    char path[440],bak[450];audio_path(path,"music-order.cfg");FILE *f=fopen(path,"r");
    if(!f){snprintf(bak,sizeof(bak),"%s.bak",path);f=fopen(bak,"r");}
    if(f){unsigned a,b;if(fscanf(f,"%u%u",&a,&b)==2){
        play_order[0]=music_order_checked(a);play_order[1]=music_order_checked(b);
    }fclose(f);}
    play_order_random=SDL_GetTicks()^UINT32_C(0x8c3d5719);
}
bool audio_cycle_music_order(int direction)
{return audio_set_music_order(music_order_cycle(audio_music_order(),direction));}
bool audio_set_music_order(MusicOrder order)
{
    if((unsigned)order>=MUSIC_ORDER_COUNT)return false;
    if(audio_music_order()==order)return true;
    play_order[music_session]=order;
    auto_advance_tried=false;
    if(!mount_path[0])return false;
    char path[440],tmp[450],bak[450];audio_path(path,"music-order.cfg");
    snprintf(tmp,sizeof(tmp),"%s.tmp",path);snprintf(bak,sizeof(bak),"%s.bak",path);
    FILE *f=fopen(tmp,"w");if(!f)return false;
    bool ok=fprintf(f,"%u %u\n",(unsigned)play_order[0],(unsigned)play_order[1])>0;
    if(fclose(f)!=0||!ok)return false;
    if(rename(tmp,path)==0)return true;
    FILE *old=fopen(path,"rb");if(!old)return false;fclose(old);
    remove(bak);
    if(rename(path,bak)!=0)return false;
    if(rename(tmp,path)==0){remove(bak);return true;}
    (void)rename(bak,path);return false;
}

void audio_init(const char *sd_mount)
{
    const bool output_ready=SDL_InitSubSystem(SDL_INIT_AUDIO)==0;
    if (sd_mount) {
        snprintf(mount_path, sizeof(mount_path), "%s", sd_mount);
#ifdef CREAM_ALBUM_RECOVERY
        snprintf(album_root,sizeof(album_root),"%s",sd_mount);
#endif
        char folder[440];
        audio_path(folder, "");
        size_t n = strlen(folder);
        if (n) folder[n - 1] = 0;
        mkdir(folder, 0777);
        audio_path(folder, "music");
        mkdir(folder, 0777);
    }
    if(mount_path[0]) {
        char path[440];audio_path(path,"music-builtin.disabled");
        FILE *marker=fopen(path,"rb");
        if(marker) {
            builtin_hidden=fgetc(marker)=='1';
            fclose(marker);
        }
    }
    discover_system_music();
    FILE *built_in=open_builtin_music();
    builtin_present=built_in!=NULL;
    if(built_in)fclose(built_in);
    audio_list_tracks();
    rockola_rules.count=0;
    if(mount_path[0]) {
        char path[440];audio_path(path,"rockola-rules.cfg");
        rockola_rules_load(&rockola_rules,path);
    }
    bool loaded = false;
    if (mount_path[0]) {
        char path[440], preference[164];
        audio_path(path,"levels.cfg");
        FILE *level_file=fopen(path,"r");
        if (level_file) {
            int a,b,c;
            if (fscanf(level_file,"%d%d%d",&a,&b,&c)==3 && a>=0 && a<=100 && b>=0 && b<=100 && c>=0 && c<=100) {
                levels[0]=a; levels[1]=b; levels[2]=c;
            }
            fclose(level_file);
        }
        audio_path(path,"music-playback.cfg");
        FILE *playback=fopen(path,"r");
        if(playback) {
            int silent, repeat, shared=0;
            if(fscanf(playback,"%d%d%d",&silent,&repeat,&shared)>=2 &&
                (silent==0 || silent==1) && (repeat==0 || repeat==1)) {
                music_silenced=silent!=0;repeat_track=repeat!=0;shared_playback=shared==1;
            }
            fclose(playback);
        }
        audio_path(path, "music.cfg");
        FILE *prefs = fopen(path, "r");
        if (prefs) {
            if (fgets(preference, sizeof(preference), prefs)) {
                preference[strcspn(preference, "\r\n")] = 0;
                bool paused = !strcmp(preference,"-") || !strncmp(preference,"-:",2);
                const char *track = !strncmp(preference,"-:",2) ? preference+2 : paused ? "" : preference;
                if(!strcmp(preference,"!"))loaded=select_music(NULL,true,false);
                else {
                    loaded=select_music(track,false,false);
                    if(loaded)muted=paused;
                }
            }
            fclose(prefs);
        }
    }
    sound_prefs_load();
    music_order_load();now_playing_load();
    if(!loaded && !choose_first_track(false))select_music(NULL,true,false);
    if(!output_ready)return;
    SDL_AudioSpec desired = { .freq = 48000, .format = AUDIO_S16SYS, .channels = 2,
                              .samples = 1024, .callback = mix };
    device = SDL_OpenAudioDevice(NULL, 0, &desired, NULL, 0);
    if (device) {
#ifdef CREAM_MUSIC_PREFETCH
        atomic_store(&music_worker_stop,false);
        pthread_attr_t attr;
        if(!pthread_attr_init(&attr)) {
            if(!pthread_attr_setstacksize(&attr,512*1024)) {
                for(unsigned attempt=0;attempt<3 && !music_worker_running;++attempt) {
                    music_worker_running=pthread_create(&music_worker,&attr,music_prefetch_worker,NULL)==0;
                    if(!music_worker_running)SDL_Delay(5);
                }
            }
            pthread_attr_destroy(&attr);
        }
#endif
        SDL_PauseAudioDevice(device, 0);
    }
}

void audio_play(SoundCue cue){audio_play_gain(cue,256);}
void audio_preview_cue(SoundCue cue){audio_play(cue);}
static void audio_play_gain(SoundCue cue,unsigned gain)
{
    audio_play_pitch(cue,gain,256);
}
static void audio_play_pitch(SoundCue cue,unsigned gain,unsigned pitch)
{
    if (!device || !levels[1] || atomic_load(&video_focus) || atomic_load(&clip_mode) ||
        atomic_load(&os_audio_suspended) || (unsigned)cue >= SOUND_CUE_COUNT) return;
    unsigned bank=audio_cue_bank(cue);
    if(bank==AUDIO_BANK_MUTED)return;
    /* Local feedback only. The physical speaker is driven by inbox events. */
    SDL_LockAudioDevice(device);
    const bool quiet = cue == SOUND_KEY || cue == SOUND_MOVE;
    if (!quiet || effect_position >= effect_length || effect_length - effect_position <= (2880u << 8)) {
        unsigned clip = cues[cue].clip;
        effect = clips[clip].data;
        effect_length = (clips[clip].size / 2) << 8;
        effect_position = 0;effect_gain=gain;
        alternate[cue] = !alternate[cue];
        effect_step = cues[cue].pitch + (quiet && alternate[cue] ? 18 : 0);
        const Uint8 *bank_pcm=NULL;unsigned bank_frames=0;
        if(bank_sample(bank,cue,&bank_pcm,&bank_frames)){
            effect=bank_pcm;effect_length=bank_frames<<8;effect_step=128; /* 24 kHz mono on 48 kHz mixer. */
            if(cue==SOUND_PROFILE || cue==SOUND_DISCONNECT || cue==SOUND_ERASE)
                effect_step=effect_step*cues[cue].pitch/256;
        }
        effect_step=effect_step*pitch/256;
        if(cue==SOUND_REST_POUR) {
            audio_rest_fill(false);rest_fill_cursor=rest_fill_gain=0;
#ifdef CREAM_REST_POUR_PCM
            effect=rest_pour_pcm;
            effect_length=(unsigned)(rest_pour_pcm_end-rest_pour_pcm)/2u<<8;
            effect_step=256;
#else
            effect=clips[7].data;
            effect_length=clips[7].size/2u<<8;
            effect_step=256;
#endif
        }
    }
    SDL_UnlockAudioDevice(device);
}

void audio_pointer_hover(bool soft){audio_play_pitch(SOUND_MOVE,soft?94:170,soft?215:275);}

void audio_scroll_step(bool horizontal,int direction)
{
    if(!direction)return;
    const unsigned pitch=horizontal?(direction>0?282:230):(direction>0?257:213);
    /* Qvantor key is a sharp click; the CC0 hover is gentler. */
    audio_play_pitch(audio_effect_bank()==1?SOUND_MOVE:SOUND_KEY,72,pitch);
}

void audio_notch_change(unsigned before,unsigned after)
{
    if(before==after || before>2 || after>2)return;
    static const struct { SoundCue cue;unsigned pitch; } events[3][3]={
        {{0,0},{SOUND_OPEN,240},{SOUND_OPEN,282}},
        {{SOUND_BACK,232},{0,0},{SOUND_TAB,283}},
        {{SOUND_BACK,199},{SOUND_TAB,217},{0,0}}
    };
    audio_play_pitch(events[before][after].cue,215,events[before][after].pitch);
}

void audio_notice(AudioNotice notice){
    if((unsigned)notice>=AUDIO_NOTICE_COUNT || atomic_load(&clip_mode) ||
       atomic_load(&video_focus) || atomic_load(&os_audio_suspended))return;
    /* Match the same semantic cues on local output and the optional Wiimote
     * speaker; reading/deleting a row still uses MARK/UNMARK, never a notice. */
    const SoundCue cue=remote_notice_cue(notice);
    const Uint8 *pcm=NULL;unsigned frames=0;
    unsigned bank=audio_cue_bank(cue);
    if(bank!=AUDIO_BANK_MUTED){
        if(!bank_sample(bank,cue,&pcm,&frames)){unsigned c=cues[cue].clip;pcm=clips[c].data;frames=clips[c].size/2u;}
        unsigned peak=0;
        for(unsigned i=0;i<frames;++i){int v=sample(pcm+2u*i);unsigned mag=(unsigned)(v<0?-v:v);if(mag>peak)peak=mag;}
        /* The background mix contributes at most 8192 PCM units; reserve
           that headroom while lifting quiet alerts towards a clear peak. */
        unsigned gain=peak?(23500u*256u/peak):224u;
        if(gain>320u)gain=320u;
        audio_play_gain(cue,gain);
    }
    remote_audio_request(notice);
}

void audio_suspend(void)
{
    atomic_store_explicit(&os_audio_suspended,true,memory_order_release);
    remote_audio_forget();
    atomic_store_explicit(&clear_transients,true,memory_order_release);
    audio_rest_fill(false);
#ifdef CREAM_MUSIC_PREFETCH
    atomic_store(&music_callback_reset,true);
#endif
}
void audio_resume(void)
{
    /* SDL/AX owns OS voice reacquisition; only release our own mixer gate. */
    atomic_store_explicit(&os_audio_suspended,false,memory_order_release);
}

void audio_connection_notice(bool connected)
{
    static uint32_t last;static bool known,previous;
    uint32_t now=SDL_GetTicks();
    if(known && previous==connected && (uint32_t)(now-last)<350u)return;
    known=true;previous=connected;last=now;
    audio_notice(connected?AUDIO_NOTICE_RESOLVED:AUDIO_NOTICE_DISCONNECTED);
}
void audio_shutdown(void)
{
    remote_audio_stop();
#ifdef __WIIU__
    next_music_cancel();
    if(queued_next.worker_live){pthread_join(queued_next.thread,NULL);queued_next.worker_live=false;next_music_dispose();}
    if(cover_job.active){atomic_store(&cover_job.cancel,true);pthread_join(cover_job.thread,NULL);cover_job.active=false;}
#endif
#ifdef CREAM_MUSIC_PREFETCH
    atomic_store(&music_worker_stop,true);
    if(music_worker_running){pthread_join(music_worker,NULL);music_worker_running=false;}
#endif
    if(music_session)audio_rest_mode(false);
    discard_rest_session();
    audio_rockola_stop();
    audio_picker_cancel();
    if(picker_import.active){
        if(!picker_import.joined)pthread_join(picker_import.thread,NULL);
        picker_import.active=false;
        close_track(picker_import.prepared_file,picker_import.prepared_mp3);
        picker_import.prepared_file=NULL;picker_import.prepared_mp3=NULL;
        if(picker_import.temporary && picker_import.temporary_output[0])
            remove(picker_import.temporary_output);
        picker_import.temporary_output[0]=0;
    }
#ifdef CREAM_PICKER_ASYNC
    if(picker_scan.active) {
        pthread_join(picker_scan.thread,NULL);picker_scan.active=false;
        free(picker_scan.entries);picker_scan.entries=NULL;
    }
#endif
    if(recent_conversion.path[0]){remove(recent_conversion.path);recent_conversion.path[0]=0;}
    free(picker_entries);picker_entries=NULL;picker_count=0;
    if (device) SDL_CloseAudioDevice(device);
    if (music) fclose(music);
    if (decoder) { drmp3_uninit(decoder); free(decoder); }
    SDL_QuitSubSystem(SDL_INIT_AUDIO);
}

