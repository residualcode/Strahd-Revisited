#include "cinematic.h"

#include <stdlib.h>
#include <string.h>

enum { MAX_CINE_FRAMES = 1024, ANM_RAW_ROWS = 256, ANM_RAW_TOP = 51 };

static unsigned le16(const uint8_t *p) { return p[0] | (unsigned)p[1] << 8; }
static uint32_t le32(const uint8_t *p) { return le16(p) | (uint32_t)le16(p+2) << 16; }

static bool consume(Cinematic *cine, void *target, size_t count) {
    if (!gd_read_media(&cine->file, cine->offset, target, count)) return false;
    cine->offset += count;
    return true;
}

void cinematic_close(Cinematic *cine) {
    gd_close_media(&cine->file);
    free(cine->pixels);
    free(cine->scratch);
    *cine = (Cinematic){0};
}

bool cinematic_open(Cinematic *cine, const GameData *game, unsigned id) {
    *cine = (Cinematic){0};
    char name[16];
    if (id > 99) { cine->error = "Invalid cinematic ID"; return false; }
    snprintf(name, sizeof(name), "CINE%02u.ANM", id);
    if (!gd_open_media(game, name, &cine->file)) {
        cine->error = "Cannot find the cinematic in the original CD image or data directory";
        return false;
    }
    uint8_t header[4];
    if (consume(cine, header, sizeof(header))) {
        cine->frames = le16(header);
        cine->short_ticks = le16(header+2);
        cine->image_ticks = id == 12 ? 2 : 6;
        if (cine->frames && cine->frames <= MAX_CINE_FRAMES && cine->short_ticks <= 1) {
            cine->pixels = calloc(CINE_PIXELS, 1);
            cine->scratch = malloc(CINE_PIXELS);
            if (cine->pixels && cine->scratch) return true;
            cinematic_close(cine);
            cine->error = "Out of memory for cinematic buffers";
            return false;
        }
    }
    cinematic_close(cine);
    cine->error = "Invalid or truncated cinematic header";
    return false;
}

static bool keyframe(uint8_t *pixels, const uint8_t *data, size_t count) {
    size_t at = 0;
    for (unsigned y = 0; y < CINE_H; ++y) {
        unsigned x = 0;
        while (x < CINE_W) {
            if (at == count) return false;
            unsigned tag = data[at++];
            unsigned run = tag < 128 ? tag+1 : 257-tag;
            unsigned bytes = tag < 128 ? run : 1;
            if (run > CINE_W-x || bytes > count-at) return false;
            uint8_t *output = pixels+y*CINE_W+x;
            if (tag < 128) memcpy(output, data+at, run);
            else memset(output, data[at], run);
            x += run;
            at += bytes;
        }
    }
    return at == count;
}

static bool delta(uint8_t *pixels, const uint8_t *data, size_t count) {
    if (count < 2) return false;
    size_t at = 2;
    unsigned columns = le16(data), x = 0;
    for (unsigned col = 0; col < columns; ++col) {
        if (count-at < 4) return false;
        x += le16(data+at);
        unsigned runs = le16(data+at+2), y = 0;
        at += 4;
        if (x >= CINE_W) return false;
        for (unsigned i = 0; i < runs; ++i) {
            if (count-at < 4) return false;
            y += le16(data+at);
            unsigned rows = le16(data+at+2);
            at += 4;
            if (!rows || y > CINE_H || rows > CINE_H-y || rows > count-at) return false;
            for (unsigned row = 0; row < rows; ++row) pixels[(y+row)*CINE_W+x] = data[at+row];
            at += rows;
            y += rows;
        }
    }
    return at == count;
}

static void planar(uint8_t *pixels, const uint8_t *data) {
    for (unsigned plane = 0; plane < 4; ++plane)
        for (unsigned y = 0; y < ANM_RAW_ROWS; ++y)
            for (unsigned x = 0; x < CINE_W/4; ++x)
                pixels[(y+ANM_RAW_TOP)*CINE_W+4*x+plane] = *data++;
}

static bool chunk(Cinematic *cine, CineFrame *frame, unsigned kind, size_t size) {
    const uint8_t *data = cine->scratch;
    switch (kind) {
    case 0:
        if (size != CINE_PALETTE) return false;
        for (size_t i = 0; i < size; ++i) if (data[i] > 63) return false;
        memcpy(cine->palette, data, size);
        return true;
    case 1:
        if (size) return false;
        memset(cine->palette, 0, CINE_PALETTE);
        memset(cine->pixels, 0, CINE_PIXELS);
        return true;
    case 2: return keyframe(cine->pixels, data, size);
    case 3:
        frame->ticks = cine->image_ticks;
        return delta(cine->pixels, data, size);
    case 8:
        if (size != CINE_W*ANM_RAW_ROWS) return false;
        frame->ticks = cine->image_ticks;
        planar(cine->pixels, data);
        return true;
    case CINE_MUSIC: case CINE_CAPTION:
        if (size != 4) return false;
        frame->cues[frame->count++] = (CineCue){(CineCueKind)kind, le16(data), le16(data+2)};
        return true;
    case CINE_EFFECT: case CINE_VOICE:
        if (size != 2) return false;
        frame->cues[frame->count++] = (CineCue){(CineCueKind)kind, le16(data), 0};
        return true;
    default: return false;
    }
}

CineResult cinematic_next(Cinematic *cine, CineFrame *frame) {
    if (cine->error || !cine->pixels) return CINE_ERROR;
    if (cine->next == cine->frames && cine->offset == cine->file.size) return CINE_END;
    uint8_t header[6];
    if (cine->next < cine->frames && consume(cine, header, 2)) {
        unsigned count = le16(header);
        *frame = (CineFrame){.ticks = cine->short_ticks};
        if (count > CINE_CUES) goto invalid;
        for (unsigned i = 0; i < count; ++i) {
            if (!consume(cine, header, sizeof(header))) goto invalid;
            size_t size = le32(header+2);
            if (size > CINE_PIXELS || !consume(cine, cine->scratch, size) || !chunk(cine, frame, le16(header), size))
                goto invalid;
        }
        ++cine->next;
        return CINE_FRAME;
    }
invalid:
    cine->error = "Malformed, unsupported, or truncated ANM frame";
    return CINE_ERROR;
}

uint32_t cinematic_rgb(const uint8_t *color) {
    return UINT32_C(0xff000000) | ((uint32_t)color[0]*255/63 << 16)
        | ((uint32_t)color[1]*255/63 << 8) | (uint32_t)color[2]*255/63;
}

uint64_t cinematic_ns(unsigned ticks) {
    /* DOS BIOS tick divisor, before measuring host rendering or retrace delays. */
    return (uint64_t)ticks*UINT64_C(65536000000000)/1193182;
}
