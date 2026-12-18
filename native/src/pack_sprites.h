#ifndef MIST_PACK_SPRITES_H
#define MIST_PACK_SPRITES_H

#include "sprite_batch.h"

/* Keep the reference camera and vertical texel selection. Horizontal
   indices use 24.40 fixed point per row, including when looking up/down. */
bool scene_pack_sprites(const void *input, SpriteBatch batch) {
    const SceneFrame *f = input;
    const SceneCamera *cam = f->camera;
    unsigned w = cam->width, h = cam->height;
    if ((!f->walls && !f->pitched_depth) || !f->palette || !f->parity || !w || !h || w > 1024 || h > 512) return false;
    unsigned nx = (w+BATCH_TILE-1)/BATCH_TILE, ny = (h+BATCH_TILE-1)/BATCH_TILE;
    unsigned tiles = BATCH_WALL+(f->pitched_depth ? w*h : w), next = tiles + nx*ny*BATCH_LIST;
    if (next >= BATCH_WORDS) return false;
    uint32_t *data = batch.words;
    data[0] = w; data[1] = h; data[2] = nx; data[3] = tiles;
    memcpy(data+BATCH_PALETTE, f->palette, 256*sizeof(*data));
    memcpy(data+BATCH_TREES, f->tree_palette, 256*sizeof(*data));
    data[4] = f->pitched_depth != NULL;
    *batch.pitched = f->pitched_depth;
    if (!f->pitched_depth) for (unsigned x = 0; x < w; ++x)
        data[BATCH_WALL+x] = (unsigned)f->walls[x].top | (unsigned)f->walls[x].bottom<<16;
    for (unsigned t = 0; t < nx*ny; ++t) data[tiles+t*BATCH_LIST] = 0;

    /* Only copy each distinct pose once. Never retain a game pointer past
       this call, including across animation changes or a level load. */
    const GdSprite *seen[128];
    unsigned bases[128], used = 0, texels = 0;
    SceneSlope slopes[512];
    for (unsigned y = 0; y < h; ++y) slopes[y] = scene_slope(cam,y+.5);
    for (unsigned i = 0; i < f->count; ++i) {
        const Billboard *b = f->sorted+i;
        if (!b->original || b->source_height != GD_SPRITE_ROWS) return false;
        for (int upper = b->canopy != NULL; upper >= 0; --upper) {
            const GdSprite *sprite = upper ? b->canopy : b->original;
            if (sprite->width > 65535) return false;
            unsigned command = next, x0 = w, x1 = 0;
            if (next + 8 + 6*h + w > BATCH_WORDS) return false;
            next += 8;
            int first = -1;
            double origin = 0, scale = 0;
            for (int y = b->first; y < b->end; ++y) {
                BillboardRow row;
                if (!billboard_row(cam,b,slopes[y],upper,&row)) continue;
                if (first < 0) first = y;
                uint32_t *r = data+command+8+6*(y-first);
                if (data+next != r) return false;
                next += 6;
                r[0] = 0;
                if (row.left >= w || row.left+row.width*row.step <= 0) continue;
                unsigned left = (unsigned)fmax(0,ceil(row.left-.5));
                unsigned right = (unsigned)fmin(w,ceil(row.left+row.width*row.step-.5));
                if (left >= right) continue;
                double u = (left+.5-row.left)/row.step;
                if (u < 0) { ++left; u = (left+.5-row.left)/row.step; }
                if (left >= right || u >= row.width) continue;
                if (!scale) { origin = row.left; scale = row.step; }
                if (left < x0) x0 = left;
                if (right > x1) x1 = right;
                /* At a level horizon, use the CPU's exact column division
                   once per layer. Original artwork can land on integer ties. */
                unsigned same = row.left == origin && row.step == scale;
                r[0] = left | right<<16 | same<<31;
                r[1] = (unsigned)(row.indices-sprite->texels);
                uint64_t start = (uint64_t)(u*0x1p40);
                uint64_t step = right-left == 1 ? 0 : (uint64_t)(0x1p40/row.step+.5);
                memcpy(r+2,&start,8); memcpy(r+4,&step,8);
            }
            if (x1 <= x0) { next = command; continue; }
            unsigned id = 0;
            while (id < used && seen[id] != sprite) ++id;
            if (id == used) {
                if (used == 128 || sprite->width > (BATCH_TEXELS-texels)/GD_SPRITE_ROWS) return false;
                unsigned size = sprite->width*GD_SPRITE_ROWS;
                memcpy(batch.texels+texels, sprite->texels, size*sizeof(*batch.texels));
                seen[id] = sprite; bases[id] = texels;
                ++used; texels += size;
            }
            uint32_t *cmd = data+command;
            unsigned y = first+(next-command-8)/6;
            cmd[0] = x0; cmd[1] = next; cmd[2] = first; cmd[3] = y;
            cmd[4] = b->shades;
            cmd[5] = sprite->width | (unsigned)b->reverse<<16 | (unsigned)(b->foliage != 0)<<17;
            float depth = (float)b->depth;
            memcpy(cmd+6,&depth,sizeof depth);
            cmd[7] = bases[id];
            if (depth > b->depth) cmd[5] |= 1u<<18;
            for (unsigned x = x0; x < x1; ++x) {
                bool distant = b->foliage && f->mist_edge && f->mist_edge[x] > 0
                    && b->depth >= f->mist_edge[x]-.001;
                bool blocked = f->walls && b->depth >= f->walls[x].depth;
                unsigned alpha = (unsigned)(b->foliage*(distant ? 112 : 240));
                double u = (x+.5-origin)/scale;
                unsigned src = u >= 0 && u < sprite->width ? (unsigned)u : sprite->width;
                data[next++] = src<<16 | (unsigned)distant | (unsigned)blocked<<1 | (unsigned)f->parity[x]<<2 | alpha<<8;
            }
            for (unsigned ty = first/BATCH_TILE; ty <= (unsigned)(y-1)/BATCH_TILE; ++ty)
                for (unsigned tx = x0/BATCH_TILE; tx <= (x1-1)/BATCH_TILE; ++tx) {
                    uint32_t *list = data+tiles+(ty*nx+tx)*BATCH_LIST;
                    if (list[0] >= BATCH_LIST-1) return false;
                    list[++list[0]] = command;
                }
        }
    }
    return true;
}
#endif
