#ifndef STRAHD_RUNTIME_ORIGINAL_TABLES_H
#define STRAHD_RUNTIME_ORIGINAL_TABLES_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

enum { ORIGINAL_CONTAINERS = 62, ORIGINAL_CONTAINER_SLOTS = 8 };

typedef struct { int top, left, bottom, right, command, sign; } OriginalRegion;
typedef struct { unsigned base, u0, v0, u1, v1; } OriginalSwitchBounds;
typedef struct { int x, y; } OriginalPosition;
typedef struct { uint8_t race, profession, count; int16_t items[14]; } OriginalStartingKit;
typedef struct { uint8_t address[3]; unsigned length; uint8_t data[9]; } OriginalRolandMessage;

typedef enum { INTRO_MOVIE, INTRO_BLACK, INTRO_STILL } IntroKind;
typedef struct {
    IntroKind kind;
    unsigned asset, palette, x, y, ticks;
    int music;
} IntroStep;

typedef struct {
    /* Ten external CODE.2 roster records, kept separate from SAVE01. */
    uint8_t roster[10][0x248];
    OriginalRegion classic_buttons[7], classic_steering[8];
    OriginalSwitchBounds switch_bounds[17];
    uint8_t map_palettes[32], daylight[24], solid_sky[11];
    int celestial_heading[24], celestial_top[24];
    uint8_t container_size[ORIGINAL_CONTAINERS], container_kind[ORIGINAL_CONTAINERS];
    uint8_t container_limit[ORIGINAL_CONTAINERS];
    int16_t container_items[ORIGINAL_CONTAINERS][ORIGINAL_CONTAINER_SLOTS];
    uint16_t xp_thresholds[6][20];
    uint16_t load_limits[22][5]; /* STR 2..18, then five exceptional bands. */
    int8_t dexterity_armor[20], strength_attack[25], strength_damage[25];
    int8_t turning[24], drain_constitution[45];
    uint8_t drain_dice[6];
    uint8_t saving_targets[2][4][20];
    uint8_t mage_slots[20][8], priest_slots[20][8], paladin_slots[20][8], wisdom_bonus[8][8], intelligence_tiers[21];
    uint8_t book_entries[2][8];
    uint8_t scroll_spell[35], known_limit[21];
    uint8_t missile_dice[9][4], missile_launch[9];
    OriginalStartingKit starting_kits[15*6];
    size_t starting_kit_count;
    int32_t creation_constitution[41];
    uint8_t creation_dice[6], creation_bounds[6][6][2], creation_minima[6][6], creation_ages[6][3];
    int8_t creation_modifiers[6][6];
    OriginalPosition title_positions[9], title_entrance[4];
    int title_option_edges[5];
    IntroStep intro_steps[7];
    uint8_t credit_underline[192];
    OriginalPosition cards[15], hud_trim[12];
    uint8_t deal[10];
    OriginalRolandMessage roland_setup[4];
    uint8_t roland_controls[5][2], roland_programs[8];
} OriginalTables;

/* Assign out only after all three exact DOS inputs have been validated and decoded. */
uint8_t *original_stone_adventure(const char *directory, char *error, size_t size);
uint8_t *original_stone_creator(const char *directory, char *error, size_t size);
bool original_tables_load(OriginalTables *out, const char *directory, char *error, size_t error_size);

#endif
