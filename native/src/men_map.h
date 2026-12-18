#ifndef MEN_MAP_H
#define MEN_MAP_H
#include "game_data.h"
#include "men_data.h"

enum { MEN_LEVELS=56 };

typedef struct MenMap {
    GdMap grid;
    int level, bank, palette, altitude;
    bool passweb;
    int wall_base;
    uint64_t switches;
    int ceiling, floor; /* Absolute RES4 slots or -1 for no plane. */
    int walls[64][4][4];
    const uint8_t *actions; /* 50 groups by 26 bytes, section 5. */
    const uint8_t *entry; /* Borrowed from MenData, including 16-byte events. */
} MenMap;

/* Load into a fresh structure and release with men_free_map. */
bool men_load_map(MenData *d, int level, MenMap *m);
void men_free_map(MenMap *m);
int men_sprite_id(MenData *d, const GdPlacement *p);
bool men_passable(const MenMap *m, int x, int y);
bool men_scenery_blocks(MenData *d, const MenMap *m, double x, double y);
int men_wall(const MenMap *m, int x, int y, int face, int half, int upper);
const uint8_t *men_event(const MenMap *m, int x, int y, int type);
bool men_portal(const MenMap *m, int x, int y, int *level, int *tx, int *ty, int *degrees);
#endif
