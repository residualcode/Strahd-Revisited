#ifndef STRAHD_SCENE_H
#define STRAHD_SCENE_H

#include "game_data.h"
#include "npc.h"

#define SCENE_MAX_SPRITES 32
#define SCENE_MAX_OBJECTS 128
#define SCENE_MAX_LOCKS 64
#define SCENE_INVENTORY_CAPACITY 8

typedef struct {
    char id[32];
    unsigned width, height;
    uint32_t *pixels; /* Straight to framebuffer. Alpha zero is transparent. */
} SceneSprite;

typedef struct {
    char id[32];
    unsigned area, sprite;
    double x, y, height;
    bool portable, held;
} SceneObject;

typedef struct { unsigned area, x, y, key; } SceneLock;

typedef struct {
    SceneSprite sprites[SCENE_MAX_SPRITES];
    SceneObject objects[SCENE_MAX_OBJECTS];
    SceneLock locks[SCENE_MAX_LOCKS];
    unsigned sprite_count, object_count, lock_count;
    unsigned inventory[SCENE_INVENTORY_CAPACITY], inventory_count;
} Scene;

/* Load into an empty Scene. On failure it remains empty. */
bool scene_load(Scene *scene, GameData *game, const char *path, char error[160]);
void scene_free(Scene *scene);
bool scene_pickup(Scene *scene, unsigned object, unsigned area);
bool scene_drop(Scene *scene, unsigned slot, unsigned area, double x, double y);
const SceneObject *scene_missing_key(const Scene *scene, unsigned area, unsigned x, unsigned y);

typedef struct { double depth; int top, bottom; } SceneOccluder;
enum { SCENE_LIGHT_MAX = 508 };
typedef struct {
    double x, y, yaw, focal, eye_height;
    unsigned width, height;
    double pitch;
    double vertical_focal; /* Zero uses the horizontal focal length. */
    double setback; /* Player to optical origin, in tiles. */
    bool original_scale; /* DOS sprite scaler for installed artwork only. */
} SceneCamera;

static inline double scene_vertical_focal(const SceneCamera *camera) {
    return camera->vertical_focal ? camera->vertical_focal : camera->focal;
}

/* Original scaler coordinates in the 256-row aperture. Depth includes
   the eye setback. C+357df, 35850 and 36cf1 use an 8.8 divisor. */
typedef struct { int rows, lift; } SceneSpriteScale;

static inline SceneSpriteScale scene_sprite_scale(double depth, unsigned resource) {
    double biased=depth-0.125;
    if (biased<0x5800/65536.0 || biased>88) return (SceneSpriteScale){0};
    unsigned steps=179200u/((unsigned)(biased*256)*8);
    if (steps>127) steps=127;
    int lift=(int)steps/4;
    /* C+36d26 raises the bank immediately before the assassin frames. */
    int offset=resource>=279 && resource<315 ? (int)steps*2+lift : lift;
    return (SceneSpriteScale){4*((int)steps-lift/2),offset};
}

typedef struct { double forward, rise; } SceneSlope;
typedef enum { SCENE_HIT_NONE, SCENE_HIT_AUTHORED, SCENE_HIT_ORIGINAL } SceneHitKind;
typedef struct { SceneHitKind kind; unsigned index; } SceneHit;

bool scene_impact(GameData *game, const GdPlacement *target, const SceneCamera *camera,
                  double *x, double *y, double *scale);
bool scene_resource(const GameData *game, const GdMap *map, unsigned index, const SceneCamera *camera,
                    unsigned *definition, unsigned *selected);
SceneSlope scene_slope(const SceneCamera *camera, double screen_y);
SceneHit scene_pick(const Scene *scene, unsigned area, const SceneCamera *camera,
                    GameData *game, const GdMap *map, double forward_limit);
SceneHit scene_pick_at(const Scene *scene, unsigned area, const SceneCamera *camera,
                       GameData *game, const GdMap *map, double forward_limit, double x, double y);
typedef void (*SceneDrawRows)(const void *frame, unsigned first, unsigned end);

typedef struct {
    unsigned slot;
    GdPlacement pose;
    double right,up;
} WildlifeView;

/* Caller-owned sort space. Zero initialize and free storage with free().
   Optional visible surface depths are tightly packed at camera width. */
typedef struct {
    void *storage;
    unsigned capacity;
    /* Optional render-only 3x indexed view. Picks always use the DOS pose. */
    const GdSprite *replacement;
    unsigned placement;
    unsigned sprite_cutoff;
    bool span_dither, directional_items;
    bool sense_magic, sense_undead, sense_enemies;
    unsigned aura_phase;
    const NpcArea *encounter;
    unsigned creature_detail;
    bool spectral_light;
    unsigned wildlife_count;
    WildlifeView wildlife[8];
    bool enhanced_light;
    GdPlacement *missile;
    const GdMap *grove; /* Borrowed, render-only. Never part of hit testing. */
    const float *mist_edge;
    /* Optional presentation of background-only foliage. */
    const uint8_t *village_sign;
    unsigned canopy_shade;
    const uint32_t *grove_palette;
    const uint32_t *formation_palette; /* Refined Ivlis scenery only. */
    float grove_scale, grove_opacity;
    float breeze, wind_time;
    /* Optional synchronous dispatch. Each row must be drawn exactly once. */
    void (*dispatch)(void *context, SceneDrawRows draw, const void *frame);
    void *context;
    /* Game adapters can supply a different indexed canvas and ground origin.
       Coordinates are in the camera basis, dimensions in tiles per texel. */
    bool reverse_lateral;
    const GdSprite *(*resolve)(void *context, const GdPlacement *placement,
                               const SceneCamera *camera, unsigned *rows,
                               double *base, double *unit, double *width_scale);
    unsigned churchyard; /* Local exterior study, zero elsewhere. */
} SceneWorkspace;
void scene_draw_frame(const Scene *scene, unsigned area, const SceneCamera *camera,
                uint32_t *pixels, size_t stride, const SceneOccluder *walls,
                const float *pitched_depth, GameData *game, const GdMap *map, unsigned palette,
                const uint16_t light[SCENE_LIGHT_MAX+1],
                SceneWorkspace *workspace, float *surface_depth);

void scene_draw(const Scene *scene, unsigned area, const SceneCamera *camera,
                uint32_t *pixels, size_t stride, const SceneOccluder *walls,
                const float *pitched_depth, GameData *game, const GdMap *map, unsigned palette,
                const uint16_t light[SCENE_LIGHT_MAX+1]);

#endif
