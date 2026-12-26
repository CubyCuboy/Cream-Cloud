#pragma once
#include <stdbool.h>
#include <stdint.h>
typedef enum { VIDEO_IDLE, VIDEO_LOADING, VIDEO_PLAYING, VIDEO_PAUSED, VIDEO_END, VIDEO_UNSUPPORTED, VIDEO_ERROR, VIDEO_RESOLUTION, VIDEO_CODEC, VIDEO_INVALID_FILE } VideoStatus;
enum { VIDEO_SEEK_MS=10000, VIDEO_PRESENT_FPS=30, VIDEO_PRESENT_HIGH_FPS=60, VIDEO_FRAME_MAX_W=640, VIDEO_FRAME_MAX_H=360 };
bool video_supported(void);
void video_set_path(const char *path);
void video_background(bool background);
void video_os_release(void); /* atomic only, safe on ProcUI callback thread */
void video_os_resume(void); /* owner thread, after foreground acquisition */
void video_toggle(void);
void video_jump(int milliseconds);
void video_seek_absolute(int milliseconds);
void video_play_from(int milliseconds);
/* 0 idle, 1 software, 2 native H264; actual hardware confirmation requires console. */
unsigned video_decoder_backend(void);
unsigned video_decoder_fallbacks(void);
unsigned video_present_fps(void);
unsigned video_decoded_frames(void);
unsigned video_dropped_frames(void);
unsigned video_unique_presented_frames(void);
void video_note_present(unsigned revision);
/* Cumulative work counters, in microseconds; local log stores interval deltas. */
typedef struct { unsigned decode,convert,upload,scene,seek_drop,rate_drop,late_drop,pts_backwards,decode_late,queue_late,native_reorder,queue_full_ms,parallel_pictures,demux,audio_decode,audio_backpressure,audio_overflow,audio_trim,audio_staged_peak,tv_swap,pad_swap,gpu_compose,output_count; } VideoWork;
VideoWork video_work(void);
void video_note_upload(unsigned us);
void video_note_scene(void);
void video_note_output(unsigned tv_us,unsigned pad_us,unsigned compose_us);
bool video_tick(void);
bool video_present_picture(void);
unsigned video_frame_revision(void);
/* 0 normal, 1 lighter, 2 adaptive economy. Not a frame-rate measurement. */
unsigned video_quality_tier(void);
VideoStatus video_status(void);
int video_duration(void);
int video_position(void);
/* Numerical RGBA8888 (R high byte, A low byte). Matches the UI texture.
 * All accessors run on UI thread; returned pixels live until video_present_picture. */
bool video_frame_dimensions(unsigned *width,unsigned *height);
const uint32_t *video_frame(unsigned *width, unsigned *height);
/* Padded rows for contiguous SDL/GX2 texture upload; visible width is separate. */
const uint32_t *video_frame_upload(unsigned *width,unsigned *height,unsigned *pitch_pixels);
void video_shutdown(void);
