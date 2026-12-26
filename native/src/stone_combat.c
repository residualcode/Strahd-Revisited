#include "stone_combat.h"
#include "stone.h"

/* CODE.2 object offsets and supported cases in docs/assignments/SP002-combat.md. */
static const uint8_t *record(const GdArchive *table, unsigned id, unsigned stride) {
    if (!table->bytes || id >= table->count || table->size < 4 ||
        id >= (table->size-4)/stride) return NULL;
    return table->bytes + 4 + id*stride;
}

static const uint8_t *item(const GameData *game, unsigned id) {
    return record(&game->object_definitions, id, 65);
}

static const uint8_t *enemy(const GameData *game, unsigned type) {
    if (game->game_id != GD_STONE) return NULL;
    switch (type) {
    case 1: case 2: case 3: case 5: case 6: case 7: case 8: case 9: case 10: case 11:
    case 12: case 13: case 19: case 20: case 22: case 23: case 25: case 26: case 29: case 31: break;
    default: return NULL;
    }
    const uint8_t *npc = record(&game->npc_definitions, type, 88);
    return npc && npc[48] && ((npc[30] && npc[31]) || (npc[33]&12)) ? npc : NULL;
}

bool stone_enemy(const GameData *game, unsigned type) {
    return enemy(game, type) != NULL;
}

/* C+431c6 and C+29ed0. Every die gets its own addition and the flat
   modifier is applied once. Clamp after all dice have been summed. */
static unsigned dice(uint32_t *rng, unsigned count, unsigned sides, int per_die, int flat) {
    int total = flat;
    for (unsigned i = 0; i < count; ++i) {
        *rng = *rng * UINT32_C(0x41c64e6d) + 12345u;
        unsigned sample = (*rng >> 16) & 32767;
        total += 1 + (int)((sample*sides) >> 15) + per_die;
    }
    return total > 0 ? (unsigned)total : 1;
}

unsigned stone_enemy_hp(const GameData *game, unsigned type, uint32_t *rng) {
    const uint8_t *npc = enemy(game, type);
    /* C+33660: the starting parties use the <=6 mean-class-level branch. */
    /* +2a470 and +2a49f rewrite Dust Devil and Grave Elemental definitions.
       The first instance on a fresh game rolled before the rewrite. */
    return npc && rng ? dice(rng, type==8 ? 6 : type==13 ? 8 : npc[48], 8, 0, 0) : 0;
}

unsigned stone_recovery(const GameData *game, unsigned weapon) {
    if (weapon == UINT16_MAX) return 18;
    const uint8_t *w = item(game, weapon);
    if (!w || (w[47] != 9 && w[47] != 10 && weapon != 191) || !w[56] || !w[57]) return 0;
    return 9u*w[54];
}

static bool active_class(const StoneHero *hero, unsigned i) {
    return hero->classes[i] < 6 && hero->levels[i] && hero->levels[i] != UINT16_MAX;
}

/* C+131ac picks the highest level, keeping the earlier class on a tie. */
int stone_thac0(const StoneHero *hero) {
    unsigned best = 0, kind = 0;
    for (unsigned i = 0; i < 3; ++i) {
        unsigned level = hero->levels[i];
        if (active_class(hero, i) && level <= 20 && level > best) {
            kind = hero->classes[i];
            best = level;
        }
    }
    if (!best) return -1;
    if (kind == 3) return 20 - 2*(int)(best/3);
    if (kind == 4) return 20 - (int)(best/3);
    if (kind == 5) return 20 - (int)(best/2);
    return 20 - (int)best;
}

/* D+133e0, D+133f9 and the two different exceptional-strength branches.
   Limit table coverage to the player character creation range. */
static int strength_attack(unsigned str, unsigned percentile) {
    if (str == 18 && percentile) return percentile <= 50 ? 1 : percentile <= 99 ? 2 : 3;
    if (str < 8) return -(int)((9-str)/2);
    return str < 17 ? 0 : str <= 18 ? 1 : 3;
}

static int strength_damage(const StoneHero *hero) {
    unsigned str = hero->stats[0], percentile = hero->stats[6];
    for (unsigned i = 0; str == 18 && i < 3; ++i) {
        unsigned c = hero->classes[i];
        if (active_class(hero, i) && (c <= 2 || c == 5))
            return percentile <= 75 ? 3 : percentile <= 90 ? 4 : percentile <= 99 ? 5 : 6;
    }
    if (str < 6) return str < 3 ? -2 : -1;
    if (str < 16) return 0;
    return str < 18 ? 1 : str == 18 ? 2 : 7;
}

static StoneStrike check_hit(uint32_t *rng, int needed) {
    StoneStrike result = {0};
    result.roll = dice(rng, 1, 20, 0, 0);
    result.needed = needed;
    result.hit = result.roll == 20 || (result.roll != 1 && (int)result.roll >= needed);
    return result;
}

StoneStrike stone_melee(const GameData *game, unsigned type, const StoneHero *hero,
                        unsigned weapon, uint32_t *rng) {
    const uint8_t *npc = enemy(game, type);
    if (!npc || !hero || !rng || !stone_recovery(game, weapon)) return (StoneStrike){0};
    unsigned str = hero->stats[0];
    int base = stone_thac0(hero);
    if (base < 0 || str < 2 || str > 19 || hero->stats[6] > 100) return (StoneStrike){0};
    const uint8_t *w = item(game, weapon);
    int enchantment = w ? w[55] : 0;
    /* C+10b5b adds this byte to the required roll. C+13f19 also
       adds it to damage. +10c36 penalizes a blinded founder's roll
       before the 1 and 20 checks, including on a natural twenty. */
    StoneStrike result = check_hit(rng, base + enchantment - (int8_t)npc[49]
                                  - strength_attack(str, hero->stats[6]));
    if (hero->blind) {
        int adjusted=(int)result.roll-4;
        result.hit=adjusted>1 && adjusted>=result.needed;
    }
    if (!result.hit || (type==23 && !enchantment)) return result;
    /* +343e0 and +13f48 select the large-target dice for Dark Nagas,
       Desert Trolls, Dust Devils and Grave Elementals. The original applies immunity after rolling damage. */
    const uint8_t *die=w ? w+((type==3 || type==5 || type==8 || type==13 || type==19 || type==26) ? 59 : 56) : NULL;
    result.damage=dice(rng,die ? die[0] : 1,die ? die[1] : 2,die ? die[2] : 0,
                       strength_damage(hero)+enchantment);
    /* +10cf4 and +10d5d. Ordinary weapons are ineffective, and even a
       +1 weapon fails against NPC row 8 (word +80 is 21). */
    if (((type==8 || type==26) && enchantment<2) ||
        ((type==13 || type==19) && !enchantment)) result.damage=0;
    /* +10d6c and +10da3. Row 1 has both resistance bits. */
    if (type==1) result.damage=enchantment>=3 ? result.damage/2 : 0;
    return result;
}

static int dexterity_ac(unsigned dex) {
    if (dex < 7) return 7 - (int)dex;
    if (dex <= 14) return 0;
    return dex >= 18 ? -4 : 14 - (int)dex;
}

static int equipment_ac(const uint8_t *row) {
    if (!row) return 0;
    return (int8_t)row[52] - (row[47] >= 2 && row[47] <= 8 ? row[55] : 0);
}

StoneStrike stone_retaliate(const GameData *game, unsigned type, const StoneHero *hero,
                            unsigned armor, unsigned shield, uint32_t *rng) {
    const uint8_t *npc = enemy(game, type);
    if (!npc || !npc[30] || !npc[31] || !hero || !rng || hero->stats[1] < 2 || hero->stats[1] > 19)
        return (StoneStrike){0};
    const uint8_t *body = item(game, armor), *hand = item(game, shield);
    if ((!body && armor != UINT16_MAX) || (!hand && shield != UINT16_MAX))
        return (StoneStrike){0};
    int ac = 10 + dexterity_ac(hero->stats[1]) + equipment_ac(body) + equipment_ac(hand);
    /* C+10ee6 has a further subtraction after computing NPC target minus AC. */
    int attack=type==8 ? 15 : type==13 ? 13 : npc[50]; /* C+2a47e, +2a4ad */
    StoneStrike result = check_hit(rng, attack - ac - 2);
    if (result.hit) result.damage = dice(rng, npc[30], type==13 ? 8 : npc[31], npc[32], 0);
    return result;
}

/* C+34a14 reads the same byte for classes 3 and 4. In particular do
   not substitute a different ability from tabletop class rules. */
static bool experience_bonus(const StoneHero *hero, unsigned kind) {
    const unsigned *stat = hero->stats;
    switch (kind) {
    case 0: return stat[0] >= 16;
    case 1: return stat[0] >= 16 && stat[5] >= 16;
    case 2: return stat[0] >= 16 && stat[1] >= 16 && stat[4] >= 16;
    case 3:
    case 4: return stat[3] >= 16;
    case 5: return stat[1] >= 16;
    default: return false;
    }
}

static unsigned share(unsigned amount, unsigned recipients) {
    unsigned result = (amount + recipients/2)/recipients;
    return result ? result : 1;
}

/* C+139f3 awards triple the 16-bit NPC value. The caller must pass the
   two founding characters once per death. Advancement is separate. */
unsigned stone_award(const GameData *game, unsigned type, StoneHero *party) {
    const uint8_t *npc = enemy(game, type);
    if (!npc || !party) return 0;
    unsigned classes[2] = {0}, eligible = 0;
    for (unsigned i = 0; i < 2; ++i) {
        const StoneHero *hero = party+i;
        if (!hero->hp || hero->race == 6 || (hero->race == 9 && hero->levels[0] == 7))
            continue;
        for (unsigned j = 0; j < 3; ++j) classes[i] += active_class(hero, j);
        if (classes[i]) ++eligible;
    }
    if (!eligible) return 0;
    unsigned total = 3u*(type==8 ? 500 : type==13 ? 3000 : npc[52] + 256u*npc[53]); /* C+2a478 */
    for (unsigned i = 0; i < 2; ++i) {
        if (!classes[i]) continue;
        StoneHero *hero = party+i;
        unsigned base = share(share(total, eligible), classes[i]);
        for (unsigned j = 0; j < 3; ++j) {
            if (!active_class(hero, j) || hero->levels[j] >= 19) continue;
            unsigned gain = base;
            if (experience_bonus(hero, hero->classes[j])) gain += (base+5)/10;
            hero->xp[j] += gain;
        }
    }
    return total;
}
