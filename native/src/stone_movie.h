#ifndef STONE_MOVIE_H
#define STONE_MOVIE_H

#include <SDL3/SDL.h>
#include "game_data.h"

/* member is an ISO path such as CINE/OPEN.DFA. The caller owns the renderer,
   sets a 4:3 presentation and handles a close request after playback. */
bool stone_movie_play(const GameData *game, const char *member, SDL_Renderer *renderer, bool *quit);

/* The ending reuses clips with different voice IDs and no ACT member. */
bool stone_movie_speech(const GameData *game, const char *member, SDL_Renderer *renderer,
                        bool *quit, unsigned voice);
bool stone_movie_cards(GameData *game, SDL_Renderer *renderer, bool *quit, bool won);

/* game owns the score bytes for the lifetime of the returned player. */
typedef struct StoneScore StoneScore;
typedef struct StoneVoice StoneVoice;
StoneVoice *stone_speak(const GameData *game, unsigned id);
void stone_silence(StoneVoice *voice);
StoneScore *stone_score_start(const GameData *game, unsigned track, unsigned sequence);
void stone_score_pump(StoneScore *score);
void stone_score_stop(StoneScore *score);

#endif
