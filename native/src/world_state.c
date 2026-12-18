#include "world_state.h"

#include <math.h>
#include <stdlib.h>

void world_state_init(WorldState *state) {
    if (!state) return;
    *state = (WorldState){0};
}

void world_state_free(WorldState *state) {
    if (!state) return;
    free(state->doors);
    free(state->changes);
    world_state_init(state);
}

bool world_state_commit(WorldState *state, const WorldChange *changes, size_t count) {
    if (count > SIZE_MAX / sizeof(*changes) - state->change_count) return false;
    size_t needed = state->change_count + count;
    if (needed > state->change_capacity) {
        size_t capacity = needed < 16 ? 16 : needed;
        WorldChange *grown = realloc(state->changes, capacity * sizeof(*changes));
        if (!grown) return false;
        state->changes = grown;
        state->change_capacity = capacity;
    }
    for (size_t i = 0; i < count; ++i) {
        const WorldChange *change = &changes[i];
        size_t slot = 0;
        while (slot < state->change_count) {
            const WorldChange *previous = &state->changes[slot];
            if (previous->area_id == change->area_id && previous->kind == change->kind
                && previous->cell_or_record == change->cell_or_record) break;
            ++slot;
        }
        state->changes[slot] = *change;
        if (slot == state->change_count) ++state->change_count;
    }
    return true;
}

WorldDoor *world_state_door(WorldState *state, uint32_t area_id,
                            uint32_t original_record_id, double initial_fraction) {
    if (!state) return NULL;
    for (size_t i = 0; i < state->count; ++i) {
        WorldDoor *door = &state->doors[i];
        if (door->area_id == area_id && door->original_record_id == original_record_id)
            return door;
    }
    if (!isfinite(initial_fraction) || initial_fraction < 0 || initial_fraction > 1)
        return NULL;
    if (state->count == state->capacity) {
        size_t capacity = state->capacity ? state->capacity * 2 : 16;
        if (capacity < state->capacity || capacity > SIZE_MAX / sizeof(WorldDoor))
            return NULL;
        WorldDoor *doors = realloc(state->doors, capacity * sizeof(WorldDoor));
        if (!doors) return NULL;
        state->doors = doors;
        state->capacity = capacity;
    }
    WorldDoor *door = &state->doors[state->count++];
    door->area_id = area_id;
    door->original_record_id = original_record_id;
    door->fraction = initial_fraction;
    door->target_open = initial_fraction == 1;
    door->moving = false;
    door->seal_changed = false;
    return door;
}

void world_door_set_open(WorldDoor *door, bool open) {
    if (!door || !isfinite(door->fraction)) return;
    door->target_open = open;
    door->moving = door->fraction != (open ? 1.0 : 0.0);
}

void world_door_toggle(WorldDoor *door) {
    if (!door) return;
    world_door_set_open(door, !door->target_open);
}

void world_door_step(WorldDoor *door, double dt, double full_travel_seconds,
                     bool closing_obstructed) {
    if (!door || !isfinite(door->fraction) || door->fraction < 0 || door->fraction > 1)
        return;
    if (door->moving && !door->target_open && closing_obstructed)
        world_door_set_open(door, true);
    if (!door->moving || !isfinite(dt) || dt <= 0
            || !isfinite(full_travel_seconds) || full_travel_seconds <= 0)
        return;
    double distance = dt / full_travel_seconds;
    double remaining = door->target_open ? 1.0 - door->fraction : door->fraction;
    if (distance >= remaining) {
        door->fraction = door->target_open ? 1.0 : 0.0;
        door->moving = false;
    } else {
        door->fraction += door->target_open ? distance : -distance;
    }
}

bool world_door_blocks(const WorldDoor *door, double required_clearance_fraction) {
    if (!door || !isfinite(door->fraction) || door->fraction < 0 || door->fraction > 1
            || !isfinite(required_clearance_fraction)
            || required_clearance_fraction < 0 || required_clearance_fraction > 1)
        return true;
    return door->fraction < required_clearance_fraction;
}
