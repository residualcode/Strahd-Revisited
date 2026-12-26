#ifndef STRAHD_AREA_TRAP_STEP_H
#define STRAHD_AREA_TRAP_STEP_H

/* CODE.2 +91f0 checks the ring, then +9202 checks the potion bit. */
static void area_trap_damage(App *a, bool lightning) {
    const char *element=lightning ? "lightning" : "fire";
    /* C+9070 uses multiplier 3 for source 4 and 5 for source 7 (-1). */
    int multiplier = a->level == 29 ? 5 : 3;
    Campaign *party = &a->campaign;
    for (unsigned i = 0; i < campaign_size(party); ++i) {
        CampaignMember *member = &party->party[i];
        /* C+9181 excludes F240, then +9198 calls +14a60 on D+510
           (Vladislav, companion template 8). Do not roll for him. */
        if (member->hp<=0 || (a->level!=29 &&
            ((member->conditions&0xf240) || member->haunted || party->companion[i]==9))) continue;
        /* C+0x9070, C+0xf2d4, C+0xcf2c. Keep the discarded roll. */
        int damage = multiplier*campaign_roll(party, 1, 6, 0, 0);
        bool resist = lightning ? member->inventory[HAND_LEFT]==103 || member->inventory[HAND_RIGHT]==103
                                : member->fire_until || member->inventory[ACCESSORY_LEFT] == 68 || member->inventory[ACCESSORY_RIGHT] == 68;
        if (resist) damage = multiplier*campaign_roll(party, 1, 4, 0, 0);
        unsigned target = campaign_save_target(&a->game, member, SAVE_PROJECTILE) + (resist ? 2 : 0);
        unsigned roll=campaign_roll(party,1,20,0,0);
        if (roll>=target) damage/=2;
        log_save(a,member,element,roll,target);
        int hp = member->hp;
        campaign_hurt_member(member, damage);
        if (a->developer && a->god) member->hp = hp;
        if (resist) record_event(a,LOG_MAGIC,"%.16s resists %s.",member->name,element);
        log_changes(a,i,hp,member->conditions,element);
        if (!(a->developer && a->god)) portrait_impact(a,i,damage);
    }
    if (a->level==29 && a->profile==PROFILE_ENHANCED) a->enemy_fx=(SpellFx){SPELL_FIREBALL,0,0,.48,false};
    say(a, campaign_party_alive(party) ? (a->level == 29 ? "FIREBALL HITS THE PARTY" : "THE TRAP STRIKES THE PARTY")
                                       : "PARTY DEFEATED. RESTART THE CAMPAIGN");
}

static void area_trap_party(App *a) {
    area_trap_damage(a,false);
}

static bool area_trap_actors(App *a, double x, double y, bool lightning) {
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
        if (!row || (row[0x32] & (lightning ? 3 : 0x21))) continue;
        damage_npc(a, NULL, i, 3*campaign_roll(&a->campaign, 1, 6, 0, 0));
    }
    return hit;
}

static void area_trap_step(App *a) {
    AreaTrap *trap = &a->trap;
    if (!area_trap_active(trap)) return;
    bool mobile_lane=a->level!=0 && a->level!=6;
    if (!a->campaign.active || !campaign_party_alive(&a->campaign)) {
        area_trap_clear(trap);
        return;
    }
    /* C+0x1bfda and C+0x22e90, once after the NPCs. Continuous motion
       clamps to 0xafff times the heading factor 65535, shifted right 16. */
    unsigned stride = a->classic_travel.discrete ? 65536 : 45054;
    unsigned kept = 0;
    for (unsigned i = 0; i < trap->count; ++i) {
        uint32_t next = a->level == 0 ? trap->y[i] + stride : trap->y[i] - stride;
        double x = (a->level == 0 ? TOWER_TRAP_X : AREA_TRAP_X)/65536.0, y = next/65536.0;
        if (mobile_lane) {
            int dx,dy;
            encounter_vector(trap->heading[i],0xc000,a->classic_travel.discrete,&dx,&dy);
            x = (trap->x[i]+(double)dx)/65536;
            y = (trap->y[i]+(double)dy)/65536;
        }
        bool party = fabs(x-a->x) <= 0x8fa0/65536.0 && fabs(y-a->y) <= 0x8fa0/65536.0;
        /* C+2d5d0 uses the same fixed extent on both axes. Preserve
           the separate boss path, including its diagonal movement. */
        bool lightning=trap->lightning[i];
        bool wall=false;
        if (a->level==29) wall=!map_walkable(&a->map,a->door_open,x,y,false);
        else {
            const double r=0x5800/65536.;
            for (int c=0;c<4 && !wall;++c)
                wall=blocked(a,(int)floor(x+((c&1)?r:-r)),(int)floor(y+((c&2)?r:-r)));
        }
        if (party) {
            if (lightning) area_trap_damage(a,true);
            else area_trap_party(a);
        }
        bool actor = area_trap_actors(a, x, y, lightning);
        if (!party && !wall && !actor) {
            if (mobile_lane) {
                trap->x[kept] = (uint32_t)(x*65536);
                trap->lightning[kept]=lightning;
                trap->heading[kept] = trap->heading[i];
                next = (uint32_t)(y*65536);
            }
            trap->y[kept++] = next;
            continue;
        }
        if (a->game.sound_bases_available)
            audio_event(&a->audio, "trap", a->game.spell_sound_base+(lightning ? 55 : 28), 255, 1, 1);
        if (!campaign_party_alive(&a->campaign)) {
            area_trap_clear(trap);
            return;
        }
    }
    trap->count = kept;
}

#endif
