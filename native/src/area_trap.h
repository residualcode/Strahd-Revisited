#ifndef STRAHD_AREA_TRAP_H
#define STRAHD_AREA_TRAP_H

#include <stdbool.h>
#include <stdint.h>

/* Area 6, group 7 only. The validated action fixes x, heading, type and source.
   Keep the live y coordinates in launch order, bounded as at C+0x8aa0. */
enum { AREA_TRAP_LIMIT = 150, AREA_TRAP_X = 0x3b8000, AREA_TRAP_Y = 0x3e8000 };
typedef struct {
    unsigned count;
    uint32_t y[AREA_TRAP_LIMIT];
    /* Area 29 reuses the type-0 projectile with a mobile source. */
    uint32_t x[AREA_TRAP_LIMIT];
    unsigned heading[AREA_TRAP_LIMIT];
} AreaTrap;

static inline bool area_trap_launch(AreaTrap *trap) {
    if (trap->count >= AREA_TRAP_LIMIT) return false;
    trap->y[trap->count++] = AREA_TRAP_Y;
    return true;
}

static inline bool area_trap_active(const AreaTrap *trap) { return trap->count != 0; }
static inline void area_trap_clear(AreaTrap *trap) { trap->count = 0; }

#endif
