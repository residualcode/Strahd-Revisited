#ifndef STRAHD_GAME_DATA_H
#define STRAHD_GAME_DATA_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include "original_data.h"

/* Stable preference values. The previous boolean maps to 0 and 1. */
typedef uint8_t WarriorMode;
enum { WARRIOR_ORIGINAL, WARRIOR_EXPANDED, WARRIOR_REVISED };

typedef struct { uint8_t *bytes; size_t size; uint32_t count; } GdArchive;
typedef struct { FILE *stream; uint64_t offset; size_t size; } GdMedia;
typedef struct { unsigned archive, index, width, height, count, codec; } GdImageRef;
#define GD_SPRITE_ROWS 128
typedef struct {
    uint16_t *texels; /* Zero is transparent. An occupied texel stores 0x100 | palette index. */
    unsigned width;
    int anchor_x; /* Horizontal origin relative to the stored left column. */
    bool loaded;
    bool has_pixels;
    unsigned rows;
} GdSprite;
typedef struct {
    uint32_t record_offset; /* Stable byte offset relative to this original level entry. */
    uint8_t raw[10];        /* Original type-1 record, including flags and animation state. */
    unsigned x, y, initial_closedness; /* raw[6]: 0 is open, 8 is closed. */
} GdDoor;
typedef struct {
    uint32_t record_offset;
    uint8_t raw[10];
} GdCellEvent;
typedef struct {
    unsigned resource, width;
    int heading, top;
} GdSkyElement;
typedef struct {
    unsigned strip_base, count;
    GdSkyElement *elements;
} GdSky;
typedef enum {
    GD_PLACEMENT_NPC,
    GD_PLACEMENT_AUXILIARY,
    GD_PLACEMENT_OBJECT,
    GD_PLACEMENT_KIND_COUNT
} GdPlacementKind;
typedef struct {
    uint32_t record_offset; /* Stable within a level entry. */
    uint32_t x_fixed, y_fixed; /* Raw unsigned 16.16 coordinates. */
    uint16_t type_id; /* On-disk ID before any runtime remapping. */
    uint16_t frame_offset; /* Runtime pose relative to its archive base frame. */
    uint8_t pose_heading, pose_views; /* Runtime only. Zero views means a fixed frame. */
    GdPlacementKind kind;
    bool in_bounds;
    bool hidden; /* Runtime presentation state. */
    bool player_drop, identified;
    uint8_t raw[11];
} GdPlacement;
typedef struct {
    unsigned width, height;
    uint16_t *cells;
    uint16_t materials[4][64];
    uint16_t *stone_faces; /* Optional per-sector Stone Prophet wall panels. */
    int floor_slot, ceiling_slot;
    unsigned sky_type, sky_color, floor_color, upper_height, music_track, sprite_cutoff;
    int16_t rest_types[3]; /* D+258aa, in search order. */
    int16_t *plane_overrides; /* Positive floor slot + 1, negative ceiling slot + 1. */
    GdDoor *doors;
    unsigned door_count;
    int32_t *door_by_cell;  /* All original type-1 records; -1 means none. */
    GdCellEvent *events;
    unsigned *event_columns; /* One range per original column, plus the end index. */
    GdPlacement *placements;
    unsigned placement_count;
} GdMap;
typedef enum { GD_STRAHD, GD_STONE, GD_MENZOBERRANZAN } GdGameId;
typedef struct {
    char directory[4096], error[256];
    OriginalTables original;
    GdGameId game_id;
    const char *disc_name; /* NULL retains Strahd disc discovery. */
    GdArchive resources[11], levels, npc_definitions, object_definitions;
    GdArchive dialogue_archive, text_archive;
    unsigned stone_banks[11];
    uint32_t palettes[96][256];
    unsigned palette_count, image_count;
    unsigned interface_base, equipment_art_base, portrait_base;
    GdImageRef *images;
    GdSprite *sprites;
    unsigned npc_sprite_base, scenery_sprite_base, object_sprite_base;
    unsigned npc_sound_base, world_sound_base, spell_sound_base;
    unsigned cinematic_sound_base, speech_base;
    unsigned roland_music_offset;
    bool sound_bases_available;
    unsigned plane_base, sky_count, scenery_count;
    GdSky *skies;
    uint8_t *scenery;
    unsigned dialogue_base, dialogue_art_base;
    bool sprite_bases_available;
    bool dialogue_base_available;
    /* Active Strahd session rules. Excluded from saves and original records. */
    bool improved_archery, improved_weapons, improved_multiclass, improved_saves, improved_companions;
    bool expanded_thief;
    WarriorMode expanded_warrior;
    bool improved_equipment, improved_lockpicking;
    bool bard_mode, druid_mode; /* Session only, Enhanced Strahd. */
} GameData;

bool gd_open_stone(GameData *game, const char *directory);
bool gd_load_placements(GameData *game, GdMap *map, const uint8_t *entry,
                        const size_t section_offsets[7], const unsigned count_offsets[3]);
bool gd_open_resources(GameData *game, GdGameId id, const char *directory, const char *disc,
                       unsigned archives, unsigned palettes, unsigned npc_stride);
bool gd_unpack(GameData *game, const uint8_t *source, size_t length, uint8_t *output, size_t expected);
bool gd_sprite_columns(const uint8_t *data, size_t size, GdSprite *result, unsigned rows);
bool gd_open(GameData *game, const char *directory);
bool gd_open_with_original(GameData *game, const char *directory, const char *original_directory);
FILE *gd_open_file(const char *path);
void gd_close(GameData *game);
bool gd_entry(const GdArchive *archive, unsigned index, const uint8_t **bytes, size_t *size);
bool gd_dialogue_script(GameData *game, unsigned conversation, const uint8_t **bytes, size_t *size);
bool gd_text(GameData *game, unsigned id, char *text, size_t capacity);
bool gd_decode_image(GameData *game, unsigned image, uint8_t **pixels, unsigned *width, unsigned *height);
bool gd_eyepatch(GameData *game, uint8_t **out);
bool gd_herald(GameData *game, unsigned panel, uint8_t **out);
bool gd_barovia_sign(GameData *game, unsigned panel, uint8_t **out);
bool gd_tome_page(GameData *game, unsigned fragments, uint8_t **out);
bool gd_stone_handout(GameData *game, unsigned index, uint8_t **out);
bool gd_portrait_layer(GameData *game, unsigned offset, unsigned x, unsigned y, uint8_t *base);
bool gd_dialogue_image(GameData *game, unsigned offset, unsigned width, unsigned height, uint8_t **out);
bool gd_decode_font(GameData *game, unsigned id, uint8_t **pixels, uint8_t widths[128],
                    unsigned *width, unsigned *height, uint8_t *transparent);
bool gd_open_media(const GameData *game, const char *member, GdMedia *media);
bool gd_read_media(const GdMedia *media, size_t offset, void *bytes, size_t length);
void gd_close_media(GdMedia *media);
bool gd_decode_texture(GameData *game, unsigned index, uint8_t **pixels, unsigned *width, unsigned *height);
unsigned gd_plane_resource(const GameData *game, int slot);
bool gd_placement_sprite(const GameData *game, const GdPlacement *placement,
                         unsigned *definition, unsigned *resource);
unsigned gd_npc_light_offset(const GameData *game, unsigned definition);
void gd_project_scenery(const GameData *game, GdMap *map, uint64_t ticks);
bool gd_stone_panel(GameData *game, unsigned resource, GdSprite *panel);
const GdSprite *gd_sprite(GameData *game, unsigned resource);
bool gd_load_map(GameData *game, unsigned index, GdMap *map);
int gd_door_index(const GdMap *map, int x, int y);
const GdCellEvent *gd_cell_event(const GdMap *map, int x, int y);
bool gd_switch_texel(const GameData *game, unsigned texture, unsigned u, unsigned v);
bool gd_area_actions(const GameData *game, unsigned level, unsigned group,
                     const uint8_t **actions, unsigned *count);
unsigned gd_map_palette(const GameData *game, unsigned index);
void gd_free_map(GdMap *map);
bool gd_verify(GameData *game, FILE *report);

#endif
