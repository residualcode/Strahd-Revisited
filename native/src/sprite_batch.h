#ifndef MIST_SPRITE_BATCH_H
#define MIST_SPRITE_BATCH_H

#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>

/* A bounded, frame-local stream for projected sprites. Offsets are indices into
   words, never pointers. Each tile lists layers in CPU painter order. */
enum { BATCH_TILE = 16, BATCH_LIST = 256, BATCH_WORDS = 2*1024*1024,
       BATCH_TEXELS = 2048*1024, BATCH_PALETTE = 8, BATCH_TREES = 264,
       BATCH_WALL = 520 };
typedef struct {
    uint32_t *words;
    uint16_t *texels;
    const float **pitched;
} SpriteBatch;

bool scene_pack_sprites(const void *frame, SpriteBatch batch);

typedef struct MetalSprites MetalSprites;
#ifdef MIST_METAL
MetalSprites *metal_sprites_open(void);
void metal_sprites_close(MetalSprites *gpu);
bool metal_sprites_prepare(MetalSprites *gpu, const void *frame);
bool metal_sprites_draw(MetalSprites *gpu, uint32_t *pixels,
                        unsigned stride, float *depth, unsigned width, unsigned height);
double metal_sprites_ms(const MetalSprites *gpu);
#endif
#endif
