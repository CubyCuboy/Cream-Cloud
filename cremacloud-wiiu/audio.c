#include "audio.h"
#include <SDL.h>
#include <stdio.h>
#include <stdbool.h>
#include <dirent.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#define DR_MP3_IMPLEMENTATION
#define DR_MP3_NO_SIMD
#include "dr_mp3.h"
#include "audio_samples.inc"

enum { MUSIC_BUFFER = 32768 };
static SDL_AudioDeviceID device;
static FILE *music;
static Uint8 music_buffer[MUSIC_BUFFER];
static size_t music_cursor, music_bytes;
static Sint16 music_left, music_right;
static bool music_ready;
static unsigned phase;
static drmp3 *decoder;
static Sint16 decoded[2048];
static size_t decoded_index, decoded_count;
static unsigned music_rate = 24000;
static bool muted;
static char mount_path[192], selected_track[160], choices[32][160];
static size_t choice_count;

static void audio_path(char path[440], const char *file)
{
    snprintf(path, 440, "%s/wiiu/apps/cremacloud/%s", mount_path, file);
}
static const Uint8 *effect;
static unsigned effect_length, effect_position, effect_step;
static bool alternate[SOUND_CUE_COUNT];
static const struct { const Uint8 *data; unsigned size; } clips[] = {
    {click_0, sizeof(click_0)}, {click_1, sizeof(click_1)}, {click_2, sizeof(click_2)},
    {click_3, sizeof(click_3)}, {click_4, sizeof(click_4)}, {click_5, sizeof(click_5)},
    {click_6, sizeof(click_6)}
};

static const struct { unsigned clip, pitch; } cues[SOUND_CUE_COUNT] = {
    [SOUND_KEY] = {0, 276}, [SOUND_MOVE] = {1, 290}, [SOUND_ACCEPT] = {2, 256},
    [SOUND_BACK] = {3, 238}, [SOUND_START] = {4, 256}, [SOUND_SUCCESS] = {5, 256},
    [SOUND_ERROR] = {6, 234}, [SOUND_OPEN] = {2, 294}, [SOUND_TAB] = {3, 302},
    [SOUND_MARK] = {0, 326}, [SOUND_UNMARK] = {0, 210},
    [SOUND_SEARCH] = {4, 304}, [SOUND_RESULTS] = {5, 300}, [SOUND_PROFILE] = {2, 226},
    [SOUND_DISCONNECT] = {3, 187},
};

static Sint16 sample(const Uint8 *bytes)
{
    return (Sint16)(((Uint16)bytes[0] << 8) | bytes[1]);
}

static void read_music(void)
{
    music_left = music_right = 0;
    if (muted) return;
    if (decoder) {
        if (decoded_index >= decoded_count) {
            unsigned channels = decoder->channels;
            decoded_count = (size_t)drmp3_read_pcm_frames_s16(decoder, 2048 / channels, decoded) * channels;
            if (!decoded_count && drmp3_seek_to_pcm_frame(decoder, 0))
                decoded_count = (size_t)drmp3_read_pcm_frames_s16(decoder, 2048 / channels, decoded) * channels;
            decoded_index = 0;
        }
        if (decoded_index < decoded_count) {
            music_left = decoded[decoded_index++];
            music_right = decoder->channels == 2 ? decoded[decoded_index++] : music_left;
        }
        return;
    }
    if (!music) return;
    if (music_cursor + 4 > music_bytes) {
        music_bytes = fread(music_buffer, 1, sizeof(music_buffer), music);
        if (music_bytes < 4 && feof(music) && fseek(music, 0, SEEK_SET) == 0)
            music_bytes = fread(music_buffer, 1, sizeof(music_buffer), music);
        music_cursor = 0;
    }
    if (music_cursor + 4 <= music_bytes) {
        music_left = sample(music_buffer + music_cursor);
        music_right = sample(music_buffer + music_cursor + 2);
        music_cursor += 4;
    }
}

static int levels[3] = {100,100,100};
int audio_level(unsigned kind) { return levels[kind]; }

bool audio_adjust(unsigned kind,int direction)
{
    int next = levels[kind]+10*direction;
    if (next<0) next=0;
    if (next>100) next=100;
    if (device) SDL_LockAudioDevice(device);
    levels[kind]=next;
    if (device) SDL_UnlockAudioDevice(device);
    if (!mount_path[0]) return false;
    char path[440]; audio_path(path,"levels.cfg");
    FILE *file = fopen(path,"w");
    if (!file) return false;
    bool ok = fprintf(file,"%d %d %d",levels[0],levels[1],levels[2])>0;
    return fclose(file)==0 && ok;
}

static Sint16 mixed_sample(int cue,int music_sample)
{
    int value = cue*levels[1]/100 + music_sample*levels[0]/400;
    return (Sint16)(value>32767 ? 32767 : value < -32768 ? -32768 : value);
}

static void mix(void *context, Uint8 *buffer, int bytes)
{
    (void)context;
    SDL_memset(buffer, 0, (size_t)bytes);
    Sint16 *out = (Sint16 *)buffer;
    for (int frame = 0; frame < bytes / 4; ++frame) {
        if (!music_ready) {
            read_music();
            music_ready = true;
        }
        int cue = 0;
        if (effect_position < effect_length) {
            cue = sample(effect + (effect_position >> 8) * 2);
            effect_position += effect_step;
        }
        *out++ = mixed_sample(cue,music_left);
        *out++ = mixed_sample(cue,music_right);
        phase += music_rate;
        while (phase >= 48000) {
            phase -= 48000;
            read_music();
        }
    }
}

static size_t list_tracks(bool external)
{
    choice_count = 0;
    if (!mount_path[0]) return 0;
    char path[440];
    if (external) snprintf(path,sizeof(path),"%s/",mount_path);
    else audio_path(path, "music");
    DIR *dir = opendir(path);
    if (!dir) return 0;
    struct dirent *entry;
    while (choice_count < 32 && (entry = readdir(dir))) {
        size_t len = strlen(entry->d_name);
        if (len > 4 && len < sizeof(choices[0]) && !strcasecmp(entry->d_name + len - 4, ".mp3"))
            memcpy(choices[choice_count++], entry->d_name, len + 1);
    }
    closedir(dir);
    return choice_count;
}

size_t audio_list_tracks(void) { return list_tracks(false); }
size_t audio_import_choices(void) { return list_tracks(true); }

bool audio_import(size_t index)
{
    if (index >= choice_count) return false;
    char source[440],dest[440],part[448],relative[180];
    snprintf(source,sizeof(source),"%s/%s",mount_path,choices[index]);
    snprintf(relative,sizeof(relative),"music/%s",choices[index]);
    audio_path(dest,relative);
    struct stat st;
    if (!stat(dest,&st)) return false;
    snprintf(part,sizeof(part),"%s.part",dest);
    FILE *in=fopen(source,"rb");
    if (!in) return false;
    FILE *out=fopen(part,"wb");
    if (!out) { fclose(in); return false; }
    char block[8192]; size_t n; bool ok=true;
    while ((n=fread(block,1,sizeof(block),in))>0)
        if (fwrite(block,1,n,out)!=n) { ok=false; break; }
    ok = !ferror(in) && ok;
    fclose(in);
    if (fclose(out) || !ok || rename(part,dest)) { remove(part); return false; }
    return true;
}

const char *audio_track(size_t i) { return i < choice_count ? choices[i] : ""; }
const char *audio_current(void) { return selected_track[0] ? selected_track : "Coffee Time"; }

static bool select_music(const char *name, bool off, bool persist)
{
    char path[440];
    drmp3 *next = NULL;
    FILE *built_in = NULL;
    if (!off && name && *name) {
        if (!mount_path[0] || strpbrk(name, "/\\:\r\n") || strlen(name) >= sizeof(selected_track)) return false;
        char relative[190];
        snprintf(relative, sizeof(relative), "music/%s", name);
        audio_path(path, relative);
        next = calloc(1, sizeof(*next));
        if (!next || !drmp3_init_file(next, path, NULL)) {
            free(next);
            return false;
        }
    } else if (!off) {
        built_in = fopen("fs:/vol/content/background.pcm", "rb");
        if (!built_in && mount_path[0]) {
            audio_path(path, "background.pcm");
            built_in = fopen(path, "rb");
        }
        if (!built_in) return false;
    }
    if (device) SDL_LockAudioDevice(device);
    drmp3 *old = decoder;
    FILE *old_music = music;
    decoder = next;
    music = built_in;
    muted = off;
    music_rate = next ? next->sampleRate : 24000;
    music_cursor = music_bytes = decoded_index = decoded_count = phase = 0;
    music_ready = false;
    snprintf(selected_track, sizeof(selected_track), "%s", name ? name : "");
    if (device) SDL_UnlockAudioDevice(device);
    if (old) {
        drmp3_uninit(old);
        free(old);
    }
    if (old_music) fclose(old_music);
    if (persist && mount_path[0]) {
        audio_path(path, "music.cfg");
        FILE *prefs = fopen(path, "w");
        if (prefs) {
            fprintf(prefs, "%s\n", off ? "-" : selected_track);
            fclose(prefs);
        }
    }
    return true;
}

bool audio_set_music(const char *name, bool off) { return select_music(name, off, true); }

bool audio_paused_music(void) { return muted; }

bool audio_toggle_music(void)
{
    if (!music && !decoder) return select_music(NULL,false,true);
    if (device) SDL_LockAudioDevice(device);
    muted = !muted;
    if (device) SDL_UnlockAudioDevice(device);
    char path[440];
    if (!mount_path[0]) return false;
    audio_path(path,"music.cfg");
    FILE *prefs=fopen(path,"w");
    if (!prefs) return false;
    bool written=fprintf(prefs,"%s%s\n",muted ? "-:" : "",selected_track)>=0;
    return fclose(prefs)==0 && written;
}

bool audio_skip_track(int direction)
{
    size_t current=0, count=choice_count+1;
    for (size_t i=0;i<choice_count;++i)
        if (!strcmp(selected_track,choices[i])) { current=i+1; break; }
    size_t next=(current+(direction<0 ? count-1 : 1))%count;
    return select_music(next ? choices[next-1] : NULL,false,true);
}

void audio_init(const char *sd_mount)
{
    if (SDL_InitSubSystem(SDL_INIT_AUDIO) != 0) return;
    if (sd_mount) {
        snprintf(mount_path, sizeof(mount_path), "%s", sd_mount);
        char folder[440];
        audio_path(folder, "");
        size_t n = strlen(folder);
        if (n) folder[n - 1] = 0;
        mkdir(folder, 0777);
        audio_path(folder, "music");
        mkdir(folder, 0777);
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
        audio_path(path, "music.cfg");
        FILE *prefs = fopen(path, "r");
        if (prefs) {
            if (fgets(preference, sizeof(preference), prefs)) {
                preference[strcspn(preference, "\r\n")] = 0;
                bool paused = !strcmp(preference,"-") || !strncmp(preference,"-:",2);
                const char *track = !strncmp(preference,"-:",2) ? preference+2 : paused ? "" : preference;
                loaded = select_music(track,false,false);
                if (loaded) muted=paused;
            }
            fclose(prefs);
        }
    }
    if (!loaded) select_music(NULL, false, false);
    SDL_AudioSpec desired = { .freq = 48000, .format = AUDIO_S16SYS, .channels = 2,
                              .samples = 1024, .callback = mix };
    device = SDL_OpenAudioDevice(NULL, 0, &desired, NULL, 0);
    if (device) SDL_PauseAudioDevice(device, 0);
}

void audio_play(SoundCue cue)
{
    if (!device || (unsigned)cue >= SOUND_CUE_COUNT) return;
    SDL_LockAudioDevice(device);
    const bool quiet = cue == SOUND_KEY || cue == SOUND_MOVE;
    if (!quiet || effect_position >= effect_length || effect_length - effect_position <= (2880u << 8)) {
        unsigned clip = cues[cue].clip;
        effect = clips[clip].data;
        effect_length = (clips[clip].size / 2) << 8;
        effect_position = 0;
        alternate[cue] = !alternate[cue];
        effect_step = cues[cue].pitch + (quiet && alternate[cue] ? 18 : 0);
    }
    SDL_UnlockAudioDevice(device);
}

void audio_suspend(void)
{
    if (!device) return;
    SDL_PauseAudioDevice(device, 1);
    SDL_LockAudioDevice(device);
    effect_length = effect_position = 0;
    SDL_UnlockAudioDevice(device);
}

void audio_resume(void)
{
    if (device) SDL_PauseAudioDevice(device, 0);
}

void audio_shutdown(void)
{
    if (device) SDL_CloseAudioDevice(device);
    if (music) fclose(music);
    if (decoder) { drmp3_uninit(decoder); free(decoder); }
    SDL_QuitSubSystem(SDL_INIT_AUDIO);
}
