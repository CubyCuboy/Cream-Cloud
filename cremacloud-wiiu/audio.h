#pragma once
#include <stdbool.h>
#include <stddef.h>

typedef enum { SOUND_KEY, SOUND_MOVE, SOUND_ACCEPT, SOUND_BACK, SOUND_START,
               SOUND_SUCCESS, SOUND_ERROR, SOUND_OPEN, SOUND_TAB, SOUND_MARK, SOUND_UNMARK,
               SOUND_SEARCH, SOUND_RESULTS, SOUND_PROFILE, SOUND_DISCONNECT, SOUND_CUE_COUNT } SoundCue;
void audio_init(const char *sd_mount);
void audio_play(SoundCue cue);
void audio_suspend(void);
void audio_resume(void);
void audio_shutdown(void);


size_t audio_list_tracks(void);
const char *audio_track(size_t i);
const char *audio_current(void);
bool audio_set_music(const char *name, bool off);

size_t audio_import_choices(void);
bool audio_import(size_t index);
int audio_level(unsigned kind);
bool audio_adjust(unsigned kind,int direction);

bool audio_paused_music(void);
bool audio_toggle_music(void);
bool audio_skip_track(int direction);
