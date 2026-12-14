#include "intro.h"

#include "branding.h"
#include <SDL3/SDL.h>
#include <stdlib.h>
#include <string.h>

enum { CAPTION_TOP = 320, CAPTION_LINE = 16, FULL_LIGHT = 8, MAX_VOICE = 1024*1024 };

struct Intro {
    GameData *game;
    Audio *audio;
    Cinematic movie;
    GdMedia speech;
    uint8_t *voice, *glyphs;
    char caption[2048];
    uint8_t widths[128], transparent;
    unsigned font, glyph_width, glyph_height;
    unsigned stage, phase, steps;
    IntroStep standalone;
    const IntroStep *sequence;
    bool warned;
    uint8_t still[CINE_PIXELS];
    uint32_t rgba[CINE_PIXELS];
};

static void warning(Intro *intro, const char *description, unsigned id) {
    if (!intro->warned) fprintf(stderr, "Introduction: %s %u unavailable. Playback continues.\n", description, id);
    intro->warned = true;
}

Intro *intro_create(GameData *game, Audio *audio) {
    Intro *intro = calloc(1, sizeof(*intro));
    if (intro) {
        intro->game = game;
        intro->audio = audio;
        intro->sequence = game->original.intro_steps;
        intro->steps = sizeof(game->original.intro_steps)/sizeof(*intro->sequence);
        audio_stop(audio);
    } else snprintf(game->error, sizeof(game->error), "Out of memory for the introduction");
    return intro;
}

static void release_intro(Intro *intro, bool retain_title_music) {
    if (!intro) return;
    if (retain_title_music && intro->audio->music_track == 44) audio_clear(intro->audio);
    else audio_stop(intro->audio);
    gd_close_media(&intro->speech);
    cinematic_close(&intro->movie);
    free(intro->voice);
    free(intro->glyphs);
    free(intro);
}

void intro_destroy(Intro *intro) { release_intro(intro, false); }

static uint32_t le32(const uint8_t *p) {
    return p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}

static bool voice_clip(Intro *intro, unsigned id) {
    if (!intro->speech.stream && !gd_open_media(intro->game, "RES10", &intro->speech)) return false;
    uint8_t field[4];
    if (!gd_read_media(&intro->speech, 0, field, sizeof(field))) return false;
    unsigned count = le32(field);
    if (id >= count || count > (intro->speech.size-4)/4
        || !gd_read_media(&intro->speech, 4+(size_t)id*4, field, sizeof(field))) return false;
    size_t start = le32(field), end = intro->speech.size;
    if (id+1 < count) {
        if (!gd_read_media(&intro->speech, 8+(size_t)id*4, field, sizeof(field))) return false;
        end = le32(field);
    }
    if (start < 4+(size_t)count*4 || end <= start || end > intro->speech.size || end-start > MAX_VOICE) return false;
    uint8_t *bytes = malloc(end-start);
    if (!bytes) return false;
    if (!gd_read_media(&intro->speech, start, bytes, end-start)
        || !audio_play_clip(intro->audio, bytes, end-start)) {
        free(bytes);
        return false;
    }
    free(intro->voice);
    intro->voice = bytes;
    return true;
}

static void caption(Intro *intro, unsigned id, unsigned font) {
    intro->caption[0] = '\0';
    if (!id) return;
    if ((!intro->glyphs || intro->font != font)) {
        uint8_t *pixels;
        if (!gd_decode_font(intro->game, font, &pixels, intro->widths, &intro->glyph_width,
                            &intro->glyph_height, &intro->transparent)) {
            warning(intro, "subtitle font", font);
            return;
        }
        free(intro->glyphs);
        intro->glyphs = pixels;
        intro->font = font;
    }
    if (!gd_text(intro->game, 0x324+id, intro->caption, sizeof(intro->caption)))
        warning(intro, "subtitle", id);
}

static void play_cue(Intro *intro, CineCue cue) {
    Audio *audio = intro->audio;
    switch (cue.kind) {
    case CINE_MUSIC:
        audio_select_sequence(audio, intro->game, cue.id, cue.argument+1u);
        break;
    case CINE_EFFECT:
        /* The original handler consumes these IDs without issuing a request. */
        if (cue.id != 3 && cue.id != 15 && cue.id != 136 && intro->game->sound_bases_available) {
            audio_request(audio, intro->game->cinematic_sound_base+cue.id, 255, 0, 1);
        }
        break;
    case CINE_CAPTION:
        caption(intro, cue.id, cue.argument);
        if (!cue.id) memset(intro->movie.pixels+CAPTION_TOP*CINE_W, 0, (CINE_H-CAPTION_TOP)*CINE_W);
        break;
    case CINE_VOICE:
        if (audio->enabled && !audio->effects_muted && audio->effects_volume && !voice_clip(intro, cue.id))
            warning(intro, "narration sample", cue.id);
        break;
    }
}

static unsigned glyph_width(const Intro *intro, unsigned ch) {
    return ch < 128 ? intro->widths[ch] : 0;
}

static void draw_caption(Intro *intro, const uint32_t palette[256]) {
    const uint8_t *start = (const uint8_t *)intro->caption;
    if (!*start || !intro->glyphs) return;
    for (unsigned i = CAPTION_TOP*CINE_W; i < CINE_PIXELS; ++i) intro->rgba[i] = palette[0];
    for (unsigned y = CAPTION_TOP; *start && y < CINE_H; y += CAPTION_LINE) {
        const uint8_t *end = start, *split = NULL;
        unsigned width = 0, width_at_split = 0;
        while (*end && *end != 1 && *end != '\n') {
            if (*end == ' ') { split = end; width_at_split = width; }
            unsigned advance = glyph_width(intro, *end);
            if (width+advance > CINE_W) {
                if (split && split > start) { end = split; width = width_at_split; }
                break;
            }
            width += advance;
            ++end;
        }
        unsigned x = (CINE_W-width)/2;
        for (const uint8_t *letter = start; letter < end; ++letter) {
            if (*letter < 128) {
                unsigned w = intro->glyph_width, h = intro->glyph_height;
                const uint8_t *glyph = intro->glyphs+(size_t)*letter*w*h;
                for (unsigned dy = 0; dy < h && y+dy < CINE_H; ++dy)
                    for (unsigned dx = 0; dx < w && x+dx < CINE_W; ++dx)
                        if (glyph[dy*w+dx] != intro->transparent)
                            intro->rgba[(y+dy)*CINE_W+x+dx] = palette[glyph[dy*w+dx]];
            }
            x += glyph_width(intro, *letter);
        }
        start = end;
        if (*start == 1 || *start == '\n') ++start;
        while (*start == ' ') ++start;
    }
}

static bool still_image(Intro *intro, const IntroStep *step) {
    GameData *game = intro->game;
    unsigned resource = game->interface_base+step->asset, image = 0;
    for (; image < game->image_count; ++image)
        if (game->images[image].archive == 0 && game->images[image].index == resource) break;
    uint8_t *pixels;
    unsigned width, height;
    if (!gd_decode_image(game, image, &pixels, &width, &height)) return false;
    if (width > CINE_W-step->x || height > CINE_H-step->y || step->palette >= game->palette_count) {
        free(pixels);
        return false;
    }
    const uint8_t *entry;
    size_t size;
    bool transparent = gd_entry(&game->resources[0], resource, &entry, &size) && size >= 13 && entry[12] != 0;
    memset(intro->still, 0, CINE_PIXELS);
    for (unsigned y = 0; y < height; ++y)
        for (unsigned x = 0; x < width; ++x)
            if (!transparent || pixels[y*width+x] != entry[10])
                intro->still[(y+step->y)*CINE_W+x+step->x] = pixels[y*width+x];
    free(pixels);
    return true;
}

static void paint(Intro *intro, const IntroStep *step, unsigned brightness) {
    uint32_t palette[256];
    for (unsigned i = 0; i < 256; ++i) {
        uint8_t rgb[3] = {0};
        if (step->kind == INTRO_MOVIE) memcpy(rgb, intro->movie.palette+3*i, 3);
        else if (step->kind == INTRO_STILL) {
            uint32_t color = intro->game->palettes[step->palette][i];
            for (unsigned j = 0; j < 3; ++j) {
                unsigned channel = (color >> (16-8*j)) & 255;
                rgb[j] = (uint8_t)(((channel*63+127)/255)*brightness/FULL_LIGHT);
            }
        }
        palette[i] = cinematic_rgb(rgb);
    }
    const uint8_t *pixels = step->kind == INTRO_MOVIE ? intro->movie.pixels : intro->still;
    for (unsigned i = 0; i < CINE_PIXELS; ++i) intro->rgba[i] = palette[pixels[i]];
    if (step->kind == INTRO_MOVIE) draw_caption(intro, palette);
}

CineResult intro_next(Intro *intro, IntroFrame *frame) {
    while (intro->stage < intro->steps) {
        const IntroStep *step = &intro->sequence[intro->stage];
        *frame = (IntroFrame){.pixels = intro->rgba, .kind = step->kind, .asset = step->asset, .frame = intro->phase};
        if (!intro->phase && step->music >= 0)
            audio_select_music(intro->audio, intro->game, (unsigned)step->music);
        if (step->kind == INTRO_MOVIE) {
            if (!intro->phase && !intro->movie.frames && !cinematic_open(&intro->movie, intro->game, step->asset))
                goto failed_movie;
            CineResult result = cinematic_next(&intro->movie, &frame->sequence);
            if (result == CINE_ERROR) goto failed_movie;
            if (result == CINE_FRAME) {
                for (unsigned i = 0; i < frame->sequence.count; ++i) play_cue(intro, frame->sequence.cues[i]);
                paint(intro, step, FULL_LIGHT);
                ++intro->phase;
                return result;
            }
            audio_stop(intro->audio);
            cinematic_close(&intro->movie);
            intro->caption[0] = '\0';
        } else if (step->kind == INTRO_BLACK && !intro->phase) {
            paint(intro, step, 0);
            frame->sequence.ticks = step->ticks;
            ++intro->phase;
            return CINE_FRAME;
        } else if (step->kind == INTRO_STILL && intro->phase <= 2*FULL_LIGHT) {
            if (!intro->phase && !still_image(intro, step)) {
                snprintf(intro->game->error, sizeof(intro->game->error), "Cannot decode original introduction still %u", step->asset);
                return CINE_ERROR;
            }
            frame->brightness = intro->phase < FULL_LIGHT ? intro->phase+1 : 2*FULL_LIGHT-intro->phase;
            paint(intro, step, frame->brightness);
            frame->sequence.ticks = intro->phase == FULL_LIGHT ? step->ticks-FULL_LIGHT : 1;
            ++intro->phase;
            return CINE_FRAME;
        }
        ++intro->stage;
        intro->phase = 0;
    }
    return CINE_END;

failed_movie:
    snprintf(intro->game->error, sizeof(intro->game->error), "CINE%02u.ANM at frame %u: %s",
             frame->asset, frame->frame, intro->movie.error);
    return CINE_ERROR;
}

IntroExit intro_poll(SDL_Window *window, Audio *audio) {
    SDL_Event event;
    while (SDL_PollEvent(&event)) {
        if (event.type == SDL_EVENT_QUIT || event.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED) return INTRO_QUIT;
        if (event.type != SDL_EVENT_KEY_DOWN || event.key.repeat) continue;
        switch (event.key.key) {
        case SDLK_ESCAPE: return INTRO_SKIP;
        case SDLK_F6: audio_mute_effects(audio, !audio->effects_muted); break;
        case SDLK_F7: audio->music_muted = !audio->music_muted; break;
        case SDLK_F11: SDL_SetWindowFullscreen(window, !(SDL_GetWindowFlags(window)&SDL_WINDOW_FULLSCREEN)); break;
        default: break;
        }
    }
    return INTRO_COMPLETE;
}

#include "ending_credits.h"

static IntroExit play(GameData *game, Audio *audio, SDL_Window *window, SDL_Renderer *renderer,
                      bool offscreen, bool menu_handover, bool replay, unsigned movie) {
    SDL_Texture *texture = renderer ? SDL_CreateTexture(renderer, SDL_PIXELFORMAT_ARGB8888,
                                                        SDL_TEXTUREACCESS_STREAMING, CINE_W, CINE_H) : NULL;
    Intro *intro = texture ? intro_create(game, audio) : NULL;
    IntroExit result = INTRO_ERROR;
    unsigned rendered = 0, ticks = 0;
    if (!texture || !SDL_SetWindowMinimumSize(window, 320, 240)
        || !SDL_SetRenderLogicalPresentation(renderer, 320, 240, SDL_LOGICAL_PRESENTATION_INTEGER_SCALE)
        || !SDL_SetTextureScaleMode(texture, SDL_SCALEMODE_NEAREST)) {
        snprintf(game->error, sizeof(game->error), "Intro presentation: %.195s", SDL_GetError());
    } else if (intro) {
        if (replay || movie) intro->steps = 1;
        if (movie) {
            intro->standalone = (IntroStep){.kind = INTRO_MOVIE, .asset = movie-1, .music = -1};
            intro->sequence = &intro->standalone;
            if (!cinematic_open(&intro->movie, game, movie-1)) {
                snprintf(game->error, sizeof(game->error), "CINE%02u.ANM: %s", movie-1, intro->movie.error);
                goto done;
            }
        }
        if (!audio_open(audio)) fprintf(stderr, "Introduction audio unavailable: %s\n", SDL_GetError());
        uint64_t start = SDL_GetTicksNS();
        for (;;) {
            result = intro_poll(window, audio);
            if (result != INTRO_COMPLETE) break;
            if (offscreen || SDL_GetTicksNS()-start >= cinematic_ns(ticks)) {
                IntroFrame frame;
                CineResult step = intro_next(intro, &frame);
                if (step != CINE_FRAME) { result = step == CINE_END ? INTRO_COMPLETE : INTRO_ERROR; break; }
                if (!SDL_UpdateTexture(texture, NULL, frame.pixels, CINE_W*(int)sizeof(uint32_t))
                    || !SDL_RenderClear(renderer) || !SDL_RenderTexture(renderer, texture, NULL, NULL)
                    || !SDL_RenderPresent(renderer)) {
                    snprintf(game->error, sizeof(game->error), "Intro frame output: %.194s", SDL_GetError());
                    result = INTRO_ERROR;
                    break;
                }
                ticks += frame.sequence.ticks;
                ++rendered;
            } else SDL_Delay(4);
            if (!audio_pump(audio, game)) {
                fprintf(stderr, "Introduction audio unavailable: %s\n", SDL_GetError());
                audio_close(audio);
            }
        }
    }
done:
    release_intro(intro, menu_handover && result == INTRO_COMPLETE);
    if (texture) SDL_DestroyTexture(texture);
    if (offscreen && !movie && result == INTRO_COMPLETE)
        printf("{\"intro_frames\":%u,\"intro_ticks\":%u}\n", rendered, ticks);
    return result;
}

IntroExit intro_play_menu(GameData *game, Audio *audio, SDL_Window *window, SDL_Renderer *renderer,
                          bool offscreen, bool replay) {
    return play(game, audio, window, renderer, offscreen, true, replay, 0);
}

IntroExit intro_play_movie(GameData *game, Audio *audio, SDL_Window *window, SDL_Renderer *renderer,
                          bool offscreen, unsigned id) {
    if (id > 99) return INTRO_ERROR;
    return play(game, audio, window, renderer, offscreen, false, false, id+1);
}

IntroExit intro_play(GameData *game, Audio *audio, bool offscreen) {
    if (!SDL_InitSubSystem(SDL_INIT_VIDEO)) {
        snprintf(game->error, sizeof(game->error), "Intro video: %.200s", SDL_GetError());
        return INTRO_ERROR;
    }
    SDL_Window *window = SDL_CreateWindow("Strahd Revisited", 960, 720,
                                         SDL_WINDOW_RESIZABLE | (offscreen ? SDL_WINDOW_HIDDEN : 0));
    branding_window_icon(window);
    SDL_Renderer *renderer = window ? SDL_CreateRenderer(window, "software") : NULL;
    if (window && renderer && !offscreen) SDL_RaiseWindow(window);
    IntroExit result = play(game, audio, window, renderer, offscreen, false, false, 0);
    if (renderer) SDL_DestroyRenderer(renderer);
    if (window) SDL_DestroyWindow(window);
    SDL_QuitSubSystem(SDL_INIT_VIDEO);
    return result;
}
