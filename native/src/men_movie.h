#ifndef MEN_MOVIE_H
#define MEN_MOVIE_H
#include "game_data.h"
typedef struct {
    uint8_t *data;
    size_t size, offset;
    unsigned remaining,height,frame,delay;
    uint8_t planes[320*400];
    uint32_t palette[256];
} MenMovie;
bool men_movie_open(MenMovie *movie, GameData *data, const char *path);
bool men_movie_next(MenMovie *movie,uint32_t *frame);
#endif
