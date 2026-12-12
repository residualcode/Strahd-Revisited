#ifndef STRAHD_AUDIO_H
#define STRAHD_AUDIO_H

#include "game_data.h"

struct SDL_AudioStream;
struct FmMusic;
struct RolandMusic;

enum { AUDIO_RATE = 22050, AUDIO_SPANS = 8, AUDIO_CHUNK = 256, AUDIO_QUEUE = 4*AUDIO_CHUNK };
enum { AUDIO_MUSIC_FADE = AUDIO_RATE*5/2 };
enum { AUDIO_NO_TRACK = UINT16_MAX };
typedef enum { MUSIC_ADLIB, MUSIC_MT32, MUSIC_CM32L } MusicBackend;
typedef struct {
    const uint8_t *pcm;
    size_t frames;
} AudioSpan;

typedef struct {
    AudioSpan spans[AUDIO_SPANS];
    unsigned count, rate;
    size_t frames;
} AudioSample;

typedef struct {
    unsigned id, volume, priority;
    bool pending;
} AudioRequest;

typedef struct {
    struct SDL_AudioStream *stream;
    struct FmMusic *music;
    struct RolandMusic *roland;
    bool device_initialized, enabled, effects_muted, music_muted, music_unavailable, needs_flush;
    unsigned effects_volume, music_volume, music_track, music_sequence, music_fade;
    AudioRequest requests[2];
    AudioSample voice;
    uint64_t position; /* Source position in units of 1/AUDIO_RATE of a source frame. */
    unsigned span, voice_volume;
} Audio;

bool audio_decode(const uint8_t *entry, size_t size, AudioSample *sample);
bool audio_sample(const GameData *game, unsigned id, AudioSample *sample);
bool audio_music_sequences(const GameData *game, unsigned id, unsigned *sequences);

void audio_configure(Audio *audio, bool enabled, unsigned effects);
/* Replace the music backend while retaining the existing audio stream. */
bool audio_configure_music(Audio *audio, const GameData *game, MusicBackend backend,
                           const char *rom_dir, const char *library, char *error, size_t error_size);
bool audio_open(Audio *audio);
void audio_close(Audio *audio);
void audio_clear(Audio *audio);
void audio_stop(Audio *audio);
void audio_mute_effects(Audio *audio, bool mute);
bool audio_select_music(Audio *audio, const GameData *game, unsigned track);
bool audio_select_sequence(Audio *audio, const GameData *game, unsigned track, unsigned sequence);
bool audio_play_clip(Audio *audio, const uint8_t *entry, size_t size);
void audio_request(Audio *audio, unsigned id, unsigned volume, unsigned lane, unsigned priority);
bool audio_door_request(unsigned texture, unsigned distance, unsigned *offset, unsigned *volume);
unsigned audio_switch_offset(unsigned texture);
bool audio_commit(Audio *audio, const GameData *game, unsigned *selected);
size_t audio_mix(Audio *audio, int16_t *pcm, size_t frames);
size_t audio_render(Audio *audio, int16_t *pcm, size_t frames);
bool audio_pump(Audio *audio, const GameData *game);

#endif
