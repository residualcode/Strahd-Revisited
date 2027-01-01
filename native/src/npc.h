#ifndef STRAHD_NPC_H
#define STRAHD_NPC_H

#include "campaign.h"

enum { NPC_SPECTRE=20, NPC_WIGHT=30, NPC_PYRE = 3, NPC_HELLHOUND = 7, NPC_WEREWOLF = 21, NPC_LIVING_WALL = 33, NPC_ALBINO = 80 };

/* CODE.2+201f7 waits two BIOS ticks between ordinary world updates.
   Keep the existing units for saved fractional phases and scenery. */
#define ENCOUNTER_SECONDS (2.0 * 65536.0 / 1193182.0)
#define NPC_TICK_SECONDS 0.12
#define NPC_MELEE_RANGE (0x15000 / 65536.0)
#define NPC_RECOVERY_TICKS 7

typedef enum {
    NPC_IDLE, NPC_WINDUP, NPC_RECOVER, NPC_HIT, NPC_COMMITTED,
    NPC_RELOCATING, NPC_SPECIAL_WINDUP, NPC_SPECIAL_RECOVER, NPC_RANGED_WINDUP, NPC_RANGED_RECOVER
} NpcPhase;
typedef enum { NPC_HOSTILE, NPC_NONCOMBATANT, NPC_SURRENDERED, NPC_RELEASED } NpcDisposition;

typedef struct {
    unsigned radius, directions, walk_frames, attack_frames, hit_frames, hit_dice, delay;
    unsigned step[4]; /* Four little-endian distances at definition +0x29. */
    uint8_t initial_flags, movement_flags;
    bool supported;
} NpcDefinition;

typedef struct {
    NpcDefinition def;
    uint32_t record_offset, x_fixed, y_fixed;
    unsigned heading, gait, wait;
    uint8_t wildlife_tick; /* Wildlife lifetime, or remaining strides for village walkers. */
    int hp;
    bool awake, alternate_hit, slowed, held, turned;
    bool pacified; /* Derived on entry, never written to a save. */
    NpcPhase phase;
    NpcDisposition disposition;
} NpcActor;

typedef struct {
    NpcActor *actors; /* Same order as the leading NPC placement section. */
    unsigned count;
    unsigned entry_hour;
    bool initialized;
    double elapsed;
} NpcArea;

typedef struct {
    NpcArea *areas;
    unsigned count;
} NpcWorld;

typedef struct {
    uint64_t ticks;
    double remainder;
} AnimationClock;

/* Only the two ambient human definitions placed in Barovia. */
static inline bool village_walker(unsigned level, unsigned type, const NpcActor *actor) {
    return level==11 && (type==74 || type==77) && actor->def.initial_flags==0x40
        && actor->def.walk_frames==4 && actor->def.directions==8;
}

/* C+1b4f8. These are ambient placements, never pursuit actors. */
static inline unsigned wildlife_lifetime(unsigned type) {
    return type==75 ? 24 : type==76 ? 12 : type==81 ? 19 : 0;
}

NpcDefinition npc_definition(const uint8_t *row, unsigned type);
NpcActor npc_actor_for_placement(const GameData *game, const GdPlacement *record, unsigned ordinal);
bool npc_enter(NpcWorld *world, GameData *game, GdMap *map, Campaign *campaign, unsigned level);
void npc_world_free(NpcWorld *world);
static inline unsigned npc_delay(const NpcActor *actor, unsigned ticks) {
    return actor->slowed ? 3*ticks : ticks;
}
/* C+1be19 and C+1be4a. Type 8 has zero definition delay. Its
   committed pose consumes one update before the seven recovery waits. */
static inline unsigned relic_recovery(const NpcActor *actor) {
    return 1+npc_delay(actor,NPC_RECOVERY_TICKS);
}
bool npc_present(const NpcActor *actor, unsigned level, unsigned type, unsigned hour);
void npc_update_awareness(NpcActor *actor, double dx, double dy);
unsigned npc_pursuit_heading(int dx, int dy, unsigned facing, unsigned attempt);
unsigned npc_heading(int dx, int dy, unsigned fallback);
/* Advance the type-9 opening script by one adventure update. Return true for a strike in range. */
bool npc_step_assassin(NpcActor *actor, uint32_t party_x, uint32_t party_y);
/* CODE.2 C+2b64f folds the eight viewing sectors into three attack views. */
static inline unsigned npc_view_offset(unsigned views, unsigned sector) {
    return views == 8 ? sector : views == 3 ? sector % 5 % 3 : 0;
}
unsigned npc_frame(const NpcActor *actor, unsigned sector);
void npc_project_pose(const NpcActor *actor, GdPlacement *record);
void animation_advance(AnimationClock *clock, double seconds);
void npc_project_idle(GameData *game, GdMap *map, AnimationClock clock, double eye_x, double eye_y);
void npc_project_to_map(const NpcArea *area, GdMap *map, unsigned level,
                        double eye_x, double eye_y);

#endif
