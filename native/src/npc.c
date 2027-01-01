#include "npc.h"

#include <math.h>
#include <stdlib.h>

#define PI 3.14159265358979323846

static unsigned word(const uint8_t *p) { return p[0] | (unsigned)p[1] << 8; }

NpcDefinition npc_definition(const uint8_t *row, unsigned type) {
    NpcDefinition def = {0};
    if (!row) return def;
    def.radius = word(row + 0x16);
    def.directions = row[0x18];
    def.walk_frames = row[0x19];
    def.attack_frames = row[0x1a];
    def.hit_frames = row[0x1c];
    def.hit_dice = row[0x1d];
    def.delay = word(row + 0x25);
    for (unsigned gait = 0; gait < 4; ++gait) def.step[gait] = word(row + 0x29 + gait*2);
    def.initial_flags = row[0x38];
    def.movement_flags = row[0x39];
    /* Ordinary melee class. Special AI, scripted actors and wanderers keep their placements. */
    /* CODE.2 +2acf7 includes the Albino in the hostile set. */
    def.supported = (type < 0x22 || type==NPC_ALBINO) && (row[0x38] & 0x30)
        && !(row[0x38] & 0x40) && def.hit_dice && row[0x1e] && row[0x1f]
        && def.directions == 8 && def.walk_frames > 0 && def.walk_frames <= 4
        && def.attack_frames == 3 && def.hit_frames == 1
        && type != 8 && type != 0x21;
    /* These three rows use one attack frame per phase. The hound still
       has eight walk directions and the living wall has no flinch pose. */
    if (def.attack_frames==1 && def.hit_dice && row[0x1e] && row[0x1f]) {
        if (type==NPC_PYRE && def.initial_flags==0x20 && def.directions==1 &&
            def.walk_frames==3 && def.hit_frames==1) def.supported=true;
        if (type==NPC_HELLHOUND && def.initial_flags==0x20 && def.directions==8 &&
            def.walk_frames==4 && def.hit_frames==1) def.supported=true;
        if (type==NPC_LIVING_WALL && def.initial_flags==0x10 && def.directions==8 &&
            def.walk_frames==3 && !def.hit_frames && def.hit_dice==9) def.supported=true;
    }
    /* The single type 8 placement in area 29 uses its own AI and poses. */
    if (type == 8 && def.initial_flags == 0x10 && def.directions == 1 && def.walk_frames == 4
        && def.attack_frames == 6 && def.hit_frames == 1 && def.hit_dice == 11) def.supported = true;
    return def;
}

NpcActor npc_actor_for_placement(const GameData *game, const GdPlacement *record, unsigned ordinal) {
    NpcActor actor = {
        .def = npc_definition(campaign_npc(game, record->type_id), record->type_id),
        .record_offset = record->record_offset,
        .x_fixed = record->x_fixed, .y_fixed = record->y_fixed,
        .heading = record->raw[10] & 7
    };
    actor.awake = (actor.def.initial_flags & 0x10) != 0;
    /* C+0x2b8a0 seeds frame selection with the original placement ordinal. */
    uint32_t draw_seed = UINT32_C(0x41c64e6d)*ordinal + 12345u;
    actor.alternate_hit = (draw_seed & (UINT32_C(1) << 30)) != 0;
    if (!record->in_bounds) actor.def.supported = false;
    if (!actor.def.supported) actor.disposition = NPC_NONCOMBATANT;
    else if (record->type_id==NPC_ALBINO || record->type_id==NPC_PYRE || record->type_id==NPC_HELLHOUND || record->type_id==NPC_LIVING_WALL) {
        /* Use the same placement roll on new visits and upgrades. Rolling
           these extra records on the shared stream would change other
           enemies and combat rolls before a player even meets one. */
        Campaign roll={.random=record->record_offset*2654435761u+record->type_id};
        actor.hp=campaign_roll(&roll,actor.def.hit_dice,8,0,0);
    }
    return actor;
}

/* CODE.2+0x18121 runs after loading either fresh or previously visited
   records. An inert record can become a guard only once. Dead guards
   retain the hostile disposition and must never roll hit points again. */
static void enter_crypt(NpcArea *area, GameData *game, GdMap *map, Campaign *campaign) {
    if (!campaign_flag(campaign,37)) return;
    for (unsigned i = 0; i < area->count; ++i) {
        GdPlacement *p = &map->placements[i];
        if (p->type_id != 78) continue;
        p->type_id = 1;
        NpcActor *actor = &area->actors[i];
        if (actor->disposition != NPC_NONCOMBATANT) continue;
        *actor = npc_actor_for_placement(game,p,i);
        actor->awake = true;
        actor->heading = 0;
        actor->hp = campaign_roll(campaign,5,8,0,0);
    }
}

/* C+17c14 -> 18195 suppresses the guard after both blessings.
   Derive this on every entry, including restoration of a pre-fix area. */
static void crypt_guard(NpcArea *area,const GdMap *map,const Campaign *c) {
    for (unsigned i=0;i<area->count;i++)
        if (map->placements[i].type_id==15)
            area->actors[i].pacified=campaign_flag(c,40) && campaign_flag(c,41);
}

bool npc_enter(NpcWorld *world, GameData *game, GdMap *map, Campaign *campaign, unsigned level) {
    if (!world->areas) {
        world->areas = calloc(game->levels.count, sizeof(*world->areas));
        if (!world->areas) return false;
        world->count = game->levels.count;
    }
    if (level >= world->count) return false;
    NpcArea *area = &world->areas[level];
    unsigned count = 0;
    while (count < map->placement_count && map->placements[count].kind == GD_PLACEMENT_NPC) ++count;
    if (area->initialized) {
        if (count != area->count) return false;
        for (unsigned i = 0; i < count; ++i)
            if (area->actors[i].record_offset != map->placements[i].record_offset) return false;
        if (level == 15) crypt_guard(area,map,campaign);
        if (level == 12) enter_crypt(area,game,map,campaign);
        return true;
    }
    area->actors = count ? calloc(count, sizeof(*area->actors)) : NULL;
    if (count && !area->actors) return false;
    area->count = count;
    area->entry_hour = campaign->hour;
    for (unsigned i = 0; i < count; ++i) {
        NpcActor *actor = &area->actors[i];
        *actor = npc_actor_for_placement(game, &map->placements[i], i);
        if (!actor->def.supported) continue;
        /* C+e2c5 exempts the stationary banshee from ordinary HP loss.
           Leave the random stream for the rest of the area unchanged. */
        if (!actor->hp) actor->hp = map->placements[i].type_id==15 ? 1 : campaign_roll(campaign, actor->def.hit_dice, 8, 0, 0);
        if (level == 29 && map->placements[i].type_id == 8 && !campaign_flag(campaign,58))
            actor->disposition = NPC_NONCOMBATANT;
    }
    area->initialized = true;
    if (level == 15) crypt_guard(area,map,campaign);
    if (level == 12) enter_crypt(area,game,map,campaign);
    return true;
}

void npc_world_free(NpcWorld *world) {
    for (unsigned i = 0; i < world->count; ++i) free(world->areas[i].actors);
    free(world->areas);
    *world = (NpcWorld){0};
}

bool npc_present(const NpcActor *actor, unsigned level, unsigned type, unsigned hour) {
    if (!actor->def.supported || actor->pacified || actor->hp <= 0 || actor->disposition == NPC_RELEASED) return false;
    if (level == 29 && type == 8 && actor->disposition != NPC_HOSTILE) return false;
    /* CODE.2 +17b2e and +17b91 hide living records on entry.
       The saved entry hour stays fixed through rest and reload. */
    if ((type==0 && (level==18 || level==31)) || (level==18 && type==17))
        return hour<=4 || hour>=21;
    if (level==11 && (type==24 || type==26)) return hour<=4 || hour>=21;
    /* CODE.2 +17ae9 and +17af8 share +17bb5 on western woods entry. */
    if (level==24 && (type==NPC_WEREWOLF || type==NPC_ALBINO)) return hour<=4 || hour>=21;
    /* CODE.2+0x17b64 gates skeletal bats on the two road maps. */
    return type != 6 || (level != 25 && level != 26) || hour <= 4 || hour >= 21;
}

void npc_update_awareness(NpcActor *actor, double dx, double dy) {
    if (dx >= -10 && dx <= 10 && dy >= -10 && dy <= 10) actor->awake = true;
    if (dx <= -13 || dx >= 13 || dy <= -13 || dy >= 13) actor->awake = false;
}

/* C+1af90 assigns scores 4..1 to cardinal directions. On an axis
   there is no score 4, so the first attempt keeps the current facing. */
unsigned npc_pursuit_heading(int dx, int dy, unsigned facing, unsigned attempt) {
    unsigned horizontal = dx > 0 ? 2 : 6, vertical = dy > 0 ? 0 : 4;
    if (!dx && !dy) return facing;
    if (!dx || !dy) {
        if (!attempt) return facing;
        if (attempt == 1) return dx ? horizontal : vertical;
        if (attempt == 2) return dx ? 4 : 6;
        return dx ? 0 : 2;
    }
    bool across = abs(dx) >= abs(dy);
    unsigned first = across ? horizontal : vertical, second = across ? vertical : horizontal;
    if (!attempt) return first;
    if (attempt == 1) return second;
    return (attempt == 2 ? second : first) ^ 4;
}

unsigned npc_heading(int dx, int dy, unsigned fallback) {
    if (!dx && !dy) return fallback;
    return (unsigned)lround(atan2(dx, dy)*4/PI) & 7u;
}

bool npc_step_assassin(NpcActor *actor, uint32_t party_x, uint32_t party_y) {
    if (actor->wait) { --actor->wait; return false; }
    actor->held=false;
    if (actor->phase == NPC_WINDUP) {
        actor->phase = NPC_COMMITTED;
        actor->wait = npc_delay(actor,actor->def.delay);
        return abs((int)party_x-(int)actor->x_fixed) <= 0x15000
            && abs((int)party_y-(int)actor->y_fixed) <= 0x15000;
    }
    if (actor->phase == NPC_COMMITTED) {
        actor->phase = NPC_IDLE;
        actor->wait = npc_delay(actor,NPC_RECOVERY_TICKS);
        return false;
    }

    actor->phase = NPC_IDLE;
    unsigned x = actor->x_fixed >> 16, y = actor->y_fixed >> 16;
    int dx = (int)(party_x >> 16)-(int)x, dy = (int)(party_y >> 16)-(int)y;
    unsigned heading = npc_pursuit_heading(dx, dy, actor->heading, 0);
    npc_update_awareness(actor, dx, dy);
    bool advance = abs(dx) < 13 && abs(dy) < 13;
    bool at_end = x == 24 && y == 7;
    bool windup = abs(dx) <= 1 && abs(dy) <= 1 && actor->heading == heading;
    if (!windup) {
        /* At the endpoint C+0x1ba43 turns before the ordinary readiness check. */
        if (at_end) actor->heading = heading;
        if (actor->heading != heading) actor->heading = heading;
        else if (!advance) windup = true;
        else if (!actor->awake) advance = false;
    }
    if (windup) {
        actor->awake = true;
        actor->phase = NPC_WINDUP;
        actor->wait = npc_delay(actor,actor->def.delay);
    }
    /* C+0x1bc3c bypasses collision, stride, and the ordinary gait update. */
    if (advance && !at_end) actor->x_fixed += 0x10000;
    return false;
}

static unsigned pose_base(const NpcActor *actor, uint8_t *views) {
    *views = 0;
    const NpcDefinition *def = &actor->def;
    if (def->directions == 1 && def->attack_frames == 6) {
        /* C+2b781, single-facing type 8. Sequence offsets are independent
           of the viewing sector, including the six relocation frames. */
        switch (actor->phase) {
        case NPC_WINDUP: return 4;
        case NPC_RECOVER: return actor->wait == relic_recovery(actor) ? 5 : actor->gait;
        case NPC_SPECIAL_WINDUP: return 6;
        case NPC_SPECIAL_RECOVER: return actor->wait == relic_recovery(actor) ? 7 : actor->gait;
        case NPC_RANGED_WINDUP: return 8;
        case NPC_RANGED_RECOVER: return actor->wait == relic_recovery(actor) ? 9 : actor->gait;
        case NPC_HIT: return actor->alternate_hit ? 11 : 10;
        case NPC_RELOCATING: return 12+actor->gait;
        default: return actor->gait;
        }
    }
    unsigned base = def->directions*def->walk_frames;
    if (def->attack_frames == 1 && !def->hit_frames) {
        if (actor->phase == NPC_WINDUP) return base;
        if (actor->phase == NPC_COMMITTED) return base+1;
    } else {
        if (actor->phase == NPC_HIT)
            return base + def->attack_frames + (actor->alternate_hit ? def->attack_frames+1 : 0);
        unsigned visible = def->delay < NPC_RECOVERY_TICKS ? def->delay+1 : NPC_RECOVERY_TICKS;
        bool recovering = actor->phase == NPC_RECOVER && actor->wait <= NPC_RECOVERY_TICKS-visible;
        if (actor->phase != NPC_IDLE && !recovering) {
            if (def->directions == 8) *views = 3;
            if (actor->phase == NPC_RECOVER || actor->phase == NPC_COMMITTED)
                base += def->attack_frames + def->hit_frames;
            return base;
        }
    }
    if (def->directions == 8) *views = 8;
    return actor->gait*def->directions;
}

unsigned npc_frame(const NpcActor *actor, unsigned sector) {
    uint8_t views;
    unsigned base = pose_base(actor, &views);
    return base + npc_view_offset(views, sector & 7);
}

static unsigned viewing_sector(const GdPlacement *record, unsigned heading, double eye_x, double eye_y) {
    double relative = atan2(eye_y-record->y_fixed/65536.0, eye_x-record->x_fixed/65536.0)
                    - PI/2 + heading*PI/4;
    return (unsigned)lround(relative*4/PI) & 7u;
}

void npc_project_pose(const NpcActor *actor, GdPlacement *record) {
    /* Resolve the camera-dependent part at draw and pick time. A blocked
       stride may legitimately change the heading during a windup. */
    record->pose_heading = (uint8_t)actor->heading;
    record->frame_offset = (uint16_t)pose_base(actor, &record->pose_views);
}

void animation_advance(AnimationClock *clock, double seconds) {
    if (!isfinite(seconds) || seconds <= 0) return;
    /* A suspended app may resume after a long gap. Only active exploration advances poses. */
    double elapsed = clock->remainder + fmin(seconds, 60.0);
    unsigned whole = (unsigned)((elapsed + 1e-10)/NPC_TICK_SECONDS);
    clock->ticks += whole;
    clock->remainder = fmax(0, elapsed - whole*NPC_TICK_SECONDS);
}

void npc_project_idle(GameData *game, GdMap *map, AnimationClock clock, double eye_x, double eye_y) {
    /* A returning guest can appear after the original scenery records. */
    for (unsigned i = 0; i < map->placement_count && !map->placements[i].player_drop; ++i) {
        GdPlacement *record = &map->placements[i];
        if (record->kind != GD_PLACEMENT_NPC) continue;
        const uint8_t *def = campaign_npc(game, record->type_id);
        /* The original stationary branch uses a pose table in the movement field. */
        if (!def || (def[0x38] & 0x7e) != 8 || !def[0x19] || def[0x19] > 8) continue;
        unsigned directions = def[0x18];
        if (directions != 1 && directions != 8) continue;
        unsigned delay = word(def + 0x25) * ((def[0x35] & 0x80) ? 3u : 1u);
        uint64_t ticks = clock.ticks;
        unsigned pose = ticks ? (unsigned)((1+(ticks-1)/(delay+1)) % def[0x19]) : 0;
        unsigned sector = directions == 8 ? viewing_sector(record, record->raw[10] & 7u, eye_x, eye_y) : 0;
        /* Mischa's added tavern placement has no original record. Only
           views 0..2 contain pixels in each idle pose. Use the same
           pose facing forward for the five empty views so drawing and
           picking agree. Leave the original story placement alone. */
        if (game->game_id==GD_STRAHD && record->type_id==44 &&
            !record->record_offset && directions==8 && sector>=3) sector=0;
        record->frame_offset = (uint16_t)(def[0x29+pose]*directions + sector);
    }
}

void npc_project_to_map(const NpcArea *area, GdMap *map, unsigned level,
                        double eye_x, double eye_y) {
    (void)eye_x;
    (void)eye_y;
    for (unsigned i = 0; i < area->count; ++i) {
        const NpcActor *actor = &area->actors[i];
        GdPlacement *record = &map->placements[i];
        if (wildlife_lifetime(record->type_id) && actor->def.initial_flags==4) {
            unsigned frames=actor->def.walk_frames, dirs=actor->def.directions;
            if (!frames || frames>8 || (dirs!=1 && dirs!=8)) continue;
            record->hidden=actor->wildlife_tick==UINT8_MAX;
            record->x_fixed=actor->x_fixed;
            record->y_fixed=actor->y_fixed;
            /* +2b9ae uses the crow's upper two cycle bits as well as
               its three gait bits. The saved tick already contains both. */
            unsigned phase=record->hidden || !actor->wildlife_tick ? 0 : actor->wildlife_tick-1;
            record->frame_offset=(uint16_t)(record->type_id==81 ? phase : phase%frames*dirs);
            record->pose_views=dirs==8 ? 8 : 0;
            record->pose_heading=(uint8_t)actor->heading;
            continue;
        }
        if (record->in_bounds && village_walker(level,record->type_id,actor)) {
            record->x_fixed=actor->x_fixed;
            record->y_fixed=actor->y_fixed;
            npc_project_pose(actor,record);
            continue;
        }
        if (!actor->def.supported) continue;
        record->x_fixed = actor->x_fixed;
        record->y_fixed = actor->y_fixed;
        record->hidden = !npc_present(actor, level, record->type_id, area->entry_hour);
        npc_project_pose(actor, record);
    }
}
