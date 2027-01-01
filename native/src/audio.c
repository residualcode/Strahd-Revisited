#include "audio.h"
#include "music.h"
#include "roland.h"

#include <SDL3/SDL.h>
#include <string.h>
#include <stdlib.h>

enum { MAX_SAMPLE_BYTES = 1024*1024 };

static void record(Audio *audio, SoundAction action, unsigned lane, AudioRequest request) {
    AudioTrace *trace = audio->trace;
    if (!trace) return;
    if (trace->count >= trace->capacity) { ++trace->dropped; return; }
    trace->events[trace->count++] = (SoundEvent){
        trace->tick ? *trace->tick : 0, trace->frame, action,
        audio->music_track, audio->music_sequence, lane, request
    };
}

static unsigned le16(const uint8_t *p) { return p[0] | (unsigned)p[1] << 8; }
static uint32_t le24(const uint8_t *p) { return le16(p) | (uint32_t)p[2] << 16; }
static uint32_t le32(const uint8_t *p) { return le24(p) | (uint32_t)p[3] << 24; }

static bool entry_payload(const uint8_t *entry, size_t size, unsigned type, size_t limit,
                          const uint8_t **bytes, size_t *length) {
    if (!entry || size < 9 || size-9 > limit || entry[0] != 'E' || entry[1] != 'H' || entry[2] != type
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

/* Menzoberranzan RES6 and RES10 share unsigned mono EH4 samples.
   The 11025 Hz rate follows the research previews. */
static bool men_sample(const uint8_t *entry,size_t size,AudioSample *sample) {
    const uint8_t *pcm;
    size_t n;
    if (!entry_payload(entry,size,4,MAX_SAMPLE_BYTES,&pcm,&n) || !n) return false;
    *sample=(AudioSample){.spans={{pcm,n}},.count=1,.rate=11025,.frames=n};
    return true;
}

bool audio_sample(const GameData *game, unsigned id, AudioSample *sample) {
    const uint8_t *entry;
    size_t size;
    if (!gd_entry(&game->resources[6], id, &entry, &size)) return false;
    if (game->game_id==GD_MENZOBERRANZAN) return men_sample(entry,size,sample);
    return audio_decode(entry, size, sample);
}

bool audio_music_sequences(const GameData *game, unsigned id, unsigned *sequences) {
    XmidiSequence first;
    return xmidi_load(game, id, 0, &first, sequences);
}

void audio_configure(Audio *audio, bool enabled, unsigned effects) {
    *audio = (Audio){
        .enabled = enabled, .effects_volume = effects > 100 ? 100 : effects,
        .gain = 100, .tempo = 100, .music_volume = 100, .music_track = AUDIO_NO_TRACK
    };
}

bool audio_configure_music(Audio *audio, const GameData *game, MusicBackend backend,
                           const char *rom_dir, const char *library, char *error, size_t error_size) {
    audio_stop(audio);
    fm_destroy(audio->reserve);
    audio->reserve = NULL;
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
    const SDL_AudioSpec format = {SDL_AUDIO_S16, audio->stereo_width ? 2 : 1, AUDIO_RATE};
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
    /* During a toll the short device queue also owns part of its decay.
       Drain those samples on a door or track change instead of cutting a
       hole in the waveform. Load, mute and profile resets cancel it first. */
    if (audio->bell.remaining) return;
    audio->queue_extra = audio->stable_samples = 0;
    if (audio->stream) SDL_ClearAudioStream(audio->stream);
    audio->needs_flush = false;
}

void audio_profile(Audio *audio, bool enhanced) {
    if (audio->enhanced == enhanced) return;
    audio->bell.remaining=0;
    audio->bell.ticks=0;
    if (audio->stereo_width) discard_queue(audio);
    audio->enhanced = enhanced;
    audio->thunder=(struct Thunder){0};
    audio->voice_pan = 0;
    audio->rain_target=audio->rain_gain=0;
    for (unsigned i = 0; i < 2; ++i) audio->requests[i].pan = 0;
}

void audio_cancel_speech(Audio *audio) {
    if (!audio->speech) return;
    free(audio->speech);
    audio->speech = NULL;
    audio->voice = (AudioSample){0};
    if (!music_playing(audio)) discard_queue(audio);
}

void audio_clear(Audio *audio) {
    audio->thunder=(struct Thunder){0};
    audio->voice_pan = 0;
    audio->follow = 0;
    record(audio,SOUND_CLEAR,0,(AudioRequest){0});
    memset(audio->requests, 0, sizeof(audio->requests));
    audio->voice = (AudioSample){0};
    free(audio->speech);
    audio->speech = NULL;
    if (!music_playing(audio)) discard_queue(audio);
}

void audio_stop(Audio *audio) {
    record(audio,SOUND_STOP,0,(AudioRequest){0});
    audio->music_track = AUDIO_NO_TRACK;
    audio->score_deadline = audio->score_remaining = audio->score_target = 0;
    audio->music_sequence = audio->music_fade = 0;
    audio->suspended = false;
    audio->gain = audio->tempo = 100;
    audio_clear(audio);
}

static void ambience_from_directory(const char *base,const char *name,int16_t **pcm,size_t *count) {
    if (!base || *pcm) return;
    char *path=NULL;
    if (SDL_asprintf(&path,"%s%s",base,name)<0) return;
    SDL_AudioSpec spec;
    Uint8 *samples=NULL;
    Uint32 bytes=0;
    bool ok=SDL_LoadWAV(path,&spec,&samples,&bytes);
    SDL_free(path);
    if (!ok || spec.channels!=1 || spec.freq!=AUDIO_RATE || spec.format!=SDL_AUDIO_S16 ||
        bytes<2 || bytes%2) {
        SDL_free(samples);
        return;
    }
    *pcm=(int16_t *)samples;
    *count=bytes/2;
}

static void load_ambience(const char *base,const char *executable,const char *name,
                          int16_t **pcm,size_t *count) {
    /* SDL's resource directory can differ from the executable directory
       on macOS. The playtest launchers pass an absolute path to the
       standalone binary. Keep the bundle resource path as a fallback. */
    if (executable && executable[0]=='/') {
        const char *end=strrchr(executable,'/')+1;
        char *dir=SDL_strndup(executable,(size_t)(end-executable));
        ambience_from_directory(dir,name,pcm,count);
        SDL_free(dir);
    }
    ambience_from_directory(base,name,pcm,count);
}

void audio_load_rain(Audio *audio,const char *base,const char *executable) {
    if (audio->enabled) load_ambience(base,executable,"woodland-rain.wav",&audio->rain,&audio->rain_count);
}

void audio_load_bell(Audio *audio,const char *base,const char *executable) {
    if (audio->enabled) load_ambience(base,executable,"midnight-bell.wav",&audio->bell.samples,&audio->bell.count);
}

void audio_close(Audio *audio) {
    SDL_free(audio->bell.samples);
    audio->bell=(struct Bell){0};
    SDL_free(audio->rain);
    audio->rain=NULL;
    audio->rain_count=audio->rain_cursor=0;
    audio->rain_target=audio->rain_gain=0;
    if (audio->stream) SDL_DestroyAudioStream(audio->stream);
    audio->stream = NULL;
    if (audio->device_initialized) SDL_QuitSubSystem(SDL_INIT_AUDIO);
    audio->device_initialized = audio->enabled = false;
    fm_destroy(audio->reserve);
    audio->reserve = NULL;
    fm_destroy(audio->music);
    audio->music = NULL;
    roland_destroy(audio->roland);
    audio->roland = NULL;
    audio_stop(audio);
}

void audio_mute_effects(Audio *audio, bool mute) {
    audio->effects_muted = mute;
    if (mute) { audio->bell.ticks=0; audio->bell.remaining=0; audio_clear(audio); audio->rain_gain=0; }
}

static bool start_score(Audio *audio, const GameData *game, unsigned track, unsigned index, bool environmental) {
    audio->score_deadline = audio->score_remaining = audio->score_target = 0;
    if (!audio->enabled) return false;
    if (!environmental && audio->music_track == track && audio->music_sequence == index) {
        record(audio,SOUND_RETAIN,0,(AudioRequest){0});
        return false;
    }
    audio->suspended = false;
    audio->gain = audio->tempo = 100;
    XmidiSequence sequence;
    /* Preserve the queued tail of an outgoing fade. Only the area
       selector asks for an incoming rise. */
    if (!environmental) discard_queue(audio);
    audio->music_fade = environmental ? AUDIO_MUSIC_FADE : 0;
    if (audio->roland) {
        if (track < game->roland_music_offset
            && xmidi_load(game, track+game->roland_music_offset, index, &sequence, NULL)
            && roland_start(audio->roland, sequence)) {
            audio->music_track = track;
            audio->music_sequence = index;
            record(audio,SOUND_MUSIC,0,(AudioRequest){.source="roland"});
            return true;
        }
        fprintf(stderr, "Cannot play Roland score %u. Falling back to AdLib music.\n", track);
        roland_destroy(audio->roland);
        audio->roland = NULL;
    }
    audio->music_track = AUDIO_NO_TRACK;
    audio->music_sequence = 0;
    if (!xmidi_load(game, track, index, &sequence, NULL)) {
        record(audio,SOUND_INVALID,0,(AudioRequest){.id=track,.source="score"});
        return false;
    }
    if (!audio->music && !audio->music_unavailable) {
        audio->music = fm_create(game, AUDIO_RATE);
        audio->music_unavailable = !audio->music;
    }
    if (!audio->music || !fm_start(audio->music, sequence)) {
        record(audio,SOUND_INVALID,0,(AudioRequest){.id=track,.source="adlib"});
        return false;
    }
    audio->music_track = track;
    audio->music_sequence = index;
    record(audio,SOUND_MUSIC,0,(AudioRequest){.source="adlib"});
    return true;
}

bool audio_select_sequence(Audio *audio, const GameData *game, unsigned track, unsigned index) {
    return start_score(audio,game,track,index,false);
}

/* C+28dcc waits on the driver after requesting a 2500 ms fall. Count
   rendered source frames and bound a stalled device by a wall clock.
   A silent device or a score that never reached the queue needs no wait. */
bool audio_defer_score(Audio *audio, unsigned track) {
    if (!audio->enabled || !audio->stream || !audio->needs_flush ||
        audio->music_muted || !audio->music_volume || !music_playing(audio)) return false;
    if (!audio->score_deadline) {
        audio->score_remaining = AUDIO_MUSIC_FADE;
        audio->score_deadline = SDL_GetTicksNS() + SDL_MS_TO_NS(3000);
    }
    audio->score_target = track;
    return true;
}

bool audio_select_music(Audio *audio, const GameData *game, unsigned track) {
    return audio_select_sequence(audio, game, track, 1);
}

/* C+28f58 and C+29008 operate independently of the owner's volume.
   Leave the oscillator rate alone when the XMIDI clock speeds up. */
void audio_controls(Audio *audio, unsigned gain, unsigned tempo) {
    if (gain > 100 || tempo < 100 || tempo > 107) return;
    if (audio->gain == gain && audio->tempo == tempo) return;
    audio->gain = gain;
    audio->tempo = tempo;
    if (audio->roland) roland_tempo(audio->roland,tempo);
    else fm_tempo(audio->music,tempo);
    record(audio,SOUND_CONTROL,0,(AudioRequest){.source="gain/tempo",.volume=gain,.id=tempo});
}

/* C+1f120. Immediate combat start. Returning to the registered exploration
   sequence resumes its clock with a 2500 ms rise (C+28ae0). A single LA
   device cannot snapshot its synth, so that path restarts on return. */
void audio_proximity(Audio *audio, const GameData *game, unsigned distance) {
    if (audio->score_deadline) return;
    unsigned track = audio->music_track;
    if (!audio->enabled || track == AUDIO_NO_TRACK || distance > 15) return;
    unsigned previous = audio->music_sequence;
    unsigned next = distance <= 1 ? 2 : 1;
    if (previous != next) {
        if (audio->roland) {
            XmidiSequence check;
            if (!xmidi_load(game,track+game->roland_music_offset,next,&check,NULL)
                || !audio_select_sequence(audio,game,track,next)) return;
        } else {
            if (next == 2) {
                XmidiSequence combat;
                if (!xmidi_load(game,track,2,&combat,NULL)) return;
                if (!audio->reserve) audio->reserve = fm_create(game,AUDIO_RATE);
                if (!audio->reserve || !fm_start(audio->reserve,combat)) return;
            } else if (!audio->suspended) {
                if (!audio_select_music(audio,game,track)) return;
            }
            if (next == 2 || audio->suspended) {
                FmMusic *outgoing = audio->music;
                audio->music = audio->reserve;
                audio->reserve = outgoing;
                audio->suspended = next == 2 && previous == 1;
                audio->music_sequence = next;
                audio->tempo = 0; /* Force control delivery to the newly active synth. */
                discard_queue(audio);
                record(audio,SOUND_MUSIC,0,(AudioRequest){.source=next == 2 ? "combat" : "resume"});
            }
        }
        audio->music_fade = previous == 2 ? 0 : AUDIO_MUSIC_FADE;
    }
    if (distance > 1) audio_controls(audio,101-distance,107-(distance-1)/2);
    else if (previous != 2) audio_controls(audio,100,100);
}

static bool play_clip(Audio *audio,const uint8_t *entry,size_t size,bool raw);

static bool speech_entry(Audio *audio, GdMedia *media, unsigned id,bool raw) {
    uint8_t field[4];
    if (!gd_read_media(media, 0, field, sizeof(field))) return false;
    unsigned count = le32(field);
    if (id >= count || count > (media->size-4)/4
        || !gd_read_media(media, 4+(size_t)id*4, field, sizeof(field))) return false;
    size_t start = le32(field), end = media->size;
    if (id+1 < count) {
        if (!gd_read_media(media, 8+(size_t)id*4, field, sizeof(field))) return false;
        end = le32(field);
    }
    if (start < 4+(size_t)count*4 || end <= start || end > media->size || end-start > MAX_SAMPLE_BYTES) return false;
    uint8_t *bytes = malloc(end-start);
    if (!bytes) return false;
    if (!gd_read_media(media, start, bytes, end-start)
        || !play_clip(audio,bytes,end-start,raw)) {
        free(bytes);
        return false;
    }
    audio->speech = bytes;
    return true;
}

/* Only open optional CD media on a foreground cue. Never retain a handle
   while waiting for input. The spans borrow the allocation until clear. */
bool audio_speech(Audio *audio, const GameData *game, unsigned id) {
    if (!audio->enabled || audio->effects_muted || !audio->effects_volume) return false;
    GdMedia media = {0};
    bool played = gd_open_media(game,"RES10",&media) && speech_entry(audio,&media,id,game->game_id==GD_MENZOBERRANZAN);
    gd_close_media(&media);
    record(audio,played ? SOUND_CLIP : SOUND_INVALID,0,(AudioRequest){.source="RES10",.id=id,.volume=255});
    return played;
}

bool audio_play_clip(Audio *audio, const uint8_t *entry, size_t size) {
    return play_clip(audio,entry,size,false);
}

static bool play_clip(Audio *audio,const uint8_t *entry,size_t size,bool raw) {
    bool continuation = audio->speech && audio->span >= audio->voice.count;
    if (!audio->enabled || audio->effects_muted || !audio->effects_volume
        || !(raw?men_sample(entry,size,&audio->voice):audio_decode(entry,size,&audio->voice))) return false;
    if (!continuation && !music_playing(audio)) discard_queue(audio);
    free(audio->speech);
    audio->speech = NULL;
    audio->position = audio->span = 0;
    audio->voice_volume = 255;
    audio->voice_pan = 0;
    audio->follow = 0;
    return true;
}

void audio_request(Audio *audio, unsigned id, unsigned volume, unsigned lane, unsigned priority) {
    audio_event(audio,"effect",id,volume,lane,priority);
}

static void enqueue(Audio *audio, const char *source, unsigned id, unsigned volume, unsigned lane,
                    unsigned priority, int pan) {
    AudioRequest incoming = {.id=id,.volume=volume,.priority=priority,.pending=true,.source=source,.pan=pan};
    bool accept = audio->enabled && !audio->effects_muted && audio->effects_volume
               && lane < 2 && volume <= 255;
    if (accept && audio->requests[lane].pending && audio->requests[lane].priority < priority) accept = false;
    record(audio,accept ? SOUND_REQUEST : SOUND_REJECT,lane,incoming);
    /* C+28110 replaces a tie within a lane. */
    if (accept) audio->requests[lane] = incoming;
}

void audio_event(Audio *audio, const char *source, unsigned id, unsigned volume, unsigned lane, unsigned priority) {
    enqueue(audio,source,id,volume,lane,priority,0);
}

void audio_direction(Audio *audio, const char *source, unsigned id, unsigned volume, unsigned priority, int pan) {
    if (!audio->enhanced || !audio->stereo_width) pan = 0;
    if (pan < -100 || pan > 100) pan = 0;
    enqueue(audio,source,id,volume,0,priority,pan);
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
    if (audio->follow && audio->span >= audio->voice.count) {
        audio_event(audio,"missile impact",audio->follow-1,255,1,1);
        audio->follow = 0;
    }
    const AudioRequest *first = &audio->requests[0], *second = &audio->requests[1];
    if (!first->pending && !second->pending) return false;
    unsigned lane = second->pending && (!first->pending || second->priority <= first->priority);
    AudioRequest best = audio->requests[lane];
    memset(audio->requests, 0, sizeof(audio->requests));
    if (!audio_sample(game, best.id, &audio->voice)) {
        record(audio,SOUND_INVALID,lane,best);
        return false;
    }
    free(audio->speech);
    audio->speech = NULL;
    record(audio,SOUND_COMMIT,lane,best);
    audio->position = audio->span = 0;
    audio->voice_volume = best.volume;
    audio->voice_pan = best.pan;
    audio->follow = best.follow;
    *selected = best.id;
    return true;
}

static size_t sample_mix(const AudioSample *voice,uint64_t *position,unsigned *cursor,
                         unsigned gain,int16_t *pcm,size_t frames) {
    size_t produced = 0;
    while (produced < frames && (*cursor) < voice->count) {
        const AudioSpan *span = &voice->spans[(*cursor)];
        size_t index = (size_t)((*position) / AUDIO_RATE);
        if (index >= span->frames) {
            (*position) -= (uint64_t)span->frames*AUDIO_RATE;
            ++(*cursor);
            continue;
        }
        int first = span->pcm[index], second = first;
        if (index+1 < span->frames) second = span->pcm[index+1];
        else if ((*cursor)+1 < voice->count) second = voice->spans[(*cursor)+1].pcm[0];
        int fraction = (int)((*position) % AUDIO_RATE);
        int value = ((first-128)*256) + (second-first)*256*fraction/AUDIO_RATE;
        value = value*(int)gain/(100*255);
        pcm[produced++] = (int16_t)value;
        (*position) += voice->rate;
    }
    return produced;
}

size_t audio_mix(Audio *audio, int16_t *pcm, size_t frames) {
    return sample_mix(&audio->voice,&audio->position,&audio->span,
                      audio->effects_volume*audio->voice_volume,pcm,frames);
}

/* Spend only the available headroom on the bell. Other voices, including
   a simultaneous roll of thunder, keep their exact dry mix. */
static int add_bell(int dry,float sample) {
    int room=sample>0 ? 32767-dry : 32768+dry;
    if (room<12288) sample*=room/12288.f;
    return SDL_clamp(dry+(int)sample,-32768,32767);
}

static size_t render_channels(Audio *audio, int16_t *pcm, size_t frames, bool stereo) {
    int pan = 0;
    if (stereo && audio->enhanced && audio->stereo_width <= 100)
        pan = audio->voice_pan*(int)audio->stereo_width*40/10000;
    size_t produced = 0;
    while (produced < frames) {
        size_t count = frames-produced < AUDIO_CHUNK ? frames-produced : AUDIO_CHUNK;
        if (audio->score_deadline && count > audio->score_remaining) {
            count = audio->score_remaining;
            if (!count) break;
        }
        int16_t effect[AUDIO_CHUNK], music[AUDIO_CHUNK];
        size_t effects = audio_mix(audio, effect, count);
        size_t score = 0;
        if (music_playing(audio))
            score = audio->roland ? roland_render(audio->roland, music, count) : fm_render(audio->music, music, count);
        size_t rendered = effects > score ? effects : score;
        bool raining=audio->rain && audio->enhanced && !audio->effects_muted && audio->effects_volume &&
                     (audio->rain_target>0 || audio->rain_gain>0);
        if (raining) rendered=count;
        struct Bell *bell=&audio->bell;
        if (!audio->enabled || !audio->enhanced || audio->effects_muted || !audio->effects_volume)
            bell->remaining=0;
        if (bell->ticks) {
            if (!audio->enabled || !audio->enhanced || audio->effects_muted || !audio->effects_volume)
                bell->ticks=0;
            if (bell->ticks>rendered) rendered=SDL_min(bell->ticks,count);
        }
        if (bell->remaining>rendered) rendered=bell->remaining<count ? bell->remaining : count;
        struct Thunder *t=&audio->thunder;
        int16_t rumble[AUDIO_CHUNK];
        size_t start=count, end=0;
        if (t->active && t->span<t->roll.count && audio->enhanced && !audio->effects_muted) {
            start=t->delay<count ? t->delay : count;
            t->delay-=start;
            end=start+sample_mix(&t->roll,&t->position,&t->span,audio->effects_volume*t->gain,
                                 rumble,count-start);
            if (end>rendered) rendered=end;
        }
        for (size_t i = 0; i < rendered; ++i) {
            int dry = i < effects ? effect[i] : 0;
            int left = pan > 0 ? dry*(100-pan)/100 : dry;
            int right = pan < 0 ? dry*(100+pan)/100 : dry;
            if (i < score) {
                int wet = audio->music_muted ? 0 : music[i]*(int)audio->music_volume/100;
                if (audio->gain != 100) wet = wet*(int)audio->gain/100;
                if (audio->music_fade < AUDIO_MUSIC_FADE) {
                    wet = wet*(int)audio->music_fade/AUDIO_MUSIC_FADE;
                    if (!audio->score_deadline) ++audio->music_fade;
                }
                if (audio->score_deadline)
                    wet = wet*(int)audio->score_remaining--/AUDIO_MUSIC_FADE;
                left = (3*left+wet)/4;
                right = (3*right+wet)/4;
            }
            if (i>=start && i<end) {
                left=SDL_clamp(left+rumble[i-start],-32768,32767);
                right=SDL_clamp(right+rumble[i-start],-32768,32767);
            }
            if (raining) {
                /* Smooth changes at sample rate, including entering shelter. */
                float step=1.f/(.45f*AUDIO_RATE);
                float diff=audio->rain_target-audio->rain_gain;
                audio->rain_gain+=diff>step ? step : diff< -step ? -step : diff;
                int rain=(int)(audio->rain[audio->rain_cursor]*audio->rain_gain*audio->effects_volume*.0033f);
                if (++audio->rain_cursor==audio->rain_count) audio->rain_cursor=0;
                left=SDL_clamp(left+rain,-32768,32767);
                right=SDL_clamp(right+rain,-32768,32767);
            }
            if (bell->ticks) {
                /* A dry escapement with an uneven tooth spacing. */
                unsigned phase=(bell->detent ? AUDIO_RATE/3 : AUDIO_RATE)-bell->ticks--;
                if (bell->detent) {
                    /* Two dry clicks 190 ms apart. A short inharmonic
                       rattle falls away between the teeth. */
                    unsigned j=phase<4190 ? phase : phase-4190;
                    if (j<1000) {
                        float decay=(1000-j)*.001f;
                        float tooth=(int)((j*7919u ^ j*j*7u)&1023u)-512;
                        float tap=(tooth*.48f+195*SDL_sinf(.61f*j)+135*SDL_sinf(1.37f*j))*decay*decay;
                        tap*=bell->mechanism*audio->effects_volume*(phase<4190 ? .010f : .0065f);
                        float pan=stereo ? bell->pan : 0;
                        left=add_bell(left,tap*(pan>0 ? 1-pan : 1));
                        right=add_bell(right,tap*(pan<0 ? 1+pan : 1));
                    }
                } else {
                    unsigned j=(phase%4750)%1120;
                    if (j<410) {
                        unsigned grit=(phase*7919u ^ phase*phase*7u)&1023u;
                        float tick=((int)grit-512)*(410.f-j)/410.f*bell->mechanism*audio->effects_volume*.01f;
                        left=add_bell(left,tick);
                        right=add_bell(right,tick);
                    }
                }
            }
            if (bell->remaining) {
                /* Smooth the listener transform in sample time. The one-pole
                   filter closes gradually when going through a door. */
                const float slew=1.f/(.065f*AUDIO_RATE);
                bell->gain+=(bell->target-bell->gain)*slew;
                bell->pan+=(bell->direction-bell->pan)*slew;
                bell->filter+=(bell->cutoff-bell->filter)*slew;
                int raw=bell->samples[bell->count-bell->remaining];
                /* Continue up to three prior decays at their natural offsets. */
                for (unsigned j=1;j<=bell->tails && bell->remaining>j*4*AUDIO_RATE;j++)
                    raw+=bell->samples[bell->count-bell->remaining+j*4*AUDIO_RATE];
                --bell->remaining;
                bell->low+=bell->filter*(raw-bell->low);
                float sample=bell->low*bell->gain*audio->effects_volume*.01f;
                float side=stereo ? bell->pan : 0;
                left=add_bell(left,sample*(side>0 ? 1-side : 1));
                right=add_bell(right,sample*(side<0 ? 1+side : 1));
            }
            if (stereo) {
                pcm[2*(produced+i)] = (int16_t)left;
                pcm[2*(produced+i)+1] = (int16_t)right;
            } else pcm[produced+i] = (int16_t)left;
        }
        produced += rendered;
        if (rendered < count) break;
    }
    if (audio->trace) audio->trace->frame += produced;
    return produced;
}

size_t audio_render(Audio *audio, int16_t *pcm, size_t frames) {
    return render_channels(audio,pcm,frames,false);
}

size_t audio_stereo(Audio *audio, int16_t *pcm, size_t frames) {
    return render_channels(audio,pcm,frames,true);
}

bool audio_pump(Audio *audio, const GameData *game) {
    if (audio->score_deadline && (!audio->stream || !audio->enabled ||
        audio->music_muted || !audio->music_volume || !music_playing(audio) ||
        !audio->score_remaining || SDL_GetTicksNS() >= audio->score_deadline))
        start_score(audio,game,audio->score_target,1,true);
    if (!audio->stream) return true;
    unsigned selected;
    bool continuation = audio->follow && audio->span >= audio->voice.count;
    if (audio_commit(audio, game, &selected) && !continuation && !music_playing(audio) && !audio->bell.remaining) {
        if (!SDL_ClearAudioStream(audio->stream)) return false;
        audio->needs_flush = false;
    }
    int bytes = SDL_GetAudioStreamQueued(audio->stream);
    if (bytes < 0) return false;
    int16_t pcm[2*AUDIO_CHUNK];
    bool stereo = audio->stereo_width != 0;
    int stride = (stereo ? 2 : 1)*(int)sizeof(*pcm);
    /* Device conversion can leave a few source samples after a stall.
       Add headroom only when a running score nearly drained. A first fill
       or deliberate clear is not evidence that the game missed a pump. */
    if (!audio->needs_flush || !music_playing(audio)) {
        audio->queue_extra = audio->stable_samples = 0;
    } else if (bytes < AUDIO_CHUNK*stride) {
        audio->queue_extra = AUDIO_QUEUE-AUDIO_NORMAL_QUEUE;
        audio->stable_samples = 0;
    } else if (audio->queue_extra && bytes < (int)(audio->queue_extra+AUDIO_CHUNK)*stride) {
        audio->stable_samples = 0;
    }
    int target = AUDIO_NORMAL_QUEUE+(int)audio->queue_extra;
    while (bytes <= (target-AUDIO_CHUNK)*stride) {
        size_t frames = render_channels(audio,pcm,AUDIO_CHUNK,stereo);
        int count = (int)frames*stride;
        if (count && !SDL_PutAudioStreamData(audio->stream, pcm, count)) return false;
        if (count) audio->needs_flush = true;
        bytes += count;
        /* Count mixed samples, independent of frame rate. Let queued data
           play out naturally when reducing latency after a stable second. */
        if (audio->queue_extra && (audio->stable_samples += (unsigned)frames) >= AUDIO_RATE) {
            audio->queue_extra -= AUDIO_CHUNK;
            audio->stable_samples = 0;
            target -= AUDIO_CHUNK;
        }
        if (audio->score_deadline && (!audio->score_remaining || !music_playing(audio))) {
            start_score(audio,game,audio->score_target,1,true);
            continue;
        }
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
