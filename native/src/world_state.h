#ifndef STRAHD_WORLD_STATE_H
#define STRAHD_WORLD_STATE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* Native runtime state only. It owns no GameData/GdMap pointers and writes no files. */
typedef struct {
    uint32_t area_id;
    uint32_t original_record_id;
    double fraction;       /* 0 = closed, 1 = fully open; independent of original encoding. */
    bool target_open;
    bool moving;
    bool seal_changed; /* XOR with the source record’s 0x40 bit. */
} WorldDoor;

typedef enum { WORLD_CELL_MATERIAL, WORLD_EVENT_FLAGS, WORLD_OBJECT_TAKEN } WorldChangeKind;
typedef struct {
    uint32_t area_id;
    uint32_t cell_or_record; /* Grid index or stable original record offset. */
    WorldChangeKind kind;
    uint16_t value;
} WorldChange;

typedef struct {
    WorldDoor *doors;
    size_t count;
    size_t capacity;
    WorldChange *changes;
    size_t change_count, change_capacity;
} WorldState;

/* A zero-initialized WorldState is also valid. Do not reinitialize a live state. */
void world_state_init(WorldState *state);
void world_state_free(WorldState *state);

/*
 * Return the entry keyed by original area and original record ID, creating it if
 * necessary. Use a stable original record offset, not a filtered array position.
 * Existing entries retain their runtime values regardless of initial_fraction.
 * New entries are stationary; an aperture alone does not identify a direction.
 * Returns NULL on invalid input/allocation failure. Pointers may be invalidated
 * by any subsequent call that adds an entry; reacquire them by the original key.
 */
WorldDoor *world_state_door(WorldState *state, uint32_t area_id,
                            uint32_t original_record_id, double initial_fraction);

/* Commit the whole batch or leave existing changes intact. */
bool world_state_commit(WorldState *state, const WorldChange *changes, size_t count);

void world_door_set_open(WorldDoor *door, bool open);
void world_door_toggle(WorldDoor *door);

/*
 * Advance a commanded transition. The caller supplies seconds for full travel;
 * no original speed, frame rate, step count, or flags are assumed here.
 * Invalid/nonpositive time inputs do not advance the aperture.
 * Modern safety policy: an obstructed closing door reverses toward open before
 * advancing. Root must check the door's closing sweep, including player radius.
 */
void world_door_step(WorldDoor *door, double dt, double full_travel_seconds,
                     bool closing_obstructed);

/*
 * The caller supplies the fraction needed by its collision geometry. Invalid
 * state/clearance fails closed. This does not implement the original ray shape.
 */
bool world_door_blocks(const WorldDoor *door, double required_clearance_fraction);

#endif
