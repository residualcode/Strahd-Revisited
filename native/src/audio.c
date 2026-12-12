#include "audio.h"
#include "music.h"
#include "roland.h"

#include <SDL3/SDL.h>
#include <string.h>

enum { MAX_SAMPLE_BYTES = 1024*1024 };

static unsigned le16(const uint8_t *p) { return p[0] | (unsigned)p[1] << 8; }
static uint32_t le24(const uint8_t *p) { return le16(p) | (uint32_t)p[2] << 16; }
static uint32_t le32(const uint8_t *p) { return le24(p) | (uint32_t)p[3] << 24; }

static bool entry_payload(const uint8_t *entry, size_t size, unsigned type, size_t limit,
                          const uint8_t **bytes, size_t *length) {
    if (size < 9 || size-9 > limit || entry[0] != 'E' || entry[1] != 'H' || entry[2] != type
        || le32(entry+5) != size-9) return false;
    *bytes = entry+9;
    *length = size-9;
    return true;
}

bool audio_decode(const uint8_t *entry, size_t size, AudioSample *sample) {
    const uint8_t *voc;
    size_t length;
    if (!entry_payload(entry, size, 4, MAX_SAMPLE_BYTES, &voc, &length)
        || length < 27 || memcmp(voc, "Creative Voice File\x1a", 20)) return false;
    unsigned version = le16(voc+22);
    if (le16(voc+24) != ((~version+0x1234u) & 0xffff)) return false;
    size_t at = le16(voc+20);
    if (at < 26 || at >= length) return false;
    AudioSample next = {0};
    while (at < length) {
        unsigned kind = voc[at++];
        if (!kind) {
            /* A few installed entries pad their terminator with three zero bytes. */
            if (!next.count || length-at > 3) return false;
            while (at < length) if (voc[at++]) return false;
            *sample = next;
            return true;
        }
        if (length-at < 3 || next.count == AUDIO_SPANS) return false;
        size_t bytes = le24(voc+at);
        at += 3;
        if (bytes > length-at) return false;
        const uint8_t *block = voc+at;
        unsigned skip = 0, rate = next.rate;
        if (kind == 1) {
            if (bytes < 2 || block[1]) return false;
            rate = 1000000u/(256u-block[0]);
            skip = 2;
        } else if (kind == 9) {
            if (bytes < 12 || block[4] != 8 || block[5] != 1 || le16(block+6)) return false;
            rate = le32(block);
            skip = 12;
        } else if (kind != 2 || !next.count) return false;
        if (rate < 4000 || rate > 48000 || (next.count && rate != next.rate) || bytes == skip)
            return false;
        next.rate = rate;
        next.spans[next.count++] = (AudioSpan){block+skip, bytes-skip};
        next.frames += bytes-skip;
        at += bytes;
    }
    return false;
}

bool audio_sample(const GameData *game, unsigned id, AudioSample *sample) {
    const uint8_t *entry;
    size_t size;
    return gd_entry(&game->resources[6], id, &entry, &size) && audio_decode(entry, size, sample);
}

bool audio_music_sequences(const GameData *game, unsigned id, unsigned *sequences) {
    XmidiSequence first;
    return xmidi_load(game, id, 0, &first, sequences);
}

void audio_configure(Audio *audio, bool enabled, unsigned effects) {
    *audio = (Audio){
        .enabled = enabled, .effects_volume = effects > 100 ? 100 : effects,
        .music_volume = 100, .music_track = AUDIO_NO_TRACK
    };
}

bool audio_configure_music(Audio *audio, const GameData *game, MusicBackend backend,
                           const char *rom_dir, const char *library, char *error, size_t error_size) {
    audio_stop(audio);
    fm_destroy(audio->music);
    roland_destroy(audio->roland);
    audio->music = NULL;
    audio->roland = NULL;
    audio->music_unavailable = false;
    if (!audio->enabled || backend == MUSIC_ADLIB) return true;
    if (!game->roland_music_offset || game->roland_music_offset >= game->resources[5].count) {
        snprintf(error, error_size, "The original data has no compatible Roland score bank");
        return false;
    }
    audio->roland = roland_create(&game->original, backend == MUSIC_CM32L, rom_dir, library,
                                 AUDIO_RATE, error, error_size);
    return audio->roland != NULL;
}

bool audio_open(Audio *audio) {
    if (!audio->enabled || audio->stream) return true;
    if (!SDL_InitSubSystem(SDL_INIT_AUDIO)) { audio->enabled = false; return false; }
    audio->device_initialized = true;
    const SDL_AudioSpec format = {SDL_AUDIO_S16, 1, AUDIO_RATE};
    audio->stream = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &format, NULL, NULL);
    if (audio->stream && SDL_ResumeAudioStreamDevice(audio->stream)) return true;
    audio_close(audio);
    return false;
}

static bool music_playing(const Audio *audio) {
    if (audio->music_track == AUDIO_NO_TRACK) return false;
    return audio->roland ? roland_active(audio->roland) : fm_active(audio->music);
}

static void discard_queue(Audio *audio) {
    if (audio->stream) SDL_ClearAudioStream(audio->stream);
    audio->needs_flush = false;
}

void audio_clear(Audio *audio) {
    memset(audio->requests, 0, sizeof(audio->requests));
    audio->voice = (AudioSample){0};
    if (!music_playing(audio)) discard_queue(audio);
}

void audio_stop(Audio *audio) {
    audio->music_track = AUDIO_NO_TRACK;
    audio_clear(audio);
}

void audio_close(Audio *audio) {
    if (audio->stream) SDL_DestroyAudioStream(audio->stream);
    audio->stream = NULL;
    if (audio->device_initialized) SDL_QuitSubSystem(SDL_INIT_AUDIO);
    audio->device_initialized = audio->enabled = false;
    fm_destroy(audio->music);
    audio->music = NULL;
    roland_destroy(audio->roland);
    audio->roland = NULL;
    audio_clear(audio);
}

void audio_mute_effects(Audio *audio, bool mute) {
    audio->effects_muted = mute;
    if (mute) audio_clear(audio);
}

bool audio_select_sequence(Audio *audio, const GameData *game, unsigned track, unsigned index) {
    if (!audio->enabled || (audio->music_track == track && audio->music_sequence == index)) return false;
    XmidiSequence sequence;
    discard_queue(audio);
    audio->music_fade = 0; /* CODE.2 requests a 2,500 ms rise for a new area sequence. */
    if (audio->roland) {
        if (track < game->roland_music_offset
            && xmidi_load(game, track+game->roland_music_offset, index, &sequence, NULL)
            && roland_start(audio->roland, sequence)) {
            audio->music_track = track;
            audio->music_sequence = index;
            return true;
        }
        fprintf(stderr, "Cannot play Roland score %u. Falling back to AdLib music.\n", track);
        roland_destroy(audio->roland);
        audio->roland = NULL;
    }
    if (!xmidi_load(game, track, index, &sequence, NULL)) {
        audio->music_track = AUDIO_NO_TRACK;
        return false;
    }
    audio->music_track = track;
    audio->music_sequence = index;
    if (!audio->music && !audio->music_unavailable) {
        audio->music = fm_create(game, AUDIO_RATE);
        audio->music_unavailable = !audio->music;
    }
    if (audio->music) fm_start(audio->music, sequence);
    return true;
}

bool audio_select_music(Audio *audio, const GameData *game, unsigned track) {
    return audio_select_sequence(audio, game, track, 1);
}

bool audio_play_clip(Audio *audio, const uint8_t *entry, size_t size) {
    if (!audio->enabled || audio->effects_muted || !audio->effects_volume
        || !audio_decode(entry, size, &audio->voice)) return false;
    if (!music_playing(audio)) discard_queue(audio);
    audio->position = audio->span = 0;
    audio->voice_volume = 255;
    return true;
}

void audio_request(Audio *audio, unsigned id, unsigned volume, unsigned lane, unsigned priority) {
    if (!audio->enabled || audio->effects_muted || !audio->effects_volume || lane >= 2 || volume > 255) return;
    AudioRequest *request = &audio->requests[lane];
    /* The original lets a newer equal-priority request replace this lane. */
    if (!request->pending || request->priority >= priority)
        *request = (AudioRequest){id, volume, priority, true};
}

bool audio_door_request(unsigned texture, unsigned distance, unsigned *offset, unsigned *volume) {
    static const struct { unsigned texture, offset; } samples[] = {
        {405,14}, {32,15}, {156,15}, {281,16}, {304,16}, {46,17}, {60,17}, {181,17}, {183,17},
        {235,17}, {240,17}, {460,17}, {290,17}, {403,17}, {450,17}, {452,17}, {454,17},
        {456,17}, {458,17}, {308,18}, {359,18}, {418,18}, {36,19}, {131,19}, {135,19},
        {207,19}, {265,19}, {267,19}, {319,19}, {401,19}, {185,21}, {187,21}, {213,21}, {253,21}
    };
    if (distance >= 8) return false;
    *offset = 14;
    for (unsigned i = 0; i < sizeof(samples)/sizeof(*samples); ++i) {
        if (samples[i].texture != texture) continue;
        *offset = samples[i].offset;
        break;
    }
    *volume = ((64-8*distance)*255+32)/64;
    return true;
}

unsigned audio_switch_offset(unsigned texture) {
    /* C+0x21153 uses the first material table at the switch's cell. */
    switch (texture) {
    case 209: case 361: case 576: return 4;
    case 343: case 382: case 393: case 445: return 5;
    default: return 3;
    }
}

bool audio_commit(Audio *audio, const GameData *game, unsigned *selected) {
    const AudioRequest *first = &audio->requests[0], *second = &audio->requests[1];
    if (!first->pending && !second->pending) return false;
    AudioRequest best = second->pending && (!first->pending || second->priority <= first->priority)
        ? *second : *first;
    memset(audio->requests, 0, sizeof(audio->requests));
    if (!audio_sample(game, best.id, &audio->voice)) return false;
    audio->position = audio->span = 0;
    audio->voice_volume = best.volume;
    *selected = best.id;
    return true;
}

size_t audio_mix(Audio *audio, int16_t *pcm, size_t frames) {
    AudioSample *voice = &audio->voice;
    size_t produced = 0;
    while (produced < frames && audio->span < voice->count) {
        const AudioSpan *span = &voice->spans[audio->span];
        size_t index = (size_t)(audio->position / AUDIO_RATE);
        if (index >= span->frames) {
            audio->position -= (uint64_t)span->frames*AUDIO_RATE;
            ++audio->span;
            continue;
        }
        int first = span->pcm[index], second = first;
        if (index+1 < span->frames) second = span->pcm[index+1];
        else if (audio->span+1 < voice->count) second = voice->spans[audio->span+1].pcm[0];
        int fraction = (int)(audio->position % AUDIO_RATE);
        int value = ((first-128)*256) + (second-first)*256*fraction/AUDIO_RATE;
        value = value*(int)audio->effects_volume*(int)audio->voice_volume/(100*255);
        pcm[produced++] = (int16_t)value;
        audio->position += voice->rate;
    }
    return produced;
}

size_t audio_render(Audio *audio, int16_t *pcm, size_t frames) {
    size_t produced = 0;
    while (produced < frames) {
        size_t count = frames-produced < AUDIO_CHUNK ? frames-produced : AUDIO_CHUNK;
        int16_t *output = pcm+produced;
        size_t effects = audio_mix(audio, output, count);
        int16_t music[AUDIO_CHUNK];
        size_t score = 0;
        if (music_playing(audio))
            score = audio->roland ? roland_render(audio->roland, music, count) : fm_render(audio->music, music, count);
        for (size_t i = 0; i < score; ++i) {
            int dry = i < effects ? output[i] : 0;
            int wet = audio->music_muted ? 0 : music[i]*(int)audio->music_volume/100;
            if (audio->music_fade < AUDIO_MUSIC_FADE)
                wet = wet*(int)audio->music_fade++/AUDIO_MUSIC_FADE;
            output[i] = (int16_t)((3*dry+wet)/4);
        }
        size_t rendered = effects > score ? effects : score;
        produced += rendered;
        if (rendered < count) break;
    }
    return produced;
}

bool audio_pump(Audio *audio, const GameData *game) {
    if (!audio->stream) return true;
    unsigned selected;
    if (audio_commit(audio, game, &selected) && !music_playing(audio)) {
        if (!SDL_ClearAudioStream(audio->stream)) return false;
        audio->needs_flush = false;
    }
    int bytes = SDL_GetAudioStreamQueued(audio->stream);
    if (bytes < 0) return false;
    int16_t pcm[AUDIO_CHUNK];
    while (bytes <= (AUDIO_QUEUE-AUDIO_CHUNK)*(int)sizeof(*pcm)) {
        size_t frames = audio_render(audio, pcm, AUDIO_CHUNK);
        int count = (int)(frames*sizeof(*pcm));
        if (count && !SDL_PutAudioStreamData(audio->stream, pcm, count)) return false;
        if (count) audio->needs_flush = true;
        bytes += count;
        if (frames < AUDIO_CHUNK) {
            audio->voice = (AudioSample){0};
            if (!audio->needs_flush) break;
            audio->needs_flush = false;
            /* The device converter can otherwise retain the final samples. */
            return SDL_FlushAudioStream(audio->stream);
        }
    }
    return true;
}
