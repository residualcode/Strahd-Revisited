#include "stone_movie.h"
#include "audio.h"

#include <stdlib.h>
#include <string.h>

/* DFIA, following the DreamForge research reader in tools/cine.py. Updates
   address the concatenated VGA planes. Back references can overlap. */
enum { WIDTH = 320, HEIGHT = 400, PIXELS = WIDTH * HEIGHT };

typedef struct {
    GdMedia file;
    size_t cursor;
    unsigned count, delay;
    uint8_t planes[PIXELS], palette[768], chunk[2*PIXELS];
} Movie;

static unsigned word(const uint8_t *p) { return p[0] | (unsigned)p[1] << 8; }
static uint32_t dword(const uint8_t *p) { return word(p) | (uint32_t)word(p+2) << 16; }

static bool movie_open(Movie *m, const GameData *game, const char *name) {
    uint8_t header[20];
    if (!gd_open_media(game, name, &m->file)
        || !gd_read_media(&m->file, 0, header, sizeof header)
        || memcmp(header, "DFIA", 4)
        || word(header+8) != WIDTH || word(header+10) != HEIGHT) return false;
    m->count = word(header+6);
    m->delay = word(header+12);
    m->cursor = dword(header+16);
    return m->cursor >= sizeof header && m->count && m->delay && m->delay <= 1000;
}

static bool delta(uint8_t *out, const uint8_t *p, size_t n) {
    if (n < 4) return false;
    size_t x = 0, at = 4;
    for (uint32_t i = dword(p); i; --i) {
        if (n-at < 2) return false;
        size_t length = p[at]*2;
        x += 2*p[at+1];
        at += 2;
        if (length > n-at || x+length > PIXELS) return false;
        memcpy(out+x, p+at, length);
        x += length;
        at += length;
    }
    return at == n;
}

static bool words(uint8_t *out, const uint8_t *p, size_t n, unsigned bits) {
    size_t at = bits == 1 ? 8 : 2;
    if (n < at) return false;
    uint32_t count = bits == 1 ? dword(p) : word(p);
    size_t x = bits == 1 ? dword(p+4) : 0;
    if (x > PIXELS) return false;
    unsigned flags = 0;
    for (uint32_t i = 0; i < count; ++i) {
        if (!(i % (16/bits))) {
            if (n-at < 2) return false;
            flags = word(p+at);
            at += 2;
        }
        if (n-at < 2) return false;
        unsigned op = flags & ((1u << bits)-1), token = word(p+at);
        flags >>= bits;
        if (!op) {
            if (x+2 > PIXELS) return false;
            out[x++] = p[at];
            out[x++] = p[at+1];
        } else if (op == 1) {
            unsigned back = 2*(token & 8191), run = 2*((token >> 13)+2);
            if (!back || back > x || x+run > PIXELS) return false;
            while (run--) {
                out[x] = out[x-back];
                ++x;
            }
        } else if (op == 2) {
            x += token;
            if (x > PIXELS) return false;
        } else return false;
        at += 2;
    }
    return at == n || n-at == 2;
}

static bool movie_next(Movie *m) {
    for (;;) {
        uint8_t tag[12], *p = m->chunk;
        if (!gd_read_media(&m->file, m->cursor, tag, sizeof tag)) return false;
        m->cursor += sizeof tag;
        size_t n = dword(tag+4);
        if (n > sizeof m->chunk || !gd_read_media(&m->file, m->cursor, p, n)) return false;
        m->cursor += n;
        if (!memcmp(tag, "PAL1", 4)) {
            if (n != sizeof m->palette) return false;
            for (size_t i = 0; i < n; ++i) {
                if (p[i] > 63) return false;
                m->palette[i] = (uint8_t)(p[i]*255/63);
            }
        } else if (!memcmp(tag, "BLCK", 4)) {
            if (n != 1) return false;
            memset(m->planes, p[0], PIXELS);
        } else if (!memcmp(tag, "TDLT", 4)) {
            if (!delta(m->planes, p, n)) return false;
        } else if (!memcmp(tag, "TSW1", 4) || !memcmp(tag, "DSW1", 4)) {
            if (!words(m->planes, p, n, tag[0] == 'T' ? 1 : 2)) return false;
        } else return !memcmp(tag, "EOFR", 4);
    }
}

static bool present(const Movie *m, SDL_Renderer *renderer, SDL_Texture *texture) {
    uint32_t colors[256];
    for (unsigned i = 0; i < 256; ++i) {
        const uint8_t *p = m->palette + 3*i;
        colors[i] = 0xff000000u | (uint32_t)p[0] << 16 | (unsigned)p[1] << 8 | p[2];
    }
    void *pixels;
    int pitch;
    if (!SDL_LockTexture(texture, NULL, &pixels, &pitch)) return false;
    for (unsigned y = 0; y < HEIGHT; ++y) {
        uint32_t *row = (uint32_t *)((uint8_t *)pixels + y*pitch);
        for (unsigned x = 0; x < WIDTH; ++x)
            row[x] = colors[m->planes[(x%4)*(PIXELS/4)+(y*WIDTH+x)/4]];
    }
    SDL_UnlockTexture(texture);
    return SDL_RenderClear(renderer) && SDL_RenderTexture(renderer, texture, NULL, NULL)
        && SDL_RenderPresent(renderer);
}

struct StoneScore {
    const GameData *game;
    Audio audio;
};

void stone_score_stop(StoneScore *score) {
    if (!score) return;
    audio_close(&score->audio);
    free(score);
}

StoneScore *stone_score_start(const GameData *game, unsigned track, unsigned sequence) {
    StoneScore *score = calloc(1, sizeof *score);
    if (!score) return NULL;
    score->game = game;
    audio_configure(&score->audio, true, 100);
    if (!audio_open(&score->audio)
        || !audio_select_sequence(&score->audio, game, track, sequence)) {
        stone_score_stop(score);
        return NULL;
    }
    return score;
}

void stone_score_pump(StoneScore *score) {
    if (score) audio_pump(&score->audio, score->game);
}

/* An ACT contains two -1 terminated preload lists, then command/argument
   pairs for each frame, again terminated by -1. The 1,592 OPEN groups agree
   exactly with its EOFR count. Malformed or absent cues leave video usable. */
typedef struct StoneVoice {
    uint8_t bytes[8192];
    size_t cursor, end;
    SDL_AudioStream *voice, *effect;
    StoneScore *score;
    unsigned track,voice_ms;
    bool initialized;
} Cues;

static void cues_open(Cues *c, const GameData *game, const char *member) {
    /* CODE.2 +1b58f selects the score at INIT word 45 plus movie ID.
       Day and night versions of the same sequence share a score. */
    if (!strcmp(member, "CINE/OPEN.DFA")) c->track = 51;
    if (!strcmp(member, "CINE/LOGOS.DFA")) c->track = 50;
    if (!strcmp(member,"CINE/SHIP1.DFA") || !strcmp(member,"CINE/SHIP2.DFA")) c->track=53;
    if (!strcmp(member,"CINE/SLAB-D.DFA") || !strcmp(member,"CINE/SLAB-N.DFA")) c->track=55;
    if (!strcmp(member,"CINE/WATER-D.DFA") || !strcmp(member,"CINE/WATER-N.DFA")) c->track=60;
    char name[64];
    if (!strcmp(member,"CINE/AWAKE.DFA")) c->track=52;
    if (!strcmp(member,"CINE/RAYS.DFA")) c->track=54;
    if (!strncmp(member,"CINE/FALCON-",12)) c->track=57;
    if (!strncmp(member,"CINE/BATTLE-",12)) c->track=61;
    if (!strncmp(member,"CINE/FAIL-",10)) c->track=62;
    if (!strncmp(member,"CINE/WIN-",9)) c->track=strstr(member,"B.DFA") ? 67 : 63;
    size_t len = strlen(member);
    if (len < 4 || len >= sizeof name || strcmp(member+len-4, ".DFA")) return;
    memcpy(name, member, len-3);
    memcpy(name+len-3, "ACT", 4);
    GdMedia file = {0};
    if (!gd_open_media(game, name, &file)) return;
    if (file.size <= sizeof c->bytes && !(file.size%2)
        && gd_read_media(&file, 0, c->bytes, file.size)) c->end = file.size;
    gd_close_media(&file);
    for (unsigned lists = 2; lists && c->cursor < c->end; c->cursor += 2)
        if (word(c->bytes+c->cursor) == 0xffff) --lists;
}

/* Raw EH4 samples in Stone Prophet. Rate provisional. */
static void pcm(Cues *c, SDL_AudioStream **stream, const uint8_t *sample, size_t n) {
    if (!c->initialized) c->initialized = SDL_InitSubSystem(SDL_INIT_AUDIO);
    if (c->initialized && !*stream) {
        const SDL_AudioSpec format = {SDL_AUDIO_U8, 1, 11025};
        *stream = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &format, NULL, NULL);
    }
    if (!*stream) return;
    if (stream == &c->effect) SDL_ClearAudioStream(*stream);
    SDL_PutAudioStreamData(*stream, sample, (int)n);
    SDL_FlushAudioStream(*stream);
    SDL_ResumeAudioStreamDevice(*stream);
}

static void speech(Cues *c, const GameData *game, unsigned id) {
    GdMedia res = {0};
    if (!gd_open_media(game, "RES10", &res)) return;
    uint8_t data[9];
    if (gd_read_media(&res, 0, data, 4) && id < dword(data)
        && gd_read_media(&res, 4+4*id, data, 8)) {
        size_t start = dword(data), end = dword(data+4);
        if (end > start && end <= res.size && end-start > 9 && end-start <= 2*1024*1024
            && gd_read_media(&res, start, data, 9) && !memcmp(data,"EH\4",3)
            && dword(data+5) == end-start-9) {
            size_t n = end-start-9;
            uint8_t *sample = malloc(n);
            if (sample && gd_read_media(&res, start+9, sample, n)) {
                c->voice_ms=(unsigned)((n*1000+11024)/11025);
                pcm(c, &c->voice, sample, n);
            }
            free(sample);
        }
    }
    gd_close_media(&res);
}

StoneVoice *stone_speak(const GameData *game,unsigned id) {
    StoneVoice *v=calloc(1,sizeof *v);
    if (v) speech(v,game,id);
    return v;
}

void stone_silence(StoneVoice *v) {
    if (!v) return;
    if (v->voice) SDL_DestroyAudioStream(v->voice);
    if (v->initialized) SDL_QuitSubSystem(SDL_INIT_AUDIO);
    free(v);
}

static void cues_frame(Cues *c, const GameData *game) {
    while (c->cursor < c->end) {
        int command = (int16_t)word(c->bytes+c->cursor);
        c->cursor += 2;
        if (command == -1 || c->cursor == c->end) return;
        int arg = (int16_t)word(c->bytes+c->cursor);
        c->cursor += 2;
        if (arg < 0) continue;
        if (command == -50) speech(c, game, (unsigned)arg);
        if (command == -51 && c->track) {
            stone_score_stop(c->score);
            c->score = stone_score_start(game, c->track, (unsigned)arg);
        }
        if (command == -52) {
            /* CODE.2 +218f1 loads INIT+26. +1a61e adds it to the cue. */
            const uint8_t *entry;
            size_t n;
            if (gd_entry(&game->resources[6], 81u+(unsigned)arg, &entry, &n)
                && n > 9 && n <= 2*1024*1024 && !memcmp(entry, "EH\4", 3)
                && dword(entry+5) == n-9)
                pcm(c, &c->effect, entry+9, n-9);
        }
    }
}

static bool interrupted(bool *quit) {
    SDL_Event event;
    while (SDL_PollEvent(&event)) {
        if (event.type == SDL_EVENT_QUIT || event.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED) {
            *quit = true;
            return true;
        }
        if (event.type == SDL_EVENT_MOUSE_BUTTON_DOWN
            || (event.type == SDL_EVENT_KEY_DOWN && !event.key.repeat
                && (event.key.key == SDLK_ESCAPE || event.key.key == SDLK_SPACE
                    || event.key.key == SDLK_RETURN))) return true;
    }
    return false;
}

static bool play_clip(const GameData *game, const char *member, SDL_Renderer *renderer,
                      bool *quit, unsigned voice) {
    Movie *m = calloc(1, sizeof *m);
    if (!m) return false;
    Cues cues = {0};
    SDL_Texture *texture = NULL;
    bool ok = movie_open(m, game, member);
    if (ok) {
        texture = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_ARGB8888,
                                    SDL_TEXTUREACCESS_STREAMING, WIDTH, HEIGHT);
        ok = texture && SDL_SetTextureScaleMode(texture, SDL_SCALEMODE_NEAREST);
        if (voice) speech(&cues,game,voice);
        else cues_open(&cues, game, member);
    }
    uint64_t deadline = SDL_GetTicks();
    size_t first=m->cursor;
    uint64_t limit=deadline+cues.voice_ms;
    /* C+1a738 runs URCHSPK and WINCAP against a separately selected
       voice. The short speaker animation repeats during long phrases. */
    for (unsigned i=0;ok;i++) {
        /* Bound looping by sample length even with a stalled device.
           Silent playback uses the same duration. */
        if (voice && i && cues.voice_ms && deadline>=limit) break;
        if (i==m->count) {
            if (!voice || !cues.voice_ms) break;
            m->cursor=first;
            i=0;
        }
        ok = movie_next(m) && present(m, renderer, texture);
        if (!ok) break;
        cues_frame(&cues, game);
        deadline += m->delay;
        while (SDL_GetTicks() < deadline) {
            if (interrupted(quit)) goto done;
            stone_score_pump(cues.score);
            SDL_Delay(5);
        }
    }
done:
    stone_score_stop(cues.score);
    if (cues.effect) SDL_DestroyAudioStream(cues.effect);
    if (cues.voice) SDL_DestroyAudioStream(cues.voice);
    if (cues.initialized) SDL_QuitSubSystem(SDL_INIT_AUDIO);
    if (texture) SDL_DestroyTexture(texture);
    gd_close_media(&m->file);
    free(m);
    return ok;
}

bool stone_movie_play(const GameData *game, const char *member, SDL_Renderer *renderer, bool *quit) {
    return play_clip(game,member,renderer,quit,0);
}

bool stone_movie_speech(const GameData *game, const char *member, SDL_Renderer *renderer,
                        bool *quit, unsigned voice) {
    return play_clip(game,member,renderer,quit,voice);
}

/* C+1139c and +1165d show centered retail messages on black. */
static bool end_card(GameData *game,SDL_Renderer *renderer,SDL_Texture *texture,
                     unsigned id,const uint8_t *font,unsigned w,unsigned h,
                     const uint8_t widths[128],uint8_t key,bool *quit) {
    char text[512];
    if (!gd_text(game,id,text,sizeof text)) return false;
    size_t start[32],end[32],lines=0;
    unsigned lengths[32];
    for (size_t i=0;text[i];) {
        while (text[i]==' ') i++;
        if (!text[i]) break;
        if (lines>=32) return false;
        start[lines]=i;
        unsigned length=0;
        size_t space=i;
        unsigned before=0;
        for (;text[i];i++) {
            if (text[i]==' ') {space=i;before=length;}
            unsigned advance=widths[(unsigned char)text[i]&127];
            if (length+advance>WIDTH-16) {
                if (space==start[lines]) return false;
                i=space;
                length=before;
                break;
            }
            length+=advance;
        }
        end[lines]=i;
        lengths[lines++]=length;
    }
    void *pixels;
    int pitch;
    if (!h || lines*h>HEIGHT || !SDL_LockTexture(texture,NULL,&pixels,&pitch)) return false;
    for (unsigned y=0;y<HEIGHT;y++) {
        uint32_t *row=(uint32_t *)((uint8_t *)pixels+y*pitch);
        for (unsigned x=0;x<WIDTH;x++) row[x]=0xff000000u;
    }
    for (unsigned line=0;line<lines;line++) {
        unsigned x=(WIDTH-lengths[line])/2,y=(HEIGHT-lines*h)/2+line*h;
        for (size_t k=start[line];k<end[line];k++) {
            unsigned ch=(unsigned char)text[k]&127;
            for (unsigned j=0;j<h;j++) {
                uint32_t *row=(uint32_t *)((uint8_t *)pixels+(y+j)*pitch);
                for (unsigned i=0;i<w && x+i<WIDTH;i++) {
                    uint8_t v=font[(ch*h+j)*w+i];
                    if (v!=key) row[x+i]=game->palettes[2][v];
                }
            }
            x+=widths[ch];
        }
    }
    SDL_UnlockTexture(texture);
    if (!SDL_RenderClear(renderer) || !SDL_RenderTexture(renderer,texture,NULL,NULL)
        || !SDL_RenderPresent(renderer)) return false;
    /* 108 ticks at 18 Hz in both ending routines. */
    Uint64 until=SDL_GetTicks()+6000;
    while (SDL_GetTicks()<until && !interrupted(quit)) SDL_Delay(8);
    return true;
}

bool stone_movie_cards(GameData *game,SDL_Renderer *renderer,bool *quit,bool won) {
    uint8_t *font,widths[128],key;
    unsigned w,h;
    if (!gd_decode_font(game,0,&font,widths,&w,&h,&key)) return false;
    SDL_Texture *texture=SDL_CreateTexture(renderer,SDL_PIXELFORMAT_ARGB8888,
                                            SDL_TEXTUREACCESS_STREAMING,WIDTH,HEIGHT);
    bool ok=texture && SDL_SetTextureScaleMode(texture,SDL_SCALEMODE_NEAREST);
    static const unsigned cards[]={1313,1314,1316,1317,1318};
    for (unsigned i=won ? 0 : 3;ok && !*quit && i<(won ? 3u : 5u);i++)
        ok=end_card(game,renderer,texture,cards[i],font,w,h,widths,key,quit);
    if (texture) SDL_DestroyTexture(texture);
    free(font);
    return ok;
}
