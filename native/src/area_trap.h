#ifndef STRAHD_AREA_TRAP_H
#define STRAHD_AREA_TRAP_H

#include <stdbool.h>
#include <stdint.h>

/* Fixed lanes in areas 0 and 6. Keep live shots in launch order,
   bounded as at C+0x8aa0. */
enum { AREA_TRAP_LIMIT = 150, AREA_TRAP_X = 0x3b8000, AREA_TRAP_Y = 0x3e8000,
       TOWER_TRAP_X = 0x2b8000, TOWER_TRAP_Y = 0x18000 };
/* CODE.2 +18d6b. Map-local timing is independent of live projectiles. */
typedef struct {
    uint64_t last;
    unsigned phase;
} CavernTimer;

typedef struct {
    unsigned count;
    uint32_t y[AREA_TRAP_LIMIT];
    /* Area 29 reuses the type-0 projectile with a mobile source. */
    uint32_t x[AREA_TRAP_LIMIT];
    bool lightning[AREA_TRAP_LIMIT];
    /* Timed source 4 can share an area with a fixed switch or source 7. */
    bool timed[AREA_TRAP_LIMIT];
    unsigned heading[AREA_TRAP_LIMIT];
} AreaTrap;

static inline bool area_trap_launch_at(AreaTrap *trap, uint32_t y) {
    if (trap->count >= AREA_TRAP_LIMIT) return false;
    trap->timed[trap->count]=false;
    trap->lightning[trap->count]=false;
    trap->y[trap->count++] = y;
    return true;
}

static inline bool area_trap_launch(AreaTrap *trap) {
    return area_trap_launch_at(trap, AREA_TRAP_Y);
}

static inline bool area_trap_active(const AreaTrap *trap) { return trap->count != 0; }
static inline void area_trap_clear(AreaTrap *trap) { trap->count = 0; }

#endif
