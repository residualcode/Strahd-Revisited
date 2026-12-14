/* The castle return and the two towers. These are triggered by the original
   level records. Only the covered pressure plates dispatch their actions. */
static bool castle_plate(App *a, const GdCellEvent *trigger, const uint8_t *actions, unsigned count) {
    unsigned level = a->level, group = trigger->raw[2];
    if (level == 31 && group == 1 && count == 1 && actions[0] == 11 && actions[3] == 2) {
        /* C+13b3d selects movie 2..5 by occupied slots, including casualties. */
        a->pending_cinematic = campaign_size(&a->campaign)+2;
        return true;
    }
    if (level == 14 && group == 12 && count == 1 && actions[0] == 12 && actions[3] == 32) {
        /* C+2d9fc checks each living race-5 character. This one has no seen flag. */
        for (unsigned i = 0; i < campaign_size(&a->campaign); ++i) {
            const CampaignMember *member = &a->campaign.party[i];
            if (member->hp > 0 && member->race == 5 && campaign_roll(&a->campaign,1,2,0,0) == 1) {
                offer_party_notice(a,717,0);
                break;
            }
        }
        return true;
    }
    bool notice = level == 14 && group == 11;
    bool gate = (level == 12 && group == 4) || (level == 13 && group == 3)
             || (level == 14 && (group == 2 || group == 8));
    if (!gate && !notice) return false;
    if (count != (notice ? 2u : level == 12 ? 4u : 1u)) return true;
    WorldChange updates[3];
    unsigned used = 0;
    WorldDoor *door = NULL;
    bool blocked = false;
    for (unsigned i = 0; i < count; ++i) {
        const uint8_t *op = actions+5*i;
        unsigned x = op[2], y = op[1];
        if (notice && !i) {
            if (op[0] != 12 || op[3] != 19) return true;
        } else if (gate && !i) {
            int index = active_door(a,x,y);
            if (op[0] != 2 || index < 0) return true;
            door = door_state(a,(unsigned)index);
            if (!door || door->moving) return true;
            blocked = doorway_occupied(a,(unsigned)index);
        } else {
            const GdCellEvent *e = gd_cell_event(&a->map,x,y);
            if (!e || e->raw[0] != 3 || op[0] > 1 || (notice && (e != trigger || !op[0]))) return true;
            updates[used++] = (WorldChange){level,e->record_offset,WORLD_EVENT_FLAGS,
                                          op[0] ? e->raw[1] & ~4u : e->raw[1] | 4u};
        }
    }
    if (used && !world_state_commit(&a->world,updates,used)) return true;
    for (unsigned i = 0; i < used; ++i) apply_world_change(&a->map,updates+i);
    if (door && !blocked) world_door_toggle(door);
    if (notice && offer_party_notice(a,698,147)) campaign_roll(&a->campaign,1,4,0,0);
    return true;
}

static bool castle_arrival(App *a, unsigned id) {
    if (a->level != 31 || id != campaign_size(&a->campaign)+1) return false;
    const AreaArrival arrival = {12,0x168000,0xd8000,0};
    if (!load_area(a,arrival.level,&arrival)) return false;
    church_notice(a,14);
    return true;
}

/* Wall-contact portals on the western stair route. The stair into area 29
   is behind the original material lock. Area 31 entrance uses the movie. */
static bool castle_stairs(unsigned level, unsigned dest, int x, int y) {
    switch (level) {
    case 12:
        return (dest == 31 && x == 22 && y == 12)
            || (dest == 12 && ((x == 16 && (y == 22 || y == 23)) || ((x == 12 || x == 13) && y == 22)))
            || (dest == 13 && ((x == 17 && y == 18) || (x == 3 && y == 33) || (x == 1 && y == 34)));
    case 13:
        return (dest == 12 && ((x == 17 && (y == 18 || y == 33)) || (x == 1 && y == 37)))
            || (dest == 14 && x == 3 && y == 33);
    case 14:
        return (dest == 13 && x == 16 && y == 33)
            || (dest == 9 && x == 3 && y == 33)
            || (dest == 29 && x == 15 && y == 15);
    case 9:
        return (dest == 14 && x == 14 && y == 7)
            || (dest == 9 && ((x == 1 && (y == 7 || y == 27 || y == 47))
                           || (x == 14 && (y == 27 || y == 47 || y == 67))));
    default:
        return false;
    }
}
