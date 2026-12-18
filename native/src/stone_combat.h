#ifndef MIST_STONE_COMBAT_H
#define MIST_STONE_COMBAT_H
#include "game_data.h"

struct StoneHero;
typedef struct {
    unsigned roll, damage;
    int needed;
    bool hit;
} StoneStrike;

/* One ordinary attack, no active spells or special effects. A zero roll
   signals an unsupported attack. The caller owns timers and hit points.
   Use UINT16_MAX for an empty equipment slot. */
int stone_thac0(const struct StoneHero *hero);
unsigned stone_award(const GameData *game, unsigned type, struct StoneHero *party);
bool stone_enemy(const GameData *game, unsigned type);
unsigned stone_enemy_hp(const GameData *game, unsigned type, uint32_t *rng);
unsigned stone_recovery(const GameData *game, unsigned weapon);
StoneStrike stone_melee(const GameData *game, unsigned type, const struct StoneHero *hero,
                        unsigned weapon, uint32_t *rng);
StoneStrike stone_retaliate(const GameData *game, unsigned type, const struct StoneHero *hero,
                            unsigned armor, unsigned shield, uint32_t *rng);
#endif
