#include "door_geometry.h"

#include <math.h>

bool door_record_manual(const uint8_t raw[10]) {
    return raw && raw[0] == 1 && (raw[1] & 3) == 1
        && (raw[1] & 4) && !(raw[1] & 0x40) && raw[7] == 0;
}

bool door_panel_hit(double opening, double along, double *texture_along) {
    if (!isfinite(opening) || !isfinite(along) || opening < 0 || opening > 1)
        return true;
    if (along < 0 || along >= 1 || opening >= 1) return false;
    double edge = (1-opening)*0.5;
    /* Exact panel edges block. A moving door can accumulate a few
       ulps of error from different partitions of the same travel time. */
    const double roundoff = 1e-12;
    if (opening > 0 && along > edge+roundoff && along < 1-edge-roundoff) return false;
    double sample = along < 0.5 ? along + opening*0.5 : along - opening*0.5;
    if (texture_along) *texture_along = sample;
    return true;
}

bool door_ray_blocks_step(unsigned closedness, uint16_t along) {
    if (!closedness) return false;
    if (closedness >= 8) return true;
    unsigned edge = closedness << 12;
    return along <= edge || along >= 65536u-edge;
}

uint16_t door_texture_u_step(unsigned closedness, uint16_t along) {
    if (closedness > 8) closedness = 8;
    unsigned shift = 32768u - (closedness << 12);
    return (uint16_t)(along < 32768u ? along+shift : along-shift);
}
