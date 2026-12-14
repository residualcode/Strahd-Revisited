#include "classic_input.h"
#include "profile.h"
#include "hud.h"

#include <stdlib.h>
#include <math.h>

/* Bounds from CODE.2 D+0xa6dc and D+0xa730, in raw VGA coordinates.
   The command numbers are forward/back, turn, strafe, run and diagonal. */
static bool inside(const OriginalRegion *region, int x, int y) {
    return x >= region->left && x <= region->right && y >= region->top && y <= region->bottom;
}

static ClassicHit motion(const OriginalRegion *region) {
    int direction = region->sign;
    ClassicHit hit = {.action = CLASSIC_MOTION};
    switch (region->command) {
    case 0: hit.forward = -direction; break;
    case 1: hit.turn = direction; break;
    case 2: hit.strafe = direction; break;
    case 3: hit.forward = -direction; hit.fast = true; break;
    case 4: hit.forward = 1; hit.turn = direction; break;
    }
    return hit;
}

ClassicHit classic_hud_hit(const GameData *game, int x, int y) {
    return classic_party_hit(game, x, y, CAMPAIGN_FOUNDERS);
}

ClassicHit classic_party_hit(const GameData *game, int x, int y, unsigned members) {
    if (x >= 32 && x <= 287 && y >= 4 && y <= 259) return (ClassicHit){.action = CLASSIC_WORLD};
    const OriginalRegion *buttons = game->original.classic_buttons;
    for (unsigned i = 0; i < sizeof(game->original.classic_buttons)/sizeof(*buttons); ++i)
        if (inside(&buttons[i], x, y)) return motion(&buttons[i]);
    /* C+0x229cc, D+0xd684. Inactive columns receive no clicks. */
    for (unsigned member = 0; member < members && member < PARTY_CAPACITY; ++member) {
        int column = x-HUD_PORTRAIT_X-(int)hud_party_offset(member);
        if (y >= 312 && y <= 391 && column >= 0 && column <= 47)
            return (ClassicHit){.action = CLASSIC_PORTRAIT, .member = member};
        if (y < 276 || y > 307) continue;
        if (column >= 0 && column <= 15)
            return (ClassicHit){.action = CLASSIC_HAND, .member = member, .hand = 0};
        if (column >= 17 && column <= 31)
            return (ClassicHit){.action = CLASSIC_SPELLBOOK, .member = member};
        if (column >= 33 && column <= 48)
            return (ClassicHit){.action = CLASSIC_HAND, .member = member, .hand = 1};
    }
    return (ClassicHit){0};
}

bool classic_mode_button(int x, int y) {
    /* The movement mode switch is region 19 of the DOS click dispatcher. */
    return x >= 140 && x <= 179 && y >= 275 && y <= 289;
}

ClassicTravelStep classic_relative_step(ClassicTravel *travel) {
    /* DOS 1ae70, 200dc and 2e120. Treat SDL relative units as mickeys. */
    int x = (int)fmax(-8192, fmin(8192, travel->dx));
    int y = (int)fmax(-160, fmin(160, travel->dy));
    travel->dx = travel->dy = 0;
    if (travel->advance) {
        int next = (travel->advance_delta ? travel->advance_delta : y)-8;
        travel->advance_delta = next < -160 ? -160 : next;
        y = travel->advance_delta;
    } else travel->advance_delta = 0;
    int count = (int)floor(x*10.0/8)+travel->yaw_remainder;
    int angle = count/20;
    travel->yaw_remainder = count%20;
    if (travel->discrete) {
        return (ClassicTravelStep){(y < 0)-(y > 0), 90*((angle < 0)-(angle > 0))};
    }
    int distance = abs(y)*(y < 0 ? 3000 : 2000);
    /* C+0x2df62 caps this band only when the high word is zero. */
    if (distance >= 0xb000 && distance < 0x10000) distance = 0xafff;
    return (ClassicTravelStep){(y > 0 ? -distance : distance)/65536.0, -angle};
}

ClassicHit classic_steer(const GameData *game, int x, int y) {
    /* The original drag clamps to the steering aperture before lookup. */
    if (x < 17) x = 17;
    if (x > 287) x = 287;
    if (y < 4) y = 4;
    if (y > 259) y = 259;
    const OriginalRegion *steering = game->original.classic_steering;
    for (unsigned i = 0; i < sizeof(game->original.classic_steering)/sizeof(*steering); ++i) {
        if (!inside(&steering[i], x, y)) continue;
        ClassicHit hit = motion(&steering[i]);
        hit.cursor = 3+(int)i;
        return hit;
    }
    return (ClassicHit){0};
}

void classic_cursor_draw(ClassicCursor *cursor, GameData *game, uint32_t *frame, unsigned palette,
                         int x, int y, unsigned shape) {
    enum { WIDTH = 16, HEIGHT = 32, SHAPES = 11 };
    if (!cursor->checked) {
        cursor->checked = true;
        unsigned id = game->interface_base+0x2f, w, h;
        const uint8_t *raw;
        size_t length;
        if (gd_entry(&game->resources[0], id, &raw, &length) && length >= 13) {
            for (unsigned i = 0; i < game->image_count; ++i) {
                if (game->images[i].archive || game->images[i].index != id) continue;
                if (game->images[i].width == WIDTH && game->images[i].height == HEIGHT
                    && game->images[i].count == SHAPES
                    && gd_decode_image(game, i, &cursor->pixels, &w, &h)) cursor->transparent = raw[10];
                break;
            }
        }
    }
    if (!cursor->pixels || palette >= game->palette_count || shape >= SHAPES) return;
    const uint8_t *art = cursor->pixels+shape*WIDTH*HEIGHT;
    for (int dy = 0; dy < HEIGHT && y+dy < CLASSIC_H; ++dy) {
        if (y+dy < 0) continue;
        for (int dx = 0; dx < WIDTH && x+dx < CLASSIC_W; ++dx) {
            unsigned index = art[dy*WIDTH+dx];
            if (x+dx >= 0 && index != cursor->transparent)
                frame[(y+dy)*CLASSIC_W+x+dx] = game->palettes[palette][index];
        }
    }
}
