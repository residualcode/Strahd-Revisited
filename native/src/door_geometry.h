#ifndef STRAHD_DOOR_GEOMETRY_H
#define STRAHD_DOOR_GEOMETRY_H

#include <stdbool.h>
#include <stdint.h>

/* Verified original record gate. Other door types remain event-controlled. */
bool door_record_manual(const uint8_t raw[10]);

/* Two panels retract from a tile-midpoint plane towards opposite edges.
   opening=0 is closed; opening=1 is open. Along is a tile fraction in [0,1].
   On a panel hit, texture_along is the translated original texture coordinate. */
bool door_panel_hit(double opening, double along, double *texture_along);

/* Fixed-point form used to compare native geometry with recovered original rules. */
bool door_ray_blocks_step(unsigned closedness, uint16_t along);
uint16_t door_texture_u_step(unsigned closedness, uint16_t along);

#endif
