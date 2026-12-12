#ifndef STRAHD_CINEMATIC_H
#define STRAHD_CINEMATIC_H

#include "game_data.h"

enum { CINE_W = 320, CINE_H = 400, CINE_PIXELS = CINE_W*CINE_H, CINE_PALETTE = 768, CINE_CUES = 32 };
typedef enum { CINE_MUSIC = 5, CINE_EFFECT = 6, CINE_CAPTION = 7, CINE_VOICE = 9 } CineCueKind;
typedef struct { CineCueKind kind; unsigned id, argument; } CineCue;
typedef struct {
    CineCue cues[CINE_CUES];
    unsigned count, ticks;
} CineFrame;
typedef struct {
    GdMedia file;
    size_t offset;
    unsigned frames, next, short_ticks, image_ticks;
    uint8_t *pixels, *scratch;
    uint8_t palette[CINE_PALETTE];
    const char *error;
} Cinematic;
typedef enum { CINE_ERROR, CINE_FRAME, CINE_END } CineResult;

bool cinematic_open(Cinematic *cine, const GameData *game, unsigned id);
void cinematic_close(Cinematic *cine);
CineResult cinematic_next(Cinematic *cine, CineFrame *frame);
uint32_t cinematic_rgb(const uint8_t *color);
uint64_t cinematic_ns(unsigned ticks);

#endif
