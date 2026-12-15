#ifndef STRAHD_SCENE_H
#define STRAHD_SCENE_H

#include "game_data.h"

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
} SceneCamera;

static inline double scene_vertical_focal(const SceneCamera *camera) {
    return camera->vertical_focal ? camera->vertical_focal : camera->focal;
}

typedef struct { double forward, rise; } SceneSlope;
typedef enum { SCENE_HIT_NONE, SCENE_HIT_AUTHORED, SCENE_HIT_ORIGINAL } SceneHitKind;
typedef struct { SceneHitKind kind; unsigned index; } SceneHit;

bool scene_resource(const GameData *game, const GdPlacement *placement, const SceneCamera *camera,
                    unsigned *definition, unsigned *selected);
SceneSlope scene_slope(const SceneCamera *camera, double screen_y);
SceneHit scene_pick(const Scene *scene, unsigned area, const SceneCamera *camera,
                    GameData *game, const GdMap *map, double forward_limit);
SceneHit scene_pick_at(const Scene *scene, unsigned area, const SceneCamera *camera,
                       GameData *game, const GdMap *map, double forward_limit, double x, double y);
/* Caller-owned sort space. Zero initialize and free storage with free().
   Optional visible surface depths are tightly packed at camera width. */
typedef struct {
    void *storage;
    unsigned capacity;
    /* Optional render-only 3x indexed view. Picks always use the DOS pose. */
    const GdSprite *replacement;
    unsigned placement;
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
