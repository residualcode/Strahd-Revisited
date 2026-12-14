#ifndef STRAHD_TOME_ART_H
#define STRAHD_TOME_ART_H

/* RES9 script 23, flag 44. Interpret the stock op16/op17 frames from
   sequence 293 in order. Layer positions are row, column. Native clock. */
static void tome_art(App *a, uint64_t now) {
    unsigned frame = now > a->talk.tome_start ? (unsigned)((now-a->talk.tome_start)/120000000) : 0;
    if (frame > 13) frame = 13;
    if (frame == a->talk.tome_frame) return;
    const Dialogue *d = &a->dialogue;
    unsigned current = 0;
    uint8_t *base = NULL;
    for (unsigned at = 293; at < d->count; ) {
        const uint8_t *p = d->words+2*at;
        unsigned op = p[0]+256u*p[1];
        if (op == 17) {
            if (current++ == frame) {
                if (!base) return;
                free(a->talk.portrait);
                a->talk.portrait = base;
                a->talk.portrait_id = d->portrait;
                a->talk.tome_frame = frame;
                return;
            }
            ++at;
            continue;
        }
        if (op != 16 || at+4 > d->count) break;
        at += 4;
        if (current != frame) continue;
        unsigned id = p[2]+256u*p[3], top = p[4]+256u*p[5], left = p[6]+256u*p[7];
        if (!id && !base && top == 8 && left == 12) {
            if (!gd_dialogue_image(&a->game,d->art_base,144,200,&base)) return;
            continue;
        }
        if (!base || id < 26 || id > 33 || top < 8 || left < 12) break;
        unsigned w = id < 28 ? 104 : id == 33 ? 88 : 96;
        unsigned h = id < 28 ? 200 : id == 33 ? 120 : 80;
        uint8_t *layer = NULL;
        if (left-12+w > 144 || top-8+h > 200
            || !gd_dialogue_image(&a->game,d->art_base+id,w,h,&layer)) break;
        for (unsigned y = 0; y < h; ++y)
            for (unsigned x = 0; x < w; ++x)
                if (layer[y*w+x] != 254) base[(top-8+y)*144+left-12+x] = layer[y*w+x];
        free(layer);
    }
    free(base);
}

#endif
