#ifndef STRAHD_CLASSIC_INPUT_H
#define STRAHD_CLASSIC_INPUT_H

#include "game_data.h"

typedef enum {
    CLASSIC_NONE, CLASSIC_WORLD, CLASSIC_MOTION, CLASSIC_PORTRAIT, CLASSIC_HAND, CLASSIC_SPELLBOOK
} ClassicAction;

typedef struct {
    ClassicAction action;
    int member, hand, cursor;
    double forward, strafe, turn;
    bool fast;
} ClassicHit;

typedef struct {
    int x, y;
    unsigned item; /* Current area's placement index plus one. */
    bool active, visible, held, steering;
} ClassicPointer;

typedef struct {
    bool relative, discrete, advance;
    int yaw_remainder, advance_delta;
    double dx, dy, repeat;
} ClassicTravel;

typedef struct {
    double distance;
    int turn_degrees;
} ClassicTravelStep;

typedef struct {
    uint8_t *pixels;
    uint8_t transparent;
    bool checked;
} ClassicCursor;

ClassicHit classic_party_hit(const GameData *game, int x, int y, unsigned members);
ClassicHit classic_hud_hit(const GameData *game, int x, int y);
ClassicHit classic_steer(const GameData *game, int x, int y);
bool classic_mode_button(int x, int y);
ClassicTravelStep classic_relative_step(ClassicTravel *travel);
void classic_cursor_draw(ClassicCursor *cursor, GameData *game, uint32_t *frame, unsigned palette,
                         int x, int y, unsigned shape);

#endif
