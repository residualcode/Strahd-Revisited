#ifndef MIST_STONE_MAP_H
#define MIST_STONE_MAP_H
#include "game_data.h"

/* Load one LEVELS.DAT entry. Free successful results with gd_free_map. */
bool stone_load_map(GameData *game, unsigned index, GdMap *map);
/* Face in direction of travel (+X, +Y, -X, -Y). Use hit-cell coordinates,
   as the desert resolves local textures independently in each 64x64 region. */
unsigned stone_texture(const GdMap *map, int x, int y, unsigned face, unsigned half, unsigned upper);
bool stone_upper(const GdMap *map, int x, int y);
bool stone_walkable(const GdMap *map, int x, int y);
/* Ground travel permission for a type-9 record. */
bool stone_crossing_open(const GameData *game, const GdMap *map, unsigned index, int x, int y, bool sealed_passage_open);
bool stone_can_cross(const GameData *game, const GdMap *map, unsigned index, int x, int y);
/* Query the attempted destination before collision. Validate the returned
   coordinates against the new map before replacing the current one. */
bool stone_transition(const GdMap *map, int x, int y, unsigned *level, int *to_x, int *to_y);

#endif
