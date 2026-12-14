#ifndef STRAHD_INTRO_H
#define STRAHD_INTRO_H

#include "audio.h"
#include "cinematic.h"

typedef struct Intro Intro;
struct SDL_Window;
struct SDL_Renderer;
typedef enum { INTRO_COMPLETE, INTRO_SKIP, INTRO_QUIT, INTRO_ERROR, INTRO_FINISHED } IntroExit;

typedef struct {
    const uint32_t *pixels;
    CineFrame sequence;
    IntroKind kind;
    unsigned asset, frame, brightness;
} IntroFrame;

Intro *intro_create(GameData *game, Audio *audio);
void intro_destroy(Intro *intro);
CineResult intro_next(Intro *intro, IntroFrame *frame);
IntroExit intro_poll(struct SDL_Window *window, Audio *audio);
IntroExit intro_play(GameData *game, Audio *audio, bool offscreen);
IntroExit intro_play_menu(GameData *game, Audio *audio, struct SDL_Window *window,
                          struct SDL_Renderer *renderer, bool offscreen, bool replay);
IntroExit intro_play_credits(GameData *game, Audio *audio, struct SDL_Window *window,
                             struct SDL_Renderer *renderer, bool offscreen);
IntroExit intro_play_movie(GameData *game, Audio *audio, struct SDL_Window *window,
                          struct SDL_Renderer *renderer, bool offscreen, unsigned id);

#endif
