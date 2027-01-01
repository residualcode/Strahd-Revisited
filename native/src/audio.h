#ifndef STRAHD_AUDIO_H
#define STRAHD_AUDIO_H

#include "game_data.h"

struct SDL_AudioStream;
struct FmMusic;
struct RolandMusic;

enum { AUDIO_RATE = 22050, AUDIO_SPANS = 8, AUDIO_CHUNK = 256, AUDIO_NORMAL_QUEUE = 4*AUDIO_CHUNK, AUDIO_QUEUE = 8*AUDIO_CHUNK };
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
    int pan;
    unsigned follow; /* Deferred impact ID plus one, zero for single effects. */
    const char *source; /* Static label, never a path or a borrowed asset. */
} AudioRequest;

/* Optional caller-owned diagnostic storage. No file I/O or callbacks in
   dispatch. Frame counts describe generated PCM, not device latency. */
typedef enum {
    SOUND_REQUEST, SOUND_REJECT, SOUND_COMMIT, SOUND_INVALID, SOUND_CLEAR,
    SOUND_MUSIC, SOUND_RETAIN, SOUND_STOP, SOUND_CLIP, SOUND_CONTROL
} SoundAction;

typedef struct {
    uint64_t tick, frame;
    SoundAction action;
    unsigned track, sequence, lane;
    AudioRequest request;
} SoundEvent;

typedef struct {
    SoundEvent *events;
    size_t count, capacity, dropped;
    const uint64_t *tick;
    uint64_t frame;
} AudioTrace;

typedef struct {
    struct SDL_AudioStream *stream;
    struct FmMusic *music, *reserve; /* One paused exploration synth while fighting. */
    bool suspended;
    unsigned gain, tempo;
    struct RolandMusic *roland;
    bool device_initialized, enabled, effects_muted, music_muted, music_unavailable, needs_flush;
    /* Environmental op 6 lives on the main thread only. */
    uint64_t score_deadline;
    unsigned score_target, score_remaining;
    unsigned effects_volume, music_volume, music_track, music_sequence, music_fade;
    AudioTrace *trace;
    AudioRequest requests[2];
    AudioSample voice;
    uint8_t *speech; /* The compressed media entry backing the current speech spans. */
    uint64_t position; /* Source position in units of 1/AUDIO_RATE of a source frame. */
    unsigned span, voice_volume, follow;
    unsigned queue_extra, stable_samples; /* Temporary headroom after a late music pump. */
    unsigned stereo_width; /* Configure 0..100 before opening the device. */
    bool enhanced;
    int voice_pan;
    /* Optional outdoor ambience, mixed independently of the DOS voice. */
    int16_t *rain;
    size_t rain_count, rain_cursor;
    float rain_target, rain_gain;
    struct Bell {
        int16_t *samples;
        size_t count, remaining;
        unsigned ticks, tails;
        float mechanism;
        bool detent;
        float gain, pan, filter, low;
        float target, direction, cutoff;
    } bell;
    /* Borrowed RES6 spans, independent of dialogue and combat voices. */
    struct Thunder {
        AudioSample roll;
        uint64_t position;
        unsigned span, delay, gain;
        bool active, triggered;
    } thunder;
} Audio;

bool audio_decode(const uint8_t *entry, size_t size, AudioSample *sample);
bool audio_sample(const GameData *game, unsigned id, AudioSample *sample);
bool audio_music_sequences(const GameData *game, unsigned id, unsigned *sequences);

void audio_configure(Audio *audio, bool enabled, unsigned effects);
/* Replace the music backend while retaining the existing audio stream. */
bool audio_configure_music(Audio *audio, const GameData *game, MusicBackend backend,
                           const char *rom_dir, const char *library, char *error, size_t error_size);
bool audio_open(Audio *audio);
void audio_load_bell(Audio *audio, const char *base, const char *executable);
void audio_load_rain(Audio *audio, const char *base, const char *executable);
void audio_close(Audio *audio);
void audio_clear(Audio *audio);
void audio_stop(Audio *audio);
void audio_mute_effects(Audio *audio, bool mute);
void audio_controls(Audio *audio, unsigned gain, unsigned tempo);
void audio_proximity(Audio *audio, const GameData *game, unsigned distance);
bool audio_defer_score(Audio *audio, unsigned track);
bool audio_select_music(Audio *audio, const GameData *game, unsigned track);
bool audio_select_sequence(Audio *audio, const GameData *game, unsigned track, unsigned sequence);
void audio_cancel_speech(Audio *audio);
bool audio_speech(Audio *audio, const GameData *game, unsigned id);
bool audio_play_clip(Audio *audio, const uint8_t *entry, size_t size);
void audio_profile(Audio *audio, bool enhanced);
void audio_direction(Audio *audio, const char *source, unsigned id, unsigned volume, unsigned priority, int pan);
size_t audio_stereo(Audio *audio, int16_t *pcm, size_t frames);
void audio_event(Audio *audio, const char *source, unsigned id, unsigned volume, unsigned lane, unsigned priority);
void audio_request(Audio *audio, unsigned id, unsigned volume, unsigned lane, unsigned priority);
bool audio_door_request(unsigned texture, unsigned distance, unsigned *offset, unsigned *volume);
unsigned audio_switch_offset(unsigned texture);
bool audio_commit(Audio *audio, const GameData *game, unsigned *selected);
size_t audio_mix(Audio *audio, int16_t *pcm, size_t frames);
size_t audio_render(Audio *audio, int16_t *pcm, size_t frames);
bool audio_pump(Audio *audio, const GameData *game);

#endif
