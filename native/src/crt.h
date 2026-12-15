#ifndef MIST_CRT_H
#define MIST_CRT_H

#include <stdint.h>
#include <stdbool.h>

/* Original CPU-only, in-place RGB phosphor treatment. Attenuations are
   in 1/256 units. Never sample outside the scene or across the HUD. */
static inline unsigned crt_channel(unsigned value, unsigned gain) {
    unsigned v = (value*gain+128)>>8;
    return v > 255 ? 255 : v;
}

static void crt_present(uint32_t *pixels, unsigned stride, unsigned w, unsigned h,
                        unsigned preset, unsigned vignette, bool fractional, bool reduced) {
    static const unsigned lines[] = {0, 12, 24, 35};
    static const unsigned mask[] = {0, 3, 7, 12};
    static const unsigned edge[] = {0, 18, 33, 54};
    unsigned amplitude = reduced ? 0 : lines[preset]/(fractional ? 2 : 1);
    unsigned grille = fractional || reduced ? 0 : mask[preset];
    unsigned falloff = vignette == 0 ? edge[preset] : vignette == 1 ? 0 : vignette == 2 ? 24 : 52;
    /* Separate horizontal and vertical quadratic falloff so the centre
       stays bright even on a wide viewport. */
    unsigned horizontal[VIEW_W];
    for (unsigned x = 0; x < w; ++x) {
        float u = (2.0f*x+1)/w-1;
        horizontal[x] = (unsigned)(falloff*0.5f*u*u+0.5f);
    }
    for (unsigned y = 0; y < h; ++y) {
        float v = (2.0f*y+1)/h-1;
        unsigned gain = 256+amplitude/2-(y%2 ? amplitude : 0)-(unsigned)(falloff*0.5f*v*v+0.5f);
        uint32_t *row = pixels + y*stride;
        for (unsigned x = 0; x < w; ++x) {
            unsigned base = gain-horizontal[x]-grille/3;
            uint32_t p = row[x];
            unsigned r = crt_channel((p>>16)&255,base+(x%3 == 0 ? grille : 0));
            unsigned g = crt_channel((p>>8)&255,base+(x%3 == 1 ? grille : 0));
            unsigned b = crt_channel(p&255,base+(x%3 == 2 ? grille : 0));
            row[x] = 0xff000000u | r<<16 | g<<8 | b;
        }
    }
}
#endif
