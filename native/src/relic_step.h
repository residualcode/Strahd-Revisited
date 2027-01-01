/* Area 29. Included by main.c so all changes use the active area's ordinary
   dialogue, door, placement and save paths. */
static void environmental_score(App *a, unsigned track) {
    Audio *audio = &a->audio;
    if (!audio->enabled || audio_defer_score(audio,track)) return;
    /* C+28c54 reselects even the same resource. */
    if (audio->music_track == track) audio->music_track = AUDIO_NO_TRACK;
    if (audio_select_music(audio,&a->game,track)) audio->music_fade = AUDIO_MUSIC_FADE;
}

static void relic_entry(App *a, unsigned group, const uint8_t *actions, unsigned count) {
    if (group >= 22 && group <= 27) {
        /* Approach plates alternate opening and closing the same three doors.
           The additional op 6 on G23 is an audio request. */
        if (count != (group == 23 ? 2u : 1u) || actions[0] != (group & 1)
            || actions[1] != 52 || actions[2] != 57 + 4*((group-22)/2)
            || (group == 23 && (actions[5] != 6 || actions[8] != 47))) return;
        int door = active_door(a,actions[2],actions[1]);
        if (door < 0) return;
        WorldDoor *state = door_state(a,(unsigned)door);
        if (state) command_door(a,state,!actions[0]);
        /* +559 follows the door command even if the door is busy. */
        if (count==2) environmental_score(a,actions[8]);
        return;
    }
    if (group != 28 || count != 3 || actions[0] != 11 || actions[3] != 11
        || actions[5] != 1 || actions[6] != 52 || actions[7] != 68
        || actions[10] != 6 || actions[13] != 46 || campaign_flag(&a->campaign,58)) return;
    const GdCellEvent *trigger = gd_cell_event(&a->map,actions[7],actions[6]);
    if (!trigger || trigger->raw[0] != 3 || trigger->raw[2] != group) return;
    Dialogue opening;
    WorldChange off = {29,trigger->record_offset,WORLD_EVENT_FLAGS,trigger->raw[1] & ~4u};
    if (!dialogue_open_for_party(&opening,&a->game,28,&a->campaign)
        || !world_state_commit(&a->world,&off,1)) {
        say(a,"CANNOT START ENCOUNTER. CHECK DIALOGUE DATA.");
        return;
    }
    apply_world_change(&a->map,&off);
    a->dialogue = opening;
    a->dialogue_level = a->level;
    a->dialogue_speaker = UINT_MAX;
    a->talk.pointer_x = a->talk.pointer_y = -1;
    a->message_time = 0;
    format_party_dialogue(a);
    /* Last op after the scene request and its committed disable. */
    environmental_score(a,actions[13]);
}

/* C+74 sets flag 58 after script 28, regardless of inventory or chosen topic. */
static void relic_reveal(App *a, NpcArea *area) {
    for (unsigned i = 0; i < area->count; ++i) {
        NpcActor *actor = &area->actors[i];
        if (a->map.placements[i].type_id != 8 || actor->disposition != NPC_NONCOMBATANT
            || !actor->def.supported || campaign_flag(&a->campaign,81)) continue;
        /* Older saves stored an inert placement without an initial HP roll. */
        if (!actor->hp) actor->hp = campaign_roll(&a->campaign,actor->def.hit_dice,8,0,0);
        actor->disposition = NPC_HOSTILE;
        campaign_set_flag(&a->campaign,58);
        a->map.placements[i].hidden = false;
        return;
    }
}

/* C+e459. Validate the original return gates and reserve their changes before
   spawning. A full floor or failed allocation cannot consume the last hit. */
static bool relic_drop(App *a, NpcActor *actor) {
    WorldChange changes[8];
    unsigned used = 0, doors[3];
    for (unsigned g = 31; g <= 33; ++g) {
        const uint8_t *actions;
        unsigned count;
        if (!gd_area_actions(&a->game,29,g,&actions,&count) || count != (g == 33 ? 5u : 3u)) return false;
        for (unsigned i = 0; i < count; ++i) {
            const uint8_t *op = actions + 5*i;
            if (g == 31) {
                int door = active_door(a,op[2],op[1]);
                if (op[0] != 0 || door < 0 || !door_state(a,(unsigned)door)) return false;
                doors[i] = (unsigned)door;
            } else {
                const GdCellEvent *p = gd_cell_event(&a->map,op[2],op[1]);
                if (op[0] != 1 || !p || p->raw[0] != 3) return false;
                changes[used++] = (WorldChange){29,p->record_offset,WORLD_EVENT_FLAGS,p->raw[1] & ~4u};
            }
        }
    }
    WorldState draft = {0};
    if (!world_state_commit(&draft,a->world.changes,a->world.change_count)
        || !world_state_commit(&draft,changes,used)
        || spawn_campaign_drop(a,116,false,actor->x_fixed/65536.0,actor->y_fixed/65536.0) == UINT_MAX) {
        world_state_free(&draft);
        return false;
    }
    free(a->world.changes);
    a->world.changes = draft.changes;
    a->world.change_count = draft.change_count;
    a->world.change_capacity = draft.change_capacity;
    for (unsigned i = 0; i < used; ++i) apply_world_change(&a->map,changes+i);
    for (unsigned i = 0; i < 3; ++i) command_door(a,door_state(a,doors[i]),true);
    campaign_set_flag(&a->campaign,81);
    return true;
}

static bool relic_ready(const App *a, unsigned member, unsigned slot) {
    if (a->level != 29 || member >= campaign_size(&a->campaign)
        || (slot != HAND_RIGHT && slot != HAND_LEFT)) return false;
    const CampaignMember *pc = &a->campaign.party[member];
    return pc->hp > 0 && pc->inventory[slot] == 115
        && pc->hand_ready[slot-HAND_RIGHT] <= a->campaign.combat_tick;
}

/* C+26018 dispatches item 115 to C+b02c effect 11. The discarded damage roll
   still advances the stream. C+b042 clears discrete travel until C+b401.
   Each 0xa000 step counts, even in a repeated cell. */
static void relic_use(App *a, unsigned member, unsigned slot) {
    Campaign *party = &a->campaign;
    campaign_roll(party,3,6,0,0);
    campaign_roll(party,1,3,0,0);
    party->party[member].hand_ready[slot-HAND_RIGHT] = party->combat_tick+135;
    double angle = round(a->yaw*180/PI)*PI/180;
    int x = (int)(a->x*65536), y = (int)(a->y*65536);
    int sx = (int)(65535*cos(angle))*5/8, sy = (int)(65535*sin(angle))*5/8;
    NpcArea *area = active_npcs(a);
    if (!area || campaign_flag(party,81)) return;
    /* C+2c9dc skips the party collision rectangle before the first sample. */
    int start_x = x, start_y = y;
    do { x += sx; y += sy; }
    while (abs(x-start_x) <= 0x8fa0 && abs(y-start_y) <= 0x8fa0);
    for (unsigned step = 0; step <= 20; ++step) {
        x += sx;
        y += sy;
        if (x < 0 || y < 0 || blocked(a,x>>16,y>>16)) break;
        for (unsigned i = 0; i < area->count; ++i) {
            NpcActor *actor = &area->actors[i];
            if (a->map.placements[i].type_id != 8 || !live_npc_target(a,i)
                || actor->hp > 10 || actor->x_fixed>>16 != (unsigned)x>>16
                || actor->y_fixed>>16 != (unsigned)y>>16) continue;
            bool lethal = actor->hp <= 2;
            if (lethal && !relic_drop(a,actor)) return;
            actor->hp = lethal ? 0 : actor->hp-2;
            if (actor->phase != NPC_RELOCATING) actor->phase = NPC_HIT;
            actor->wait = 2;
            if (lethal && a->audio.enabled) {
                /* C+e459 restores the area score after the final encounter. */
                audio_stop(&a->audio);
                audio_select_music(&a->audio,&a->game,a->map.music_track);
            }
            creature_sound(a,8,lethal ? 0x43 : 0x41,&a->map.placements[i]);
            if (lethal) {
                a->map.placements[i].hidden = true;
                unsigned levels = award_experience(a,8);
                say_npc(a,8,levels ? "DEFEATED. PARTY ADVANCED" : "DEFEATED");
                return;
            }
            say_npc(a,8,"HIT");
        }
    }
}

/* C+1b1c4. Six intangible poses, then draw candidates in the original
   rectangle. Bound a failed search to keep a damaged map responsive. */
static void relic_relocate(App *a, NpcActor *actor, unsigned index) {
    if (++actor->gait < 6) return;
    for (unsigned attempt = 0; attempt < 64; ++attempt) {
        uint32_t x = (65u+campaign_roll(&a->campaign,1,12,0,0)) << 16;
        x += campaign_roll(&a->campaign,1,65535,0,0)-1;
        uint32_t y = (44u+campaign_roll(&a->campaign,1,14,0,0)) << 16;
        y += campaign_roll(&a->campaign,1,65535,0,0)-1;
        double px = x/65536.0, py = y/65536.0;
        if ((fabs(px-a->x) <= DOOR_PLAYER_CLEARANCE && fabs(py-a->y) <= DOOR_PLAYER_CLEARANCE)
            || !walkable(a,px,py) || npc_occupies(a,px,py,index,true)) continue;
        actor->x_fixed = x;
        actor->y_fixed = y;
        actor->phase = NPC_IDLE;
        actor->gait = 0;
        return;
    }
    actor->gait = 5;
}

/* C+1b27c and C+1bd56. Decisions use map cells. A blocked stride also
   starts the relocation cycle. Stock type 8 has flag +3a=2, so both
   close poses take the drain path at C+d7b3, bypassing C+d805. */
static void relic_step(App *a, NpcActor *actor, unsigned index, int dx, int dy) {
    if (actor->phase == NPC_RANGED_WINDUP) {
        if (a->trap.count < AREA_TRAP_LIMIT) {
            unsigned i = a->trap.count++;
            a->trap.timed[i] = a->trap.lightning[i] = false;
            a->trap.x[i] = actor->x_fixed;
            a->trap.y[i] = actor->y_fixed;
            a->trap.heading[i] = actor->heading;
            if (a->game.sound_bases_available)
                audio_event(&a->audio,"fireball",a->game.spell_sound_base+a->game.original.missile_launch[0],255,0,1);
        }
        actor->phase = NPC_RANGED_RECOVER;
        actor->wait = relic_recovery(actor);
        return;
    }
    if (actor->phase == NPC_WINDUP || actor->phase == NPC_SPECIAL_WINDUP) {
        double x = actor->x_fixed/65536.0, y = actor->y_fixed/65536.0;
        int reflected=0;
        if (fabs(a->x-x) <= NPC_MELEE_RANGE && fabs(a->y-y) <= NPC_MELEE_RANGE
            && line_to_entity(a,x,y,NPC_MELEE_RANGE*1.415,false)) {
            int damage=strike_with_return(a,8,actor->heading,actor->slowed,&reflected);
            if (terminal_hit(a)) return;
            if (damage) say_npc(a,8,"STRIKES");
        }
        actor->phase = actor->phase == NPC_SPECIAL_WINDUP ? NPC_SPECIAL_RECOVER : NPC_RECOVER;
        actor->wait = relic_recovery(actor);
        if (reflected) return_energy(a,index,reflected);
        return;
    }
    /* C+1b2db updates facing even during relocation. The signed shift
       floors the fixed-point difference before ranking directions. */
    int fx = (int)floor(a->x-actor->x_fixed/65536.0);
    int fy = (int)floor(a->y-actor->y_fixed/65536.0);
    actor->heading=npc_pursuit_heading(fx,fy,actor->heading,0);
    if (actor->phase == NPC_RELOCATING) { relic_relocate(a,actor,index); return; }
    if (campaign_roll(&a->campaign,1,100,0,0) <= 96) {
        int decision = campaign_roll(&a->campaign,1,100,0,0)-1;
        if (abs(dx) <= 1 && abs(dy) <= 1) {
            actor->phase = decision > 90 ? NPC_SPECIAL_WINDUP : NPC_WINDUP;
            return;
        }
        if (decision < 25) {
            actor->phase = NPC_RANGED_WINDUP;
            say(a,"FIREBALL! STEP ASIDE");
            return;
        }
        actor->phase = NPC_IDLE;
        if (pursuit_stride(a,actor,index,actor->heading)) return;
    }
    actor->phase = NPC_RELOCATING;
    actor->gait = 0;
}
