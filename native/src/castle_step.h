#ifndef STRAHD_CASTLE_STEP_H
#define STRAHD_CASTLE_STEP_H

/* C+0x2a8 dispatches a complete group. Validate all targets before
   committing any switch, pressure plate, spinner or door. Doors are
   already registered on area load. Resolve indices again after staging. */
static bool castle_action(App *a, const GdCellEvent *event, const uint8_t *actions, unsigned count) {
    unsigned type = event->raw[0], used = 0, doors = 0;
    WorldChange changes[6];
    unsigned indices[5];
    bool opened[5];
    if (!count || count > 5 || !(event->raw[1] & 4)) return false;
    if (type == 2 || type == 4)
        changes[used++] = (WorldChange){a->level,event->record_offset,WORLD_EVENT_FLAGS,
                                         type == 4 ? event->raw[1] & ~4u : event->raw[1] ^ 1u};
    else if (type != 3) return false;
    for (unsigned i = 0; i < count; ++i) {
        const uint8_t *row = actions + i*5;
        unsigned op = row[0], y = row[1], x = row[2];
        if (op > 2 || row[3] || row[4] || x >= a->map.width || y >= a->map.height) return false;
        int door = active_door(a,x,y);
        if (door >= 0) {
            WorldDoor *state = door_state(a,(unsigned)door);
            if (!state || state->moving || doorway_occupied(a,(unsigned)door)) return false;
            indices[doors] = (unsigned)door;
            opened[doors++] = op == 0 || (op == 2 && state->fraction < 1);
        } else {
            const GdCellEvent *target = gd_cell_event(&a->map,x,y);
            if (!target || (target->raw[0] != 3 && target->raw[0] != 6
                && !(a->level == 29 && target->raw[0] == 2))) return false;
            unsigned flags = target->raw[1];
            changes[used++] = (WorldChange){a->level,target->record_offset,WORLD_EVENT_FLAGS,
                                             op == 0 ? flags | 4u : op == 1 ? flags & ~4u : flags ^ 4u};
        }
    }
    if (!world_state_commit(&a->world,changes,used)) return false;
    for (unsigned i = 0; i < used; ++i) apply_world_change(&a->map,changes+i);
    for (unsigned i = 0; i < doors; ++i)
        world_door_set_open(door_state(a,indices[i]),opened[i]);
    if (type == 4) world_sound(a,6,1,2);
    if (type == 2) world_sound(a,audio_switch_offset(363),1,2);
    return true;
}

/* Wall transitions verified against the supplied area event rows. */
static bool castle_threshold(unsigned level, const uint8_t *e) {
    unsigned x = e[5], y = e[4], dst = e[6], u = e[7], v = e[8], turn = e[9];
    return (level == 29 && (dst == 29 || dst == 14))
        || (level == 15 && x == 59 && y == 63 && dst == 3 && u == 23 && v == 1 && !turn)
        || (level == 3 && x == 23 && y == 0 && dst == 15 && u == 59 && v == 61 && !turn)
        || (level == 3 && x == 25 && y == 35 && dst == 4 && u == 25 && v == 33 && turn == 4)
        || (level == 4 && x == 25 && y == 34 && dst == 3 && u == 25 && v == 34 && turn == 4);
}

#endif
