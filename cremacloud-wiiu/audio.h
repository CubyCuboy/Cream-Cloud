#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "music_order.h"

typedef enum { REMOTE_SAMPLE_IDLE, REMOTE_SAMPLE_PENDING, REMOTE_SAMPLE_SENT,
               REMOTE_SAMPLE_NO_REMOTE, REMOTE_SAMPLE_MUTED, REMOTE_SAMPLE_UNAVAILABLE } RemoteSampleStatus;

typedef enum { SOUND_KEY, SOUND_MOVE, SOUND_ACCEPT, SOUND_BACK, SOUND_START,
               SOUND_SUCCESS, SOUND_ERROR, SOUND_OPEN, SOUND_TAB, SOUND_MARK, SOUND_UNMARK,
               SOUND_SEARCH, SOUND_RESULTS, SOUND_PROFILE, SOUND_DISCONNECT,
               SOUND_FAVORITE_ADD, SOUND_FAVORITE_REMOVE, SOUND_SHIFT_ON, SOUND_SHIFT_OFF,
               SOUND_ERASE, SOUND_SPACE, SOUND_NO_RESULTS, SOUND_REST_POUR, SOUND_CUE_COUNT } SoundCue;
void audio_init(const char *sd_mount);
void audio_play(SoundCue cue);
/* Physical Wii Remote notices only. UI clicks, hover and focus stay local. */
typedef enum { AUDIO_NOTICE_INFO,AUDIO_NOTICE_INCOMING,AUDIO_NOTICE_ERROR,AUDIO_NOTICE_RESOLVED,AUDIO_NOTICE_DISCONNECTED,AUDIO_NOTICE_COUNT } AudioNotice;
void audio_notice(AudioNotice notice);
void audio_connection_notice(bool connected);
void audio_pointer_hover(bool soft);
void audio_scroll_step(bool horizontal,int direction);
void audio_notch_change(unsigned before,unsigned after);
enum { AUDIO_EFFECT_DEFAULT=0,AUDIO_EFFECT_ORIGINAL,AUDIO_EFFECT_QVANTOR,AUDIO_EFFECT_DAEDAL,AUDIO_EFFECT_NSFRL,
       AUDIO_EFFECT_OFF,AUDIO_EFFECT_CHOICE_COUNT, AUDIO_BANK_MUTED=4 };
unsigned audio_effect_bank(void);
unsigned audio_effect_choice(SoundCue cue);
unsigned audio_cue_bank(SoundCue cue);
void audio_cycle_effect_choice(SoundCue cue,int direction);
bool audio_choose_effect_bank(SoundCue cue,unsigned choice);
bool audio_choose_global_effect_bank(unsigned bank);
void audio_cycle_effect_bank(int direction);
void audio_preview_cue(SoundCue cue);
unsigned audio_remote_speaker_level(void); /* 0–100 percent */
RemoteSampleStatus audio_remote_sample_status(void);
void audio_next_effect_bank(void);
void audio_next_remote_speaker(void);
bool audio_adjust_remote_speaker(int direction);
bool audio_set_remote_speaker_level(unsigned percent,bool persist);
void audio_remote_preview_hold(bool held);
void audio_remote_channel(int channel);
/* Settings-only sample destination; distinct from normal notification routing. */
void audio_remote_preview_channel(int channel);
/* Idempotent continuous low-volume cue while the rest cup is being held. */
void audio_rest_fill(bool active);
void audio_rest_mode(bool entering);
bool audio_shared_playback(void);
void audio_toggle_shared_playback(void);
void audio_suspend(void);
void audio_resume(void);
void audio_shutdown(void);
void audio_clip_mode(bool enabled,bool playing);
void audio_video_focus(bool enabled);
void audio_clip_reset(void);
bool audio_clip_ready(void);
unsigned audio_clip_pending(void);
size_t audio_clip_write(const int16_t *samples,size_t frames);


size_t audio_list_tracks(void);
bool audio_has_tracks(void);
bool audio_music_output_available(void);
bool audio_music_buffering(void);
bool audio_music_read_waiting(void);
unsigned audio_music_take_underruns(void);
unsigned audio_music_take_recoveries(void);
unsigned audio_music_take_callback_gaps(void);
const char *audio_library_id(size_t index); /* Empty ID is bundled audio, NULL is no item. */
const char *audio_library_name(size_t index);
const char *audio_track_label(const char *id);
bool audio_track_bundled(const char *id);
bool audio_library_builtin(size_t index);
bool audio_library_current(size_t index);
bool audio_library_select(size_t index);
bool audio_restore_system_music(void);
bool audio_has_hidden_system_music(void);
bool audio_library_remove(const char *id);
const char *audio_track(size_t i);
const char *audio_current(void);
bool audio_set_music(const char *name, bool off);

size_t audio_import_choices(void);
bool audio_import(size_t index);
int audio_level(unsigned kind);
bool audio_adjust(unsigned kind,int direction);
bool audio_set_level(unsigned kind,int percent,bool persist);
void audio_effect_audition(bool enabled);
bool audio_music_timeline(uint32_t *position_ms,uint32_t *duration_ms);
bool audio_music_seek(uint32_t position_ms);
unsigned audio_music_revision(void);

bool audio_paused_music(void);
bool audio_toggle_music(void);
bool audio_loop_music(void);
MusicOrder audio_music_order(void);
bool audio_cycle_music_order(int direction);
bool audio_set_music_order(MusicOrder order);
bool audio_music_tick(void);
bool audio_next_music_waiting(void);
bool audio_music_silenced(void);
void audio_toggle_music_loop(void);
void audio_toggle_music_silence(void);
bool audio_skip_track(int direction);
enum { AUDIO_SPECTRUM_BARS=8 };
const uint32_t *audio_music_art(bool rest,unsigned *width,unsigned *height);
const uint32_t *audio_music_art_full(unsigned *width,unsigned *height);
const uint32_t *audio_music_art_toast(unsigned *width,unsigned *height);
const char *audio_music_title(void);
const char *audio_music_artist(void);
bool audio_now_playing_enabled(void);
bool audio_set_now_playing_enabled(bool enabled);
const uint32_t *audio_preview_art(bool full,unsigned *width,unsigned *height);
void audio_update_preview_art(const char *path);
void audio_update_preview_art_revision(const char *path,uint64_t bytes,int64_t modified);
bool audio_music_art_pending(void);
bool audio_music_art_available(void);
/* Nonblocking completion of requested embedded-cover decoding. */
bool audio_cover_tick(void);
void audio_music_spectrum(unsigned levels[AUDIO_SPECTRUM_BARS]);

#include "music_picker.h"
size_t audio_picker_open(void);
size_t audio_picker_count(void);
const char *audio_picker_folder(void);
const char *audio_picker_name(size_t index);
MusicPickerKind audio_picker_kind(size_t index);
bool audio_picker_go_up(void);
bool audio_picker_has_parent(void);
bool audio_picker_enter(size_t index);
const char *audio_picker_supported_formats(void);
bool audio_picker_start_import(size_t index);
/* Rockola plays an SD source temporarily and restores the exact library state. */
bool audio_rockola_select(size_t index);
bool audio_rockola_start(size_t index);
bool audio_rockola_active(void);
bool audio_rockola_builtin_active(void);
size_t audio_rockola_count(void);
bool audio_rockola_is_builtin(size_t index);
bool audio_rockola_current(size_t index);
const char *audio_rockola_name(size_t index);
MusicPickerKind audio_rockola_kind(size_t index);
bool audio_rockola_enter(size_t index);
enum { AUDIO_ROCKOLA_FAVORITE=1, AUDIO_ROCKOLA_EXCLUDED=2 };
unsigned audio_rockola_flags(size_t index);
bool audio_rockola_toggle_rule(size_t index,unsigned flag);
void audio_rockola_stop(void);
bool audio_picker_busy(void);
/* Classify an import before audio_picker_tick commits it, even after page changes. */
bool audio_picker_rockola_pending(void);
bool audio_picker_rockola_automatic(void);
/* Read-only folder scan: 1 published, -1 failed, -2 cancelled, 0 unchanged. */
bool audio_picker_scanning(void);
int audio_picker_scan_tick(void);
void audio_picker_cancel(void);
int audio_picker_tick(void); /* 1 imported, -1 failed, -2 cancelled, 0 unchanged */
