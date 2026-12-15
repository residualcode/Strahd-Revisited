#ifndef STRAHD_AREA_TRAP_STEP_H
#define STRAHD_AREA_TRAP_STEP_H

/* Included after the app's collision and combat helpers. The current two
   player characters have no recruit exemption or temporary resistance spell. */
static void area_trap_party(App *a) {
    /* C+9070 uses multiplier 3 for source 4 and 5 for source 7 (-1). */
    int multiplier = a->level == 29 ? 5 : 3;
    Campaign *party = &a->campaign;
    for (unsigned i = 0; i < campaign_size(party); ++i) {
        CampaignMember *member = &party->party[i];
        if (member->hp <= 0) continue;
        /* C+0x9070, C+0xf2d4, C+0xcf2c. Keep the discarded roll. */
        int damage = multiplier*campaign_roll(party, 1, 6, 0, 0);
        bool resist = member->inventory[ACCESSORY_LEFT] == 68 || member->inventory[ACCESSORY_RIGHT] == 68;
        if (resist) damage = multiplier*campaign_roll(party, 1, 4, 0, 0);
        unsigned target = campaign_save_target(&a->game, member, SAVE_PROJECTILE) + (resist ? 2 : 0);
        if ((unsigned)campaign_roll(party, 1, 20, 0, 0) >= target) damage /= 2;
        int hp = member->hp;
        campaign_hurt_member(member, damage);
        if (a->developer && a->god) member->hp = hp;
    }
    say(a, campaign_party_alive(party) ? (a->level == 29 ? "THE PARTY IS HIT" : "THE TRAP STRIKES THE PARTY")
                                       : "PARTY DEFEATED. RESTART THE CAMPAIGN");
}

static bool area_trap_actors(App *a, double x, double y) {
    /* C+0x8cf4 uses exact radius, even though C+0x2c800 stops the shot
       up to another 1000 fixed units away. An immune actor still blocks. */
    const NpcArea *area = active_npcs(a);
    if (!area) return false;
    bool hit = false;
    for (unsigned i = 0; i < area->count; ++i) {
        const NpcActor *actor = &area->actors[i];
        const GdPlacement *p = &a->map.placements[i];
        if (p->hidden || !p->in_bounds || (actor->def.supported &&
            !npc_present(actor, a->level, p->type_id, area->entry_hour))) continue;
        double radius = actor->def.radius;
        double dx = fabs(x*65536-actor->x_fixed), dy = fabs(y*65536-actor->y_fixed);
        if (dx > radius+1000 || dy > radius+1000) continue;
        hit = true;
        if (dx > radius || dy > radius || !live_npc_target(a, i)) continue;
        const uint8_t *row = campaign_npc(&a->game, p->type_id);
        if (!row || (row[0x32] & 0x21)) continue;
        damage_npc(a, NULL, i, 3*campaign_roll(&a->campaign, 1, 6, 0, 0));
    }
    return hit;
}

static void area_trap_step(App *a) {
    AreaTrap *trap = &a->trap;
    if (!area_trap_active(trap)) return;
    if ((a->level != 6 && a->level != 29) || !a->campaign.active || !campaign_party_alive(&a->campaign)) {
        area_trap_clear(trap);
        return;
    }
    /* C+0x1bfda and C+0x22e90, once after the NPCs. Continuous motion
       clamps to 0xafff times the heading factor 65535, shifted right 16. */
    unsigned stride = a->profile == PROFILE_CLASSIC && a->classic_travel.discrete ? 65536 : 45054;
    unsigned kept = 0;
    for (unsigned i = 0; i < trap->count; ++i) {
        uint32_t next = trap->y[i] - stride;
        double x = AREA_TRAP_X/65536.0, y = next/65536.0;
        if (a->level == 29) {
            double angle = PI/2-trap->heading[i]*PI/4;
            x = (trap->x[i]+round(stride*cos(angle)))/65536.0;
            y = (trap->y[i]+round(stride*sin(angle)))/65536.0;
        }
        bool party = fabs(x-a->x) <= 0x8fa0/65536.0 && fabs(y-a->y) <= 0x8fa0/65536.0;
        /* C+0x2d5d0. The whole x extent lies in column 59. */
        bool wall = a->level == 29 ? !map_walkable(&a->map,a->door_open,x,y,false)
                 : blocked(a, 59, (int)floor(y-0x5800/65536.0))
                   || blocked(a, 59, (int)floor(y+0x5800/65536.0));
        if (party) area_trap_party(a);
        bool actor = area_trap_actors(a, x, y);
        if (!party && !wall && !actor) {
            if (a->level == 29) {
                trap->x[kept] = (uint32_t)(x*65536);
                trap->heading[kept] = trap->heading[i];
                next = (uint32_t)(y*65536);
            }
            trap->y[kept++] = next;
            continue;
        }
        if (a->game.sound_bases_available)
            audio_event(&a->audio, "trap", a->game.spell_sound_base+28, 255, 1, 1);
        if (!campaign_party_alive(&a->campaign)) {
            area_trap_clear(trap);
            return;
        }
    }
    trap->count = kept;
}

#endif
